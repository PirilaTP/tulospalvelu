package in.virit.pirila.live.mqtt;

import in.virit.pirila.live.LiveResultsService;
import in.virit.pirila.service.TulospalveluService;
import org.junit.jupiter.api.BeforeEach;
import org.junit.jupiter.api.Test;
import org.junit.jupiter.api.io.TempDir;
import tools.jackson.databind.JsonNode;
import tools.jackson.databind.json.JsonMapper;

import java.io.IOException;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.ArrayList;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;
import java.util.Optional;

import static org.junit.jupiter.api.Assertions.*;

/**
 * Exercises the topic mapping without a broker: a collecting
 * {@link MqttPublisher} records everything that would go on the wire.
 */
class LiveMqttPublisherTest {

    private static final Path SOURCE = Path.of("../kisat/HkMaaliData");
    private static final JsonMapper JSON = JsonMapper.builder().build();

    private TulospalveluService tulospalvelu;
    private LiveResultsService live;
    private CollectingPublisher mqtt;
    private LiveMqttPublisher publisher;

    static final class CollectingPublisher implements MqttPublisher {
        record Message(String topic, String payload, boolean retained) {}

        final List<Message> messages = new ArrayList<>();
        String willTopic;
        String willPayload;

        @Override public synchronized void publish(String topic, byte[] payload, boolean retained) {
            messages.add(new Message(topic, new String(payload), retained));
        }
        @Override public boolean isConnected() { return true; }
        @Override public void connect(String willTopic, byte[] willPayload) {
            this.willTopic = willTopic;
            this.willPayload = new String(willPayload);
        }
        @Override public void disconnect() {}

        synchronized void clear() { messages.clear(); }

        /** The broker's view: last retained payload per topic. */
        synchronized Map<String, String> retainedState() {
            Map<String, String> state = new LinkedHashMap<>();
            for (Message m : messages) {
                if (!m.retained()) continue;
                if (m.payload().isEmpty()) state.remove(m.topic());
                else state.put(m.topic(), m.payload());
            }
            return state;
        }

        synchronized Optional<Message> lastOn(String topic) {
            return messages.stream().filter(m -> m.topic().equals(topic)).reduce((a, b) -> b);
        }

        synchronized List<Message> nonRetained() {
            return messages.stream().filter(m -> !m.retained()).toList();
        }
    }

    @BeforeEach
    void setUp(@TempDir Path dir) throws IOException {
        Files.copy(SOURCE.resolve("KILP.DAT"), dir.resolve("KILP.DAT"));
        Files.copy(SOURCE.resolve("KilpSrj.xml"), dir.resolve("KilpSrj.xml"));
        tulospalvelu = new TulospalveluService();
        tulospalvelu.start(dir.toString(), null);
        live = new LiveResultsService(tulospalvelu, "2026-08-15", "Europe/Helsinki");

        MqttProperties props = new MqttProperties();
        props.setStateFlushMillis(0);   // publish synchronously-ish; tests await below
        mqtt = new CollectingPublisher();
        publisher = new LiveMqttPublisher(live, tulospalvelu, props, mqtt);
        publisher.start();
        settle();   // the startup burst runs on the publisher's own thread
    }

    /** The flush runs on a scheduler; give it a moment. */
    private void settle() {
        long deadline = System.currentTimeMillis() + 2000;
        int seen = -1;
        while (System.currentTimeMillis() < deadline) {
            int now = mqtt.messages.size();
            if (now == seen) return;
            seen = now;
            try { Thread.sleep(50); } catch (InterruptedException e) { Thread.currentThread().interrupt(); return; }
        }
    }

    private JsonNode json(String payload) {
        return JSON.readTree(payload);
    }

    @Test
    void publishesMetadataAndFullStateOnStartup() {
        Map<String, String> state = mqtt.retainedState();

        assertTrue(state.containsKey("tp/v1/KOODI/meta/event"));
        assertTrue(state.containsKey("tp/v1/KOODI/meta/online"));
        assertTrue(state.containsKey("tp/v1/KOODI/meta/class/H18"));

        JsonNode event = json(state.get("tp/v1/KOODI/meta/event"));
        assertEquals("KOODI", event.get("eventId").asString());
        assertEquals("1.0", event.get("apiVersion").asString());
        assertEquals("2026-08-15", event.get("eventDate").asString());

        // Every competitor gets a retained state topic under their class.
        long competitorTopics = state.keySet().stream()
                .filter(t -> t.startsWith("tp/v1/KOODI/competitor/")).count();
        assertEquals(live.snapshot().size(), competitorTopics);
        assertTrue(competitorTopics > 0);
    }

    @Test
    void connectsWithALastWillThatClearsTheOnlineFlag() {
        assertEquals("tp/v1/KOODI/meta/online", mqtt.willTopic);
        JsonNode will = json(mqtt.willPayload);
        assertFalse(will.get("online").asBoolean());

        JsonNode live = json(mqtt.retainedState().get("tp/v1/KOODI/meta/online"));
        assertTrue(live.get("online").asBoolean());
        assertFalse(live.get("connectedToTimingSystem").asBoolean(),
                "no laskenta.cfg in this fixture, so there is no timing connection");
    }

