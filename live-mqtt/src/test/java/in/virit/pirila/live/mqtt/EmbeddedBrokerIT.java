package in.virit.pirila.live.mqtt;

import com.hivemq.client.mqtt.MqttClient;
import com.hivemq.client.mqtt.MqttGlobalPublishFilter;
import com.hivemq.client.mqtt.datatypes.MqttQos;
import com.hivemq.client.mqtt.mqtt3.Mqtt3BlockingClient;
import com.hivemq.client.mqtt.mqtt3.exceptions.Mqtt3ConnAckException;
import in.virit.pirila.live.LiveResultsService;
import in.virit.pirila.service.TulospalveluService;
import org.junit.jupiter.api.AfterEach;
import org.junit.jupiter.api.BeforeEach;
import org.junit.jupiter.api.Test;
import org.junit.jupiter.api.io.TempDir;
import tools.jackson.databind.JsonNode;
import tools.jackson.databind.json.JsonMapper;

import java.io.IOException;
import java.net.ServerSocket;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.HashMap;
import java.util.Map;
import java.util.concurrent.TimeUnit;

import static org.junit.jupiter.api.Assertions.*;

/**
 * The embedded broker, end to end and in-process: start live-mqtt's own broker,
 * connect a real MQTT client to it over TCP, and check the same guarantees the
 * external setup gives.
 *
 * <p>Clients here speak <b>MQTT 3.1.1</b>. That is not a stylistic choice —
 * Moquette 0.17 cannot serve MQTT 5 (see {@link EmbeddedMqttPublisher}), and
 * {@link #refusesMqtt5Clients()} pins that down so the limitation can't quietly
 * change without the docs changing with it.
 *
 * <p>Named {@code *IT} so surefire's default includes skip it during
 * {@code mvn test}; run with {@code -Dtest=EmbeddedBrokerIT}. Needs no external
 * broker and no Docker — it starts its own.
 */
class EmbeddedBrokerIT {

    private static final Path SOURCE = Path.of("../TPsource/V52/Tests/data/hk/demo");
    private static final JsonMapper JSON = JsonMapper.builder().build();

    private TulospalveluService tulospalvelu;
    private LiveResultsService live;
    private LiveMqttPublisher publisher;
    private Mqtt3BlockingClient subscriber;
    private int port;
    private String prefix;

    private static int freePort() throws IOException {
        try (ServerSocket s = new ServerSocket(0)) {
            return s.getLocalPort();
        }
    }

    @BeforeEach
    void setUp(@TempDir Path dir) throws Exception {
        Files.copy(SOURCE.resolve("KILP.DAT"), dir.resolve("KILP.DAT"));
        Files.copy(SOURCE.resolve("KilpSrj.xml"), dir.resolve("KilpSrj.xml"));
        tulospalvelu = new TulospalveluService();
        tulospalvelu.start(dir.toString(), null);
        live = new LiveResultsService(tulospalvelu, "2026-08-15", "Europe/Helsinki");

        port = freePort();
        prefix = "tp";
        publisher = startPublisher(defaults());
        Thread.sleep(1200);
    }

    private MqttProperties defaults() throws IOException {
        MqttProperties props = new MqttProperties();
        props.setEmbedded(true);
        props.setBindAddress("127.0.0.1");
        props.setPort(port);
        props.setWsPort(freePort());
        props.setTopicPrefix(prefix);
        props.setStateFlushMillis(50);
        return props;
    }

    private LiveMqttPublisher startPublisher(MqttProperties props) {
        LiveMqttPublisher p = new LiveMqttPublisher(live, tulospalvelu, new MqttConnection(props));
        p.start();
        return p;
    }

    @AfterEach
    void tearDown() {
        if (subscriber != null && subscriber.getState().isConnected()) subscriber.disconnect();
        if (publisher != null) publisher.stop();
    }

    private Mqtt3BlockingClient connect() {
        return connect(port);
    }

    private Mqtt3BlockingClient connect(int brokerPort) {
        Mqtt3BlockingClient c = MqttClient.builder().useMqttVersion3()
                .identifier("embedded-it-" + System.nanoTime())
                .serverHost("127.0.0.1").serverPort(brokerPort)
                .buildBlocking();
        c.connect();
        return c;
    }

    @Test
    void servesRetainedStateToASubscriber() throws Exception {
        subscriber = connect();
        Map<String, String> retained = new HashMap<>();

        try (var publishes = subscriber.publishes(MqttGlobalPublishFilter.ALL)) {
            subscriber.subscribeWith().topicFilter(prefix + "/#").qos(MqttQos.AT_LEAST_ONCE).send();

            var msg = publishes.receive(3, TimeUnit.SECONDS);
            while (msg.isPresent()) {
                retained.put(msg.get().getTopic().toString(),
                        new String(msg.get().getPayloadAsBytes(), StandardCharsets.UTF_8));
                msg = publishes.receive(2, TimeUnit.SECONDS);
            }

            assertTrue(retained.containsKey(prefix + "/v1/DEMO/meta/event"),
                    "expected event metadata, got: " + retained.keySet());
            JsonNode event = JSON.readTree(retained.get(prefix + "/v1/DEMO/meta/event"));
            assertEquals("DEMO", event.get("eventId").asString());

            long competitors = retained.keySet().stream()
                    .filter(t -> t.contains("/competitor/")).count();
            assertEquals(live.snapshot().size(), competitors);
        }
    }

