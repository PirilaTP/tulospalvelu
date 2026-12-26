package in.virit.pirila.live.mqtt;

import com.hivemq.client.mqtt.MqttClient;
import com.hivemq.client.mqtt.datatypes.MqttQos;
import com.hivemq.client.mqtt.mqtt5.Mqtt5BlockingClient;
import in.virit.pirila.live.LiveResultsService;
import in.virit.pirila.service.TulospalveluService;
import org.junit.jupiter.api.AfterEach;
import org.junit.jupiter.api.BeforeEach;
import org.junit.jupiter.api.Test;
import org.junit.jupiter.api.condition.EnabledIf;
import org.junit.jupiter.api.io.TempDir;
import tools.jackson.databind.JsonNode;
import tools.jackson.databind.json.JsonMapper;

import java.io.IOException;
import java.net.InetSocketAddress;
import java.net.Socket;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.HashMap;
import java.util.Map;
import java.util.Optional;
import java.util.concurrent.TimeUnit;

import static org.junit.jupiter.api.Assertions.*;

/**
 * The same publishing path as {@link LiveMqttPublisherTest}, but against a real
 * broker — this is what proves retained delivery actually works, which is the
 * whole mechanism behind "subscribe and get the current standings".
 *
 * <p>Named {@code *IT} so surefire's default includes skip it during
 * {@code mvn test}; run it explicitly with {@code -Dtest=LiveMqttBrokerIT}.
 *
 * <p>Skipped unless a broker is listening. Start one with
 * {@code cd mqtt && docker compose up -d}. Override the address with
 * {@code -Dmqtt.test.host=...} / {@code -Dmqtt.test.port=...} when the broker
 * isn't on localhost (e.g. a sibling container).
 */
@EnabledIf("brokerAvailable")
class LiveMqttBrokerIT {

    private static final Path SOURCE = Path.of("../TPsource/V52/Tests/data/hk/demo");
    private static final JsonMapper JSON = JsonMapper.builder().build();
    private static final String HOST = System.getProperty("mqtt.test.host", "localhost");
    private static final int PORT = Integer.getInteger("mqtt.test.port", 1883);

    static boolean brokerAvailable() {
        try (Socket s = new Socket()) {
            s.connect(new InetSocketAddress(HOST, PORT), 500);
            return true;
        } catch (IOException e) {
            return false;
        }
    }

    /**
     * Unique per run so leftover retained messages from an earlier run can't
     * leak in. Kept under {@code tp/} because that is the subtree the shipped
     * ACL grants the publisher account — a sibling prefix gets its publishes
     * refused with an error PUBACK.
     */
    private final String prefix = "tp/it" + System.nanoTime();

    private TulospalveluService tulospalvelu;
    private LiveResultsService live;
    private LiveMqttPublisher publisher;
    private ExternalMqttPublisher transport;
    private Mqtt5BlockingClient subscriber;

    @BeforeEach
    void setUp(@TempDir Path dir) throws Exception {
        Files.copy(SOURCE.resolve("KILP.DAT"), dir.resolve("KILP.DAT"));
        Files.copy(SOURCE.resolve("KilpSrj.xml"), dir.resolve("KilpSrj.xml"));
        tulospalvelu = new TulospalveluService();
        tulospalvelu.start(dir.toString(), null);
        live = new LiveResultsService(tulospalvelu, "2026-08-15", "Europe/Helsinki");

        MqttProperties props = new MqttProperties();
        props.setUrl("tcp://" + HOST + ":" + PORT);
        props.setTopicPrefix(prefix);
        props.setClientId("live-mqtt-it-" + System.nanoTime());
        props.setStateFlushMillis(50);
        // The shipped ACL is what makes the API read-only, so publishing needs
        // the publisher account — matches mqtt/passwords.
        props.setUsername(System.getProperty("mqtt.test.username", "tulospalvelu"));
        props.setPassword(System.getProperty("mqtt.test.password", "tulospalvelu"));
        publisher = new LiveMqttPublisher(live, tulospalvelu, new MqttConnection(props));
        publisher.start();
        waitForPublish();
    }

    @AfterEach
    void tearDown() {
        if (subscriber != null && subscriber.getState().isConnected()) subscriber.disconnect();
        if (publisher != null) publisher.stop();
    }

    /** The connect and the initial burst are asynchronous. */
    private void waitForPublish() throws InterruptedException {
        Thread.sleep(1500);
    }

    private Mqtt5BlockingClient connectSubscriber() {
        Mqtt5BlockingClient c = MqttClient.builder()
                .useMqttVersion5()
                .identifier("it-sub-" + System.nanoTime())
                .serverHost(HOST).serverPort(PORT)
                .buildBlocking();
        c.connect();
        return c;
    }

