package in.virit.pirila.live.mqtt;

import in.virit.pirila.live.LiveClass;
import in.virit.pirila.live.LiveCompetitor;
import in.virit.pirila.live.LivePassing;
import in.virit.pirila.live.LiveResultsService;
import in.virit.pirila.live.LiveUpdateListener;
import in.virit.pirila.service.TulospalveluService;
import jakarta.annotation.PostConstruct;
import jakarta.annotation.PreDestroy;
import org.slf4j.Logger;
import org.slf4j.LoggerFactory;
import org.springframework.boot.autoconfigure.condition.ConditionalOnProperty;
import org.springframework.stereotype.Component;
import tools.jackson.databind.ObjectMapper;
import tools.jackson.databind.json.JsonMapper;

import java.nio.charset.StandardCharsets;
import java.util.Collection;
import java.util.HashMap;
import java.util.LinkedHashMap;
import java.util.Map;
import java.util.concurrent.Executors;
import java.util.concurrent.ScheduledExecutorService;
import java.util.concurrent.TimeUnit;

/**
 * Maps {@link LiveResultsService} output onto the MQTT topic tree.
 *
 * <p>Two publishing modes, matching what a consumer needs:
 * <ul>
 *   <li>competitor state is <b>retained</b>, so subscribing to a class delivers
 *       the current standings and then only the changes — no snapshot endpoint
 *       and no replay protocol;</li>
 *   <li>passings are <b>not retained</b>, because "someone just came through
 *       control 3" is only interesting as it happens.</li>
 * </ul>
 */
@Component
@ConditionalOnProperty(prefix = "tulospalvelu.mqtt", name = "enabled", havingValue = "true")
public class LiveMqttPublisher implements LiveUpdateListener {

    private static final Logger log = LoggerFactory.getLogger(LiveMqttPublisher.class);
    private static final byte[] EMPTY = new byte[0];
    /** How often the online flag is re-evaluated against the timing connection. */
    private static final long ONLINE_TICK_SECONDS = 5;

    private final LiveResultsService live;
    private final TulospalveluService tulospalvelu;
    private final MqttProperties props;
    /** Own mapper, so the published contract can't drift with UI/REST tuning. */
    private final ObjectMapper json = JsonMapper.builder().build();
    private final ScheduledExecutorService scheduler =
            Executors.newSingleThreadScheduledExecutor(r -> {
                Thread t = new Thread(r, "live-mqtt");
                t.setDaemon(true);
                return t;
            });

    private MqttPublisher publisher;
    private MqttConnection connection;
    private volatile TopicNames topics;

    /** Competitor states waiting for the next flush, keyed by kilpno. */
    private final Map<Integer, LiveCompetitor> pending = new LinkedHashMap<>();
    /** Last payload hash per topic, so an unchanged state isn't republished. */
    private final Map<String, Integer> published = new HashMap<>();
    /** Where each competitor was last published, so a class change can clear the old topic. */
    private final Map<Integer, String> competitorTopics = new HashMap<>();
    private boolean flushScheduled;

    // Explicit: the second constructor below makes the injection point ambiguous.
    @org.springframework.beans.factory.annotation.Autowired
    public LiveMqttPublisher(LiveResultsService live, TulospalveluService tulospalvelu,
                             MqttConnection connection) {
        this(live, tulospalvelu, connection.properties(), null);
        this.connection = connection;
    }

    /** Test seam: run the whole topic-mapping logic against a collecting publisher. */
    LiveMqttPublisher(LiveResultsService live, TulospalveluService tulospalvelu,
                      MqttProperties props, MqttPublisher publisher) {
        this.live = live;
        this.tulospalvelu = tulospalvelu;
        this.props = props;
        this.publisher = publisher;
    }

    @PostConstruct
    void start() {
        if (publisher == null) {
            publisher = connection.publisher();
            connection.addReconnectListener(this::republishEverything);
        }
        live.addListener(this);
        scheduler.scheduleWithFixedDelay(this::publishOnline,
                ONLINE_TICK_SECONDS, ONLINE_TICK_SECONDS, TimeUnit.SECONDS);
        log.info("Live MQTT feed enabled, broker {}", props.isEmbedded()
                ? "embedded on port " + props.getPort() : props.getUrl());
    }

    @PreDestroy
    void stop() {
        scheduler.shutdownNow();
        if (publisher != null && topics != null) {
            // Best effort: the last will covers the case where we don't get here.
            publish(topics.online(), online(false), true);
            if (connection == null) {
                publisher.disconnect();
            }
        }
    }