    @Test
    void deliversLivePassingsAndUpdatedState() throws Exception {
        subscriber = connect();
        try (var publishes = subscriber.publishes(MqttGlobalPublishFilter.ALL)) {
            subscriber.subscribeWith().topicFilter(prefix + "/#").qos(MqttQos.AT_LEAST_ONCE).send();
            while (publishes.receive(2, TimeUnit.SECONDS).isPresent()) { /* drain retained burst */ }

            int kilpno = live.snapshot().stream()
                    .filter(c -> c.classId().equals("H18")).findFirst().orElseThrow().kilpno();
            int recordIndex = tulospalvelu.getCompetitorByKilpno(kilpno).recordIndex;
            live.onSplit(recordIndex, 0, 1, 654_000);

            boolean sawPassing = false, sawState = false;
            long deadline = System.currentTimeMillis() + 5000;
            while ((!sawPassing || !sawState) && System.currentTimeMillis() < deadline) {
                var msg = publishes.receive(1, TimeUnit.SECONDS);
                if (msg.isEmpty()) continue;
                String topic = msg.get().getTopic().toString();
                JsonNode node = JSON.readTree(
                        new String(msg.get().getPayloadAsBytes(), StandardCharsets.UTF_8));
                if (topic.equals(prefix + "/v1/DEMO/passing/H18/1")) {
                    assertEquals(654_000, node.get("timeMs").asInt());
                    sawPassing = true;
                } else if (topic.equals(prefix + "/v1/DEMO/competitor/H18/" + kilpno)) {
                    assertTrue(node.get("splits").valueStream()
                            .anyMatch(s -> s.get("order").asInt() == 1));
                    sawState = true;
                }
            }
            assertTrue(sawPassing, "no passing delivered");
            assertTrue(sawState, "no updated state delivered");
        }
    }

    @Test
    void aLateSubscriberStillGetsTheEarlierSplit() throws Exception {
        int kilpno = live.snapshot().stream()
                .filter(c -> c.classId().equals("H18")).findFirst().orElseThrow().kilpno();
        live.onSplit(tulospalvelu.getCompetitorByKilpno(kilpno).recordIndex, 0, 2, 812_000);
        Thread.sleep(600);

        subscriber = connect();
        try (var publishes = subscriber.publishes(MqttGlobalPublishFilter.ALL)) {
            subscriber.subscribeWith()
                    .topicFilter(prefix + "/v1/DEMO/competitor/H18/" + kilpno)
                    .qos(MqttQos.AT_LEAST_ONCE).send();
            var msg = publishes.receive(3, TimeUnit.SECONDS).orElseThrow();
            JsonNode node = JSON.readTree(
                    new String(msg.getPayloadAsBytes(), StandardCharsets.UTF_8));
            assertTrue(node.get("splits").valueStream()
                            .anyMatch(s -> s.get("order").asInt() == 2
                                    && s.get("timeMs").asInt() == 812_000),
                    "retained state must survive for a late subscriber: " + node);
        }
    }

    @Test
    void clientPublishesAreNotAccepted() throws Exception {
        // The read-only contract, enforced rather than merely documented.
        //
        // Deliberately QoS 0: the broker discards a refused publish without any
        // reply, so a QoS 1 send from a blocking client would wait for a PUBACK
        // that never comes. Assert on the outcome that actually matters instead
        // — nothing was stored.
        String forged = prefix + "/v1/DEMO/competitor/H18/999";
        Mqtt3BlockingClient attacker = connect();
        attacker.publishWith()
                .topic(forged)
                .payload("{\"kilpno\":999}".getBytes(StandardCharsets.UTF_8))
                .qos(MqttQos.AT_MOST_ONCE)
                .retain(true)
                .send();
        attacker.disconnect();
        Thread.sleep(500);

        subscriber = connect();
        try (var publishes = subscriber.publishes(MqttGlobalPublishFilter.ALL)) {
            subscriber.subscribeWith().topicFilter(forged).qos(MqttQos.AT_LEAST_ONCE).send();
            assertTrue(publishes.receive(2, TimeUnit.SECONDS).isEmpty(),
                    "a client publish must never become retained state");
        }
    }

    @Test
    void anonymousIsRefusedWhenTurnedOff() throws Exception {
        publisher.stop();

        MqttProperties props = defaults();
        props.setPort(freePort());
        props.setAllowAnonymous(false);
        props.setUsername("kuuluttaja");
        props.setPassword("salasana");
        publisher = startPublisher(props);
        Thread.sleep(1200);

        Mqtt3BlockingClient anonymous = MqttClient.builder().useMqttVersion3()
                .identifier("anon-" + System.nanoTime())
                .serverHost("127.0.0.1").serverPort(props.getPort())
                .buildBlocking();
        assertThrows(Mqtt3ConnAckException.class, anonymous::connect,
                "anonymous connect must be refused");

        subscriber = MqttClient.builder().useMqttVersion3()
                .identifier("named-" + System.nanoTime())
                .serverHost("127.0.0.1").serverPort(props.getPort())
                .buildBlocking();
        subscriber.connectWith().simpleAuth()
                .username("kuuluttaja")
                .password("salasana".getBytes(StandardCharsets.UTF_8))
                .applySimpleAuth()
                .send();
        assertTrue(subscriber.getState().isConnected(), "the configured account must be accepted");
    }

    @Test
    void refusesMqtt5Clients() {
        // Documented limitation of Moquette 0.17, asserted so it stays honest:
        // if a future version starts serving v5, this test fails and the docs
        // get revisited rather than silently going stale.
        var v5 = MqttClient.builder().useMqttVersion5()
                .identifier("v5-" + System.nanoTime())
                .serverHost("127.0.0.1").serverPort(port)
                .buildBlocking();
        assertThrows(Exception.class, v5::connect,
                "if this now passes, the embedded broker serves MQTT 5 — update MQTT-API.md");
    }
}
