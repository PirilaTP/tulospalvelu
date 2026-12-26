///usr/bin/env jbang "$0" "$@" ; exit $?
//JAVA 21
//SOURCES Harness.java
//DEPS org.jetbrains.pty4j:pty4j:0.13.12
//DEPS com.microsoft.playwright:playwright:1.58.0
//DEPS fi.pirila:pirila-comm-common:1.0.0-SNAPSHOT
//DEPS fi.pirila:pirila-udp:1.0.0-SNAPSHOT
//DEPS io.netty:netty-all:4.2.12.Final
//DEPS com.hivemq:hivemq-mqtt-client-shaded:1.3.6
//DEPS com.fasterxml.jackson.core:jackson-databind:2.18.2

/**
 * End-to-end test of the read-only MQTT live API (webadmin/MQTT-API.md).
 *
 * Topology:
 *    synthetic peer (Netty + TulospalveluConnection.passive)
 *        ──UDP──▶ webadmin ──MQTT──▶ mosquitto ──▶ this test
 *
 * No HkMaali: driving the C++ TUI to record split times is fragile, and the
 * synthetic peer emits the exact same VAIN_TULOST frames the C++ side would.
 * That also means this runs on macOS, where the C++ UDP stack doesn't work.
 *
 * What it covers, in one pass:
 *   1. retained state — subscribing delivers every competitor, no snapshot call
 *   2. an intermediate time (vali=1) becomes a passing on .../passing/{class}/1
 *   3. a finish (vali=0) becomes a passing on .../passing/{class}/finish
 *   4. a status change (vali=valuku+1, the wchar_t branch) reaches the API as
 *      DNF — the message type webadmin used to drop entirely
 *   5. a valuku=0 KILPPVT does NOT wipe locally known split times
 *
 * Requires a broker:  cd mqtt && docker compose up -d
 */

import com.fasterxml.jackson.databind.JsonNode;
import com.fasterxml.jackson.databind.ObjectMapper;
import com.hivemq.client.mqtt.MqttClient;
import com.hivemq.client.mqtt.MqttGlobalPublishFilter;
import com.hivemq.client.mqtt.datatypes.MqttQos;
import com.hivemq.client.mqtt.mqtt5.Mqtt5BlockingClient;
import fi.pirila.tulospalvelu.KilpReader;
import fi.pirila.tulospalvelu.TulospalveluConnection;
import fi.pirila.tulospalvelu.TulospalveluProtocol;
import io.netty.bootstrap.Bootstrap;
import io.netty.channel.Channel;
import io.netty.channel.ChannelInitializer;
import io.netty.channel.EventLoopGroup;
import io.netty.channel.nio.NioEventLoopGroup;
import io.netty.channel.socket.nio.NioDatagramChannel;

import java.net.InetSocketAddress;
import java.net.Socket;
import java.nio.charset.StandardCharsets;
import java.nio.file.Path;
import java.util.HashMap;
import java.util.LinkedHashMap;
import java.util.Map;
import java.util.concurrent.TimeUnit;

import static java.lang.System.out;

public class MqttApiE2E {

    static final int KILPNO = 88;
    static final int SPLIT_TIME_MS = 780_000;    // 13:00 at control 1
    static final int FINISH_TIME_MS = 2_400_000; // 40:00
    /** kilpparam.valuku in the demo data; vali=valuku+1 carries keskhyl. */
    static final int VALUKU = 10;

    static final int PORT_PEER = 46921;
    static final int PORT_WB = 46922;
    static final int HTTP_PORT = 48097;

    static final String MQTT_HOST = System.getProperty("mqtt.host", "localhost");
    static final int MQTT_PORT = Integer.getInteger("mqtt.port", 1883);
    static final String MQTT_USER = System.getProperty("mqtt.user", "tulospalvelu");
    static final String MQTT_PASS = System.getProperty("mqtt.pass", "tulospalvelu");
    /** Under tp/ so the shipped ACL grants webadmin write access. */
    static final String PREFIX = "tp/e2e" + System.currentTimeMillis();

    static final ObjectMapper JSON = new ObjectMapper();