    // --- LiveUpdateListener ------------------------------------------------

    @Override
    public void onReset() {
        // The event id is only known once the model is built, and the topic tree
        // hangs off it — so the connection (and its last will) is set up here
        // rather than at bean creation.
        TopicNames t = new TopicNames(props.getTopicPrefix(), live.getEventId());
        boolean first = topics == null;
        topics = t;
        if (first) {
            if (connection != null) {
                connection.connectOnce(t.online(), online(false));
            } else {
                publisher.connect(t.online(), online(false));
            }
        }
        // Off the caller's thread: onReset can arrive on the thread that started
        // the competition service, and the full burst is ~1500 messages.
        scheduler.execute(this::republishEverything);
    }

    @Override
    public void onStateChanged(Collection<LiveCompetitor> changed) {
        if (topics == null) return;
        synchronized (pending) {
            for (LiveCompetitor c : changed) {
                pending.put(c.kilpno(), c);
            }
            if (!flushScheduled) {
                flushScheduled = true;
                scheduler.schedule(this::flush, props.getStateFlushMillis(), TimeUnit.MILLISECONDS);
            }
        }
    }

    @Override
    public void onPassing(LivePassing passing) {
        TopicNames t = topics;
        if (t == null) return;
        publish(t.passing(passing.classId(), passing.control()), encode(passing), false);
    }

    // --- Publishing --------------------------------------------------------

    private void republishEverything() {
        TopicNames t = topics;
        if (t == null) return;
        synchronized (pending) {
            // A reconnected broker may have been restarted and lost its retained
            // set, so previous-payload memoisation must not suppress the resend.
            published.clear();
            pending.clear();
        }
        publish(t.event(), encode(live.getEventInfo()), true);
        publishOnline();
        for (LiveClass c : live.getClasses()) {
            publish(t.clazz(c.classId()), encode(c), true);
        }
        int count = 0;
        for (LiveCompetitor c : live.snapshot()) {
            publishState(t, c);
            count++;
        }
        log.info("Published live state to MQTT: {} competitors under {}", count, t.base());
    }

    private void flush() {
        Map<Integer, LiveCompetitor> batch;
        synchronized (pending) {
            flushScheduled = false;
            if (pending.isEmpty()) return;
            batch = new LinkedHashMap<>(pending);
            pending.clear();
        }
        TopicNames t = topics;
        if (t == null) return;
        for (LiveCompetitor c : batch.values()) {
            publishState(t, c);
        }
    }

    private void publishState(TopicNames t, LiveCompetitor c) {
        String topic = t.competitor(c.classId(), c.kilpno());
        String previous = competitorTopics.put(c.kilpno(), topic);
        if (previous != null && !previous.equals(topic)) {
            // Class changed: clear the stale retained message so a subscriber to
            // the old class doesn't keep seeing this competitor forever.
            publish(previous, EMPTY, true);
            published.remove(previous);
        }
        publish(topic, encode(c), true);
    }

    /** Every tick: online, and the summary, which also moves with the clock (starts). */
    private void publishOnline() {
        TopicNames t = topics;
        if (t == null) return;
        publish(t.online(), online(true), true);
        publish(t.summary(), encode(live.summary(System.currentTimeMillis())), true);
    }

    private byte[] online(boolean up) {
        return encode(new OnlineStatus(
                up,
                up && tulospalvelu.isConnected(),
                System.currentTimeMillis()));
    }

    /**
     * @param online                  whether live-mqtt itself is publishing; false
     *                                arrives via the last will when it dies
     * @param connectedToTimingSystem whether the Pirilä link is up — lets a client
     *                                tell "feed is stale" from "nothing happening"
     */
    record OnlineStatus(boolean online, boolean connectedToTimingSystem, long since) {}

    /** Publish unless the identical payload is already the retained value. */
    private void publish(String topic, byte[] payload, boolean retained) {
        if (retained) {
            int hash = java.util.Arrays.hashCode(payload);
            synchronized (published) {
                Integer previous = published.get(topic);
                if (previous != null && previous == hash) return;
                published.put(topic, hash);
            }
        }
        publisher.publish(topic, payload, retained);
    }

    private byte[] encode(Object payload) {
        try {
            return json.writeValueAsBytes(payload);
        } catch (Exception e) {
            log.warn("Failed to serialise {}: {}", payload.getClass().getSimpleName(), e.getMessage());
            return "{}".getBytes(StandardCharsets.UTF_8);
        }
    }
}
