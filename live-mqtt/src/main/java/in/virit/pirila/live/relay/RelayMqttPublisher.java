package in.virit.pirila.live.relay;

import in.virit.pirila.live.mqtt.MqttConnection;
import in.virit.pirila.live.mqtt.MqttPublisher;
import in.virit.pirila.live.mqtt.TopicNames;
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
import java.util.Arrays;
import java.util.Collection;
import java.util.HashMap;
import java.util.Map;
import java.util.concurrent.Executors;
import java.util.concurrent.ScheduledExecutorService;
import java.util.concurrent.TimeUnit;

/**
 * Publishes the relay live model (RelayLiveService) to MQTT, in the same tree
 * as the individual-competition feed (MQTT-API.md): meta/event with type
 * "relay", meta/online, meta/class/{class} with the legs, team/{class}/{bib}
 * retained, and passings on passing/{class}/{leg}/{control}, not retained.
 */
@Component
@ConditionalOnProperty(prefix = "tulospalvelu.mqtt", name = "enabled", havingValue = "true")
public class RelayMqttPublisher implements RelayLiveListener {

    private static final Logger log = LoggerFactory.getLogger(RelayMqttPublisher.class);
    private static final long ONLINE_TICK_SECONDS = 5;

    private final RelayLiveService live;
    private final TulospalveluService tulospalvelu;
    private final MqttConnection connection;
    private final ObjectMapper json = JsonMapper.builder().build();
    private final Map<String, Integer> published = new HashMap<>();
    private final ScheduledExecutorService scheduler = Executors.newSingleThreadScheduledExecutor(r -> {
        Thread t = new Thread(r, "relay-mqtt");
        t.setDaemon(true);
        return t;
    });
    private MqttPublisher publisher;
    private volatile TopicNames topics;

    public RelayMqttPublisher(RelayLiveService live, TulospalveluService tulospalvelu, MqttConnection connection) {
        this.live = live;
        this.tulospalvelu = tulospalvelu;
        this.connection = connection;
    }

    @PostConstruct
    void start() {
        live.addListener(this);
    }

    @PreDestroy
    void stop() {
        scheduler.shutdownNow();
        if (topics != null) {
            publish(topics.online(), online(false), true);
        }
    }

    @Override
    public void onRelayReset() {
        TopicNames t = new TopicNames(connection.properties().getTopicPrefix(), live.getEventId());
        boolean first = topics == null;
        topics = t;
        if (first) {
            publisher = connection.publisher();
            connection.connectOnce(t.online(), online(false));
            connection.addReconnectListener(this::republishEverything);
            scheduler.scheduleWithFixedDelay(this::publishOnline, ONLINE_TICK_SECONDS, ONLINE_TICK_SECONDS,
                    TimeUnit.SECONDS);
            log.info("Relay MQTT feed enabled, broker {}", connection.describe());
        }
        scheduler.execute(this::republishEverything);
    }

    @Override
    public void onTeamsChanged(Collection<RelayLiveModel.Team> changed) {
        TopicNames t = topics;
        if (t == null) return;
        scheduler.execute(() -> changed.forEach(team -> publish(t.team(team.classId(), team.bib()), encode(team), true)));
    }

    @Override
    public void onRelayPassing(RelayLiveModel.Passing p) {
        TopicNames t = topics;
        if (t == null) return;
        scheduler.execute(() -> publish(t.relayPassing(p.classId(), p.leg(), p.control()), encode(p), false));
    }

    private void republishEverything() {
        TopicNames t = topics;
        if (t == null) return;
        synchronized (published) {
            published.clear();
        }
        publish(t.event(), encode(live.getEvent()), true);
        publishOnline();
        for (RelayLiveModel.ClassInfo c : live.getClasses()) {
            publish(t.clazz(c.classId()), encode(c), true);
        }
        int count = 0;
        for (RelayLiveModel.Team team : live.snapshot()) {
            publish(t.team(team.classId(), team.bib()), encode(team), true);
            count++;
        }
        log.info("Published relay state to MQTT: {} teams under {}", count, t.base());
    }

    private void publishOnline() {
        TopicNames t = topics;
        if (t != null) {
            publish(t.online(), online(true), true);
            publish(t.summary(), encode(live.summary(System.currentTimeMillis())), true);
        }
    }

    record OnlineStatus(boolean online, boolean connectedToTimingSystem, long since) {
    }

    private byte[] online(boolean up) {
        return encode(new OnlineStatus(up, up && tulospalvelu.isConnected(), System.currentTimeMillis()));
    }

    /** Publish unless the identical payload is already the retained value. */
    private void publish(String topic, byte[] payload, boolean retained) {
        if (retained) {
            int hash = Arrays.hashCode(payload);
            synchronized (published) {
                Integer previous = published.put(topic, hash);
                if (previous != null && previous == hash) return;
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