    public static void main(String[] args) throws Exception {
        out.println("=".repeat(70));
        out.println("TEST: read-only MQTT live API, end to end");
        out.println("=".repeat(70));

        if (!brokerReachable()) {
            out.printf("SKIP: no MQTT broker on %s:%d — start one with "
                    + "'cd mqtt && docker compose up -d'%n", MQTT_HOST, MQTT_PORT);
            System.exit(0);
        }

        Path src = Harness.preRaceSourceData();
        Path dirWb = Harness.setupDataDir("jb_mqtt_WB", "WB", null, src,
                new Harness.Connection(PORT_WB, "127.0.0.1", PORT_PEER));
        Path kilpWb = dirWb.resolve("KILP.DAT");

        int recordIdx = Harness.findRecordByKilpno(kilpWb, KILPNO);
        if (recordIdx < 0) { out.println("FAIL: kilpno=" + KILPNO + " not found"); System.exit(1); }
        out.printf("%n  kilpno=%d at record_index=%d, topic prefix %s%n", KILPNO, recordIdx, PREFIX);

        TulospalveluConnection peer = TulospalveluConnection.passive("MA", 21);
        EventLoopGroup elg = new NioEventLoopGroup();
        Bootstrap bs = new Bootstrap();
        bs.group(elg)
          .channel(NioDatagramChannel.class)
          .handler(new ChannelInitializer<NioDatagramChannel>() {
              @Override protected void initChannel(NioDatagramChannel ch) {
                  ch.pipeline().addLast(peer);
              }
          });
        Channel chan = bs.bind(PORT_PEER).sync().channel();
        out.printf("  Synthetic peer listening on UDP %d%n", PORT_PEER);

        Harness.Webadmin wb = new Harness.Webadmin(dirWb, HTTP_PORT, null,
                "--tulospalvelu.mqtt.enabled=true",
                "--tulospalvelu.mqtt.url=tcp://" + MQTT_HOST + ":" + MQTT_PORT,
                "--tulospalvelu.mqtt.username=" + MQTT_USER,
                "--tulospalvelu.mqtt.password=" + MQTT_PASS,
                "--tulospalvelu.mqtt.topic-prefix=" + PREFIX,
                "--tulospalvelu.live.timezone=Europe/Helsinki");

        Mqtt5BlockingClient sub = null;
        boolean okSnapshot = false, okSplit = false, okFinish = false;
        boolean okStatus = false, okNoWipe = false;

        try {
            out.println("\n[1] Starting webadmin with the MQTT feed enabled...");
            wb.start();

            out.println("\n[2] Waiting for webadmin's ALKUT handshake...");
            if (!peer.awaitConnected(15, TimeUnit.SECONDS)) {
                out.println("FAIL: handshake timed out");
                System.exit(1);
            }
            out.println("    Handshake done.");

            out.println("\n[3] Subscribing — retained state must arrive with no snapshot call");
            sub = MqttClient.builder().useMqttVersion5()
                    .identifier("mqtt-e2e-" + System.nanoTime())
                    .serverHost(MQTT_HOST).serverPort(MQTT_PORT)
                    .buildBlocking();
            sub.connect();
            var stream = sub.publishes(MqttGlobalPublishFilter.ALL);
            sub.subscribeWith().topicFilter(PREFIX + "/#").qos(MqttQos.AT_LEAST_ONCE).send();

            Map<String, String> retained = new LinkedHashMap<>();
            drain(stream, retained, new HashMap<>(), 3);

            String classId = null;
            for (var e : retained.entrySet()) {
                if (e.getKey().contains("/competitor/") && node(e.getValue()).get("kilpno").asInt() == KILPNO) {
                    classId = node(e.getValue()).get("classId").asText();
                }
            }
            long competitors = retained.keySet().stream().filter(t -> t.contains("/competitor/")).count();
            boolean hasMeta = retained.keySet().stream().anyMatch(t -> t.endsWith("/meta/event"));
            out.printf("    retained topics: %d (competitors %d, meta/event %s), our class %s%n",
                    retained.size(), competitors, hasMeta, classId);
            okSnapshot = hasMeta && competitors > 0 && classId != null;
            if (!okSnapshot) { report(false, false, false, false, false); System.exit(1); }

            String base = PREFIX + "/v1/" + node(retained.get(firstKeyEndingWith(retained, "/meta/event")))
                    .get("eventId").asText();

            // --- Intermediate time -------------------------------------------------
            out.printf("%n[4] Peer → VAIN_TULOST(vali=1, time=%d) — intermediate%n", SPLIT_TIME_MS);
            peer.sendVainTulost(recordIdx, KILPNO, 0, 1, SPLIT_TIME_MS).get(10, TimeUnit.SECONDS);
            Map<String, String> events = new HashMap<>();
            drain(stream, retained, events, 3);

            String splitTopic = base + "/passing/" + classId + "/1";
            JsonNode passing = events.containsKey(splitTopic) ? node(events.get(splitTopic)) : null;
            okSplit = passing != null
                    && passing.get("kilpno").asInt() == KILPNO
                    && passing.get("timeMs").asInt() == SPLIT_TIME_MS;
            out.printf("    passing on %s: %s%n", splitTopic, passing == null ? "MISSING" : passing);

            JsonNode state = node(retained.get(base + "/competitor/" + classId + "/" + KILPNO));
            boolean stateHasSplit = hasSplit(state, 1, SPLIT_TIME_MS);
            out.printf("    retained state carries split 1: %s%n", stateHasSplit);
            okSplit = okSplit && stateHasSplit;

            // --- valuku=0 KILPPVT must not wipe it ---------------------------------
            out.println("\n[5] Peer → KILPPVT(valuku=0) — must NOT wipe the split it doesn't carry");
            byte[] pv = KilpReader.readPvData(kilpWb, recordIdx, 0);
            int badge = TulospalveluProtocol.readInt32LE(pv, TulospalveluProtocol.PV_OFF_BADGE);
            peer.sendKilppvt(recordIdx, 0, pv, KilpReader.getKilppvtpsize(), badge)
                    .get(10, TimeUnit.SECONDS);
            Thread.sleep(1500);
            var splitsAfter = KilpReader.readSplits(kilpWb, recordIdx, 0, VALUKU);
            okNoWipe = splitsAfter.stream()
                    .anyMatch(s -> s.order() == 1 && s.timeMs() == SPLIT_TIME_MS);
            out.printf("    KILP.DAT splits after: %s → %s%n", splitsAfter,
                    okNoWipe ? "preserved" : "WIPED");

            // --- Finish ------------------------------------------------------------
            out.printf("%n[6] Peer → VAIN_TULOST(vali=0, time=%d) — finish%n", FINISH_TIME_MS);
            peer.sendVainTulost(recordIdx, KILPNO, 0, 0, FINISH_TIME_MS).get(10, TimeUnit.SECONDS);
            events.clear();
            drain(stream, retained, events, 3);

            String finishTopic = base + "/passing/" + classId + "/finish";
            JsonNode finish = events.containsKey(finishTopic) ? node(events.get(finishTopic)) : null;
            state = node(retained.get(base + "/competitor/" + classId + "/" + KILPNO));
            okFinish = finish != null
                    && finish.get("timeMs").asInt() == FINISH_TIME_MS
                    && "FINISHED".equals(state.get("status").asText())
                    && state.get("totalTimeMs").asInt() == FINISH_TIME_MS;
            out.printf("    passing on %s: %s%n", finishTopic, finish == null ? "MISSING" : finish);
            out.printf("    state status=%s totalTimeMs=%s position=%s%n",
                    state.get("status").asText(), state.get("totalTimeMs"), state.get("position"));

            // --- Status change ------------------------------------------------------
            out.printf("%n[7] Peer → VAIN_TULOST(vali=%d) — keskhyl 'K' (this used to be dropped)%n",
                    VALUKU + 1);
            peer.sendVainTulost(recordIdx, KILPNO, 0, VALUKU + 1, 'K').get(10, TimeUnit.SECONDS);
            events.clear();
            drain(stream, retained, events, 3);

            state = node(retained.get(base + "/competitor/" + classId + "/" + KILPNO));
            okStatus = "DNF".equals(state.get("status").asText());
            out.printf("    state status: %s (expect DNF)%n", state.get("status").asText());
        } finally {
            if (sub != null && sub.getState().isConnected()) sub.disconnect();
            try { chan.close().sync(); } catch (Exception ignored) {}
            elg.shutdownGracefully();
            wb.close();
        }

        boolean success = report(okSnapshot, okSplit, okNoWipe, okFinish, okStatus);
        if (success) Harness.deleteRecursive(dirWb);
        System.exit(success ? 0 : 1);
    }