    @Test
    void subscribingDeliversTheCurrentStandingsThenLiveUpdates() throws Exception {
        subscriber = connectSubscriber();
        Map<String, String> retained = new HashMap<>();

        try (var publishes = subscriber.publishes(
                com.hivemq.client.mqtt.MqttGlobalPublishFilter.ALL)) {
            subscriber.subscribeWith().topicFilter(prefix + "/#").qos(MqttQos.AT_LEAST_ONCE).send();

            // Everything already known arrives as retained messages on subscribe.
            Optional<com.hivemq.client.mqtt.mqtt5.message.publish.Mqtt5Publish> p;
            while ((p = publishes.receive(2, TimeUnit.SECONDS)).isPresent()) {
                retained.put(p.get().getTopic().toString(),
                        new String(p.get().getPayloadAsBytes(), StandardCharsets.UTF_8));
            }

            assertTrue(retained.containsKey(prefix + "/v1/DEMO/meta/event"),
                    "expected event metadata, got topics: " + retained.keySet());
            assertTrue(retained.containsKey(prefix + "/v1/DEMO/meta/class/H18"));
            JsonNode online = JSON.readTree(retained.get(prefix + "/v1/DEMO/meta/online"));
            assertTrue(online.get("online").asBoolean());

            long competitors = retained.keySet().stream()
                    .filter(t -> t.contains("/competitor/")).count();
            assertEquals(live.snapshot().size(), competitors);

            // Now a live split: the passing event and the new state both arrive.
            int kilpno = live.snapshot().stream()
                    .filter(c -> c.classId().equals("H18")).findFirst().orElseThrow().kilpno();
            int recordIndex = tulospalvelu.getCompetitorByKilpno(kilpno).recordIndex;
            live.onSplit(recordIndex, 0, 1, 654_000);

            String passingTopic = prefix + "/v1/DEMO/passing/H18/1";
            String stateTopic = prefix + "/v1/DEMO/competitor/H18/" + kilpno;
            boolean sawPassing = false, sawState = false;
            long deadline = System.currentTimeMillis() + 5000;
            while ((!sawPassing || !sawState) && System.currentTimeMillis() < deadline) {
                var msg = publishes.receive(1, TimeUnit.SECONDS);
                if (msg.isEmpty()) continue;
                String topic = msg.get().getTopic().toString();
                String payload = new String(msg.get().getPayloadAsBytes(), StandardCharsets.UTF_8);
                if (topic.equals(passingTopic)) {
                    JsonNode node = JSON.readTree(payload);
                    assertEquals(kilpno, node.get("kilpno").asInt());
                    assertEquals(654_000, node.get("timeMs").asInt());
                    sawPassing = true;
                } else if (topic.equals(stateTopic)) {
                    JsonNode node = JSON.readTree(payload);
                    assertTrue(node.get("splits").valueStream()
                            .anyMatch(s -> s.get("order").asInt() == 1
                                    && s.get("timeMs").asInt() == 654_000));
                    sawState = true;
                }
            }
            assertTrue(sawPassing, "no passing on " + passingTopic);
            assertTrue(sawState, "no updated state on " + stateTopic);
        }
    }

    @Test
    void aLateSubscriberSeesTheSplitThatHappenedBeforeItConnected() throws Exception {
        int kilpno = live.snapshot().stream()
                .filter(c -> c.classId().equals("H18")).findFirst().orElseThrow().kilpno();
        int recordIndex = tulospalvelu.getCompetitorByKilpno(kilpno).recordIndex;
        live.onSplit(recordIndex, 0, 2, 812_000);
        Thread.sleep(800);

        // This is the property the whole design rests on: no snapshot endpoint,
        // no replay — just subscribe and the broker hands over the latest state.
        subscriber = connectSubscriber();
        try (var publishes = subscriber.publishes(
                com.hivemq.client.mqtt.MqttGlobalPublishFilter.ALL)) {
            subscriber.subscribeWith()
                    .topicFilter(prefix + "/v1/DEMO/competitor/H18/" + kilpno)
                    .qos(MqttQos.AT_LEAST_ONCE).send();
            var msg = publishes.receive(3, TimeUnit.SECONDS).orElseThrow();
            JsonNode node = JSON.readTree(
                    new String(msg.getPayloadAsBytes(), StandardCharsets.UTF_8));
            assertTrue(node.get("splits").valueStream()
                            .anyMatch(s -> s.get("order").asInt() == 2
                                    && s.get("timeMs").asInt() == 812_000),
                    "retained state must carry the earlier split: " + node);
        }
    }
}