    @Test
    void competitorStateIsRetainedAndCarriesSplits() {
        int kilpno = live.snapshot().stream()
                .filter(c -> c.classId().equals("H18")).findFirst().orElseThrow().kilpno();
        int recordIndex = tulospalvelu.getCompetitorByKilpno(kilpno).recordIndex;
        String topic = "tp/v1/KOODI/competitor/H18/" + kilpno;
        mqtt.clear();

        live.onSplit(recordIndex, 0, 2, 900_000);
        settle();

        var message = mqtt.lastOn(topic).orElseThrow();
        assertTrue(message.retained(), "competitor state must be retained");
        JsonNode node = json(message.payload());
        assertEquals("H18", node.get("classId").asString());
        JsonNode split = node.get("splits").valueStream()
                .filter(s -> s.get("order").asInt() == 2).findFirst().orElseThrow();
        assertEquals(900_000, split.get("timeMs").asInt());
        assertEquals(1, split.get("position").asInt());
    }

    @Test
    void passingsGoToTheirOwnControlTopicAndAreNotRetained() {
        int kilpno = live.snapshot().stream()
                .filter(c -> c.classId().equals("H18")).findFirst().orElseThrow().kilpno();
        int recordIndex = tulospalvelu.getCompetitorByKilpno(kilpno).recordIndex;
        mqtt.clear();

        live.onSplit(recordIndex, 0, 3, 1_200_000);
        settle();

        var passing = mqtt.nonRetained().stream()
                .filter(m -> m.topic().equals("tp/v1/KOODI/passing/H18/3"))
                .findFirst().orElseThrow();
        JsonNode node = json(passing.payload());
        assertEquals(kilpno, node.get("kilpno").asInt());
        assertEquals("3", node.get("control").asString());
        assertEquals(1_200_000, node.get("timeMs").asInt());
        assertEquals(1, node.get("position").asInt());
        assertEquals(kilpno, node.get("leaderKilpno").asInt());
    }

    @Test
    void finishPassingUsesTheFinishControlLevel() {
        // Reset someone to "out on the course" so the finish is a fresh event.
        var open = live.snapshot().stream()
                .filter(c -> c.classId().equals("H18")).findFirst().orElseThrow();
        int recordIndex = tulospalvelu.getCompetitorByKilpno(open.kilpno()).recordIndex;
        live.onStatus(recordIndex, '-');
        live.onFinish(recordIndex, 0, 0);
        settle();
        mqtt.clear();

        live.onFinish(recordIndex, 0, 3_000_000);
        settle();

        String topic = "tp/v1/KOODI/passing/" + open.classId() + "/finish";
        assertTrue(mqtt.lastOn(topic).isPresent(), "expected a passing on " + topic);
        JsonNode state = json(mqtt.retainedState()
                .get("tp/v1/KOODI/competitor/" + open.classId() + "/" + open.kilpno()));
        assertEquals("FINISHED", state.get("status").asString());
        assertEquals(3_000_000, state.get("totalTimeMs").asInt());
    }

    @Test
    void unchangedStateIsNotRepublished() {
        int kilpno = live.snapshot().stream()
                .filter(c -> c.classId().equals("H18")).findFirst().orElseThrow().kilpno();
        int recordIndex = tulospalvelu.getCompetitorByKilpno(kilpno).recordIndex;
        live.onSplit(recordIndex, 0, 1, 600_000);
        settle();
        mqtt.clear();

        // Same value again: the model drops it, and even if it didn't the
        // payload memoisation would.
        live.onSplit(recordIndex, 0, 1, 600_000);
        settle();

        assertTrue(mqtt.messages.isEmpty(), "a no-op update must not hit the wire");
    }

    @Test
    void retiringSomeoneRepublishesEveryoneItRe_ranks() {
        var h18 = live.snapshot().stream().filter(c -> c.classId().equals("H18")).toList();
        int leader = h18.get(0).kilpno(), chaser = h18.get(1).kilpno();
        live.onSplit(tulospalvelu.getCompetitorByKilpno(leader).recordIndex, 0, 1, 600_000);
        live.onSplit(tulospalvelu.getCompetitorByKilpno(chaser).recordIndex, 0, 1, 700_000);
        settle();
        mqtt.clear();

        live.onStatus(tulospalvelu.getCompetitorByKilpno(leader).recordIndex, 'K');
        settle();

        JsonNode chaserState = json(mqtt.retainedState()
                .get("tp/v1/KOODI/competitor/H18/" + chaser));
        JsonNode chaserSplit = chaserState.get("splits").valueStream()
                .filter(s -> s.get("order").asInt() == 1).findFirst().orElseThrow();
        assertEquals(1, chaserSplit.get("position").asInt(),
                "the chaser must be republished as the new leader");
        JsonNode leaderState = json(mqtt.retainedState()
                .get("tp/v1/KOODI/competitor/H18/" + leader));
        assertEquals("DNF", leaderState.get("status").asString());
    }
}