    static boolean report(boolean snapshot, boolean split, boolean noWipe,
                          boolean finish, boolean status) {
        boolean success = snapshot && split && noWipe && finish && status;
        out.println("\n" + "=".repeat(70));
        out.println("    retained snapshot on subscribe: " + Harness.tag(snapshot));
        out.println("    intermediate time → passing:    " + Harness.tag(split));
        out.println("    valuku=0 KILPPVT keeps splits:  " + Harness.tag(noWipe));
        out.println("    finish → passing + state:       " + Harness.tag(finish));
        out.println("    keskhyl → DNF in the API:       " + Harness.tag(status));
        out.println("    " + (success ? "PASS ✓" : "FAIL — see /tmp/webadmin-" + HTTP_PORT + ".log"));
        return success;
    }

    /** Collect messages until the stream goes quiet, splitting retained state from events. */
    static void drain(Mqtt5BlockingClient.Mqtt5Publishes stream,
                      Map<String, String> retained, Map<String, String> events,
                      int quietSeconds) throws Exception {
        while (true) {
            var msg = stream.receive(quietSeconds, TimeUnit.SECONDS);
            if (msg.isEmpty()) return;
            String topic = msg.get().getTopic().toString();
            String payload = new String(msg.get().getPayloadAsBytes(), StandardCharsets.UTF_8);
            if (msg.get().isRetain() || topic.contains("/competitor/") || topic.contains("/meta/")) {
                if (payload.isEmpty()) retained.remove(topic);
                else retained.put(topic, payload);
            } else {
                events.put(topic, payload);
            }
        }
    }

    static boolean hasSplit(JsonNode state, int order, int timeMs) {
        for (JsonNode s : state.get("splits")) {
            if (s.get("order").asInt() == order && s.get("timeMs").asInt() == timeMs) return true;
        }
        return false;
    }

    static String firstKeyEndingWith(Map<String, String> map, String suffix) {
        return map.keySet().stream().filter(k -> k.endsWith(suffix)).findFirst().orElseThrow();
    }

    static JsonNode node(String payload) throws Exception {
        return JSON.readTree(payload);
    }

    static boolean brokerReachable() {
        try (Socket s = new Socket()) {
            s.connect(new InetSocketAddress(MQTT_HOST, MQTT_PORT), 800);
            return true;
        } catch (Exception e) {
            return false;
        }
    }
}
