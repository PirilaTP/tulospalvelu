///usr/bin/env jbang "$0" "$@" ; exit $?
//JAVA 21
//SOURCES Harness.java
//DEPS org.jetbrains.pty4j:pty4j:0.14.0
//DEPS com.microsoft.playwright:playwright:1.66.1
//DEPS fi.pirila:pirila-comm-common:1.0.0-SNAPSHOT
//DEPS fi.pirila:pirila-udp:1.0.0-SNAPSHOT
//DEPS io.netty:netty-all:4.2.22.Final
//DEPS com.hivemq:hivemq-mqtt-client-shaded:1.4.2
//DEPS com.fasterxml.jackson.core:jackson-databind:2.23.1

/**
 * The relay MQTT feed of live-mqtt, end to end (live-mqtt/MQTT-API.md, "Relay").
 *
 * Topology:   P1 (Java) ──UDP──▶ ViestiMaali MA ──UDP──▶ live-mqtt MQ ──MQTT──▶ this test
 *
 * 1. Retained snapshot: meta/event with type "relay", every class, every team.
 * 2. Two teams of the same class reach intermediate point 1 and the changeover
 *    of leg 1: passings on passing/{class}/1/1 and /1/finish, with team positions
 *    and the gap to the leader; the slower team's state shows position 2.
 * 3. The faster team's leg 2 does not finish (TARKT K): its state says DNF.
 *
 * Needs ViestiMaali (make), live-mqtt (mvn package), pirila-comm installed and an
 * MQTT broker:  cd mqtt && docker compose up -d   (or -Dmqtt.host=...).
 */

import com.fasterxml.jackson.databind.JsonNode;
import com.fasterxml.jackson.databind.ObjectMapper;
import com.hivemq.client.mqtt.MqttClient;
import com.hivemq.client.mqtt.MqttGlobalPublishFilter;
import com.hivemq.client.mqtt.datatypes.MqttQos;
import com.hivemq.client.mqtt.mqtt5.Mqtt5BlockingClient;
import fi.pirila.tulospalvelu.TulospalveluConnection;
import fi.pirila.tulospalvelu.relay.*;
import io.netty.bootstrap.Bootstrap;
import io.netty.channel.*;
import io.netty.channel.nio.NioEventLoopGroup;
import io.netty.channel.socket.nio.NioDatagramChannel;

import java.net.InetSocketAddress;
import java.net.Socket;
import java.nio.charset.StandardCharsets;
import java.nio.file.*;
import java.util.*;
import java.util.concurrent.TimeUnit;

import static java.lang.System.out;

public class RelayMqttE2E {

    static final int MA_P1 = 48001, MA_MQ = 48002, P1 = 48011, MQ = 48012;
    static final int CLASS_START = -3_600_000;           // 11:00 from t0 12:00
    static final String MQTT_HOST = System.getProperty("mqtt.host", "localhost");
    static final int MQTT_PORT = Integer.getInteger("mqtt.port", 1883);
    static final String PREFIX = "tp/relay" + System.currentTimeMillis();
    static final ObjectMapper JSON = new ObjectMapper();

    public static void main(String[] args) throws Exception {
        out.println("=".repeat(70));
        out.println("TEST: relay MQTT feed (live-mqtt) via ViestiMaali");
        out.println("=".repeat(70));
        if (!reachable()) {
            out.printf("SKIP: no MQTT broker on %s:%d%n", MQTT_HOST, MQTT_PORT);
            System.exit(0);
        }
        Path ma = dataDir("relay_mqtt_MA", "Kone=MA", "yhteys1=udp:" + MA_P1 + "/127.0.0.1:" + P1,
                "yhteys2=udp:" + MA_MQ + "/127.0.0.1:" + MQ);
        Path mq = dataDir("relay_mqtt_MQ", "Kone=MQ", "yhteys1=udp:" + MQ + "/127.0.0.1:" + MA_MQ);
        Path kilp = ma.resolve("KILP.DAT");
        RelayLayout layout = RelayLayout.fromKilpSrj(ma.resolve("KilpSrj.xml"));
        List<RelayTeam> h21 = RelayKilpReader.read(kilp, layout).stream()
                .filter(t -> t.classIndex() == 0 && t.leg(1).hasRunner() && t.leg(2).hasRunner()).toList();
        RelayTeam a = h21.get(0), b = h21.get(1);
        out.printf("%n  teams %d %s and %d %s (H21)%n", a.bib(), a.displayName(), b.bib(), b.displayName());

        Map<String, Boolean> results = new LinkedHashMap<>();
        EventLoopGroup elg = new NioEventLoopGroup();
        Mqtt5BlockingClient sub = null;
        try (Harness.HkMaali viesti = new Harness.HkMaali(ma, Harness.JUKMAALI);
             Harness.LiveMqtt feed = new Harness.LiveMqtt(mq,
                     "--tulospalvelu.mqtt.url=tcp://" + MQTT_HOST + ":" + MQTT_PORT,
                     "--tulospalvelu.mqtt.username=tulospalvelu", "--tulospalvelu.mqtt.password=tulospalvelu",
                     "--tulospalvelu.mqtt.topic-prefix=" + PREFIX, "--tulospalvelu.live.timezone=Europe/Helsinki")) {
            out.println("\n1. Starting ViestiMaali MA, live-mqtt MQ and P1...");
            viesti.start();
            viesti.acceptAndWait();
            feed.start();
            TulospalveluConnection p1 = TulospalveluConnection.relay("127.0.0.1", MA_P1, "P1",
                    RelayKilpReader.readNumrec(kilp));
            Channel c1 = new Bootstrap().group(elg).channel(NioDatagramChannel.class)
                    .handler(new ChannelInitializer<NioDatagramChannel>() {
                        @Override protected void initChannel(NioDatagramChannel ch) { ch.pipeline().addLast(p1); }
                    }).bind(P1).sync().channel();
            results.put("P1 handshake", p1.awaitConnected(20, TimeUnit.SECONDS));
            Thread.sleep(6000);     // live-mqtt starts and publishes

            out.println("\n2. Subscribing: the retained snapshot");
            sub = MqttClient.builder().useMqttVersion5().identifier("relay-e2e-" + System.nanoTime())
                    .serverHost(MQTT_HOST).serverPort(MQTT_PORT).buildBlocking();
            sub.connect();
            var stream = sub.publishes(MqttGlobalPublishFilter.ALL);
            sub.subscribeWith().topicFilter(PREFIX + "/#").qos(MqttQos.AT_LEAST_ONCE).send();
            Map<String, String> retained = new LinkedHashMap<>();
            Map<String, String> events = new LinkedHashMap<>();
            drain(stream, retained, events, 4);
            String eventTopic = retained.keySet().stream().filter(k -> k.endsWith("/meta/event")).findFirst().orElse(null);
            JsonNode event = eventTopic == null ? null : JSON.readTree(retained.get(eventTopic));
            long classes = retained.keySet().stream().filter(k -> k.contains("/meta/class/")).count();
            long teams = retained.keySet().stream().filter(k -> k.contains("/team/")).count();
            out.printf("   event %s, classes %d, teams %d%n", event, classes, teams);
            results.put("snapshot: type relay", event != null && "relay".equals(event.get("type").asText()));
            results.put("snapshot: 22 classes, 653 teams", classes == 22 && teams == 653);
            String base = eventTopic == null ? PREFIX + "/v1/x" : eventTopic.substring(0, eventTopic.length() - "/meta/event".length());
            JsonNode h21Class = JSON.readTree(retained.getOrDefault(base + "/meta/class/H21", "{}"));
            results.put("class H21 has 3 legs with controls", h21Class.path("legs").size() == 3
                    && h21Class.path("legs").get(0).path("controls").size() == 2);

            out.println("\n3. P1: leg 1 point 1 and changeover for both teams (" + b.bib() + " faster)");
            int va1A = CLASS_START + 1_228_000, finA = CLASS_START + 2_594_000;
            int va1B = CLASS_START + 1_200_000, finB = CLASS_START + 2_500_000;
            p1.sendRelayTime(a.recordIndex(), a.bib(), 1, 1, va1A).get(10, TimeUnit.SECONDS);
            p1.sendRelayTime(b.recordIndex(), b.bib(), 1, 1, va1B).get(10, TimeUnit.SECONDS);
            p1.sendRelayTime(b.recordIndex(), b.bib(), 1, 0, finB).get(10, TimeUnit.SECONDS);
            p1.sendRelayTime(a.recordIndex(), a.bib(), 1, 0, finA).get(10, TimeUnit.SECONDS);
            List<JsonNode> passings = new ArrayList<>();
            drainPassings(stream, retained, passings, 5);
            out.println("   passings: " + passings.size());
            passings.forEach(p -> out.println("     " + p.get("bib") + " leg " + p.get("leg") + " " + p.get("control")
                    + " team " + p.get("teamTimeMs") + " pos " + p.get("teamPosition") + " behind " + p.get("behindMs")));
            JsonNode finPassA = passings.stream().filter(p -> p.get("bib").asInt() == a.bib()
                    && p.get("control").asText().equals("finish")).findFirst().orElse(null);
            results.put("passings on point 1 and changeover", passings.stream().anyMatch(p -> p.get("control").asText().equals("1"))
                    && finPassA != null);
            results.put("changeover: position 2, 94 s behind", finPassA != null && finPassA.get("teamPosition").asInt() == 2
                    && finPassA.get("behindMs").asInt() == 94_000 && finPassA.get("legTimeMs").asInt() == 2_594_000);
            JsonNode stateA = JSON.readTree(retained.get(base + "/team/H21/" + a.bib()));
            results.put("team state: RUNNING, position 2", "RUNNING".equals(stateA.get("status").asText())
                    && stateA.get("position").asInt() == 2 && stateA.get("leg").asInt() == 1
                    && "finish".equals(stateA.get("control").asText()));

            out.println("\n4. P1: leg 2 of " + b.bib() + " did not finish");
            p1.sendRelayStatus(b.recordIndex(), b.bib(), 2, 'K', "", 0).get(10, TimeUnit.SECONDS);
            drain(stream, retained, events, 4);
            JsonNode stateB = JSON.readTree(retained.get(base + "/team/H21/" + b.bib()));
            out.println("   " + b.bib() + " status " + stateB.get("status"));
            results.put("team state: DNF", "DNF".equals(stateB.get("status").asText()));
            // The summary follows on the next 5 s tick.
            JsonNode summary = null, h21Sum = null;
            for (long end = System.currentTimeMillis() + 15_000; System.currentTimeMillis() < end; ) {
                drain(stream, retained, events, 1);
                summary = JSON.readTree(retained.getOrDefault(base + "/meta/summary", "{}"));
                for (JsonNode c : summary.path("classes")) if ("H21".equals(c.path("classId").asText())) h21Sum = c;
                if (h21Sum != null && h21Sum.path("dnf").asInt() == 1) break;
            }
            out.println("   summary H21: " + h21Sum);
            results.put("summary: 653 teams, H21 1 DNF", summary.path("total").path("entries").asInt() == 653
                    && h21Sum != null && h21Sum.path("dnf").asInt() == 1);
            c1.close().sync();
        } finally {
            if (sub != null && sub.getState().isConnected()) sub.disconnect();
            elg.shutdownGracefully();
        }
        boolean ok = results.values().stream().allMatch(v -> v);
        out.println("\n" + "=".repeat(70));
        results.forEach((k, v) -> out.printf("    %-38s %s%n", k + ":", Harness.tag(v)));
        out.println("    " + (ok ? "PASS ✓" : "FAIL — see /tmp/live-mqtt-test_data_relay_mqtt_MQ.log"));
        if (ok) { Harness.deleteRecursive(ma); Harness.deleteRecursive(mq); }
        System.exit(ok ? 0 : 1);
    }

    static Path dataDir(String name, String... cfg) throws Exception {
        Path dir = Harness.SCRIPT_DIR.resolve("test_data_" + name);
        Harness.deleteRecursive(dir);
        Files.createDirectories(dir);
        for (String f : List.of("KILP.DAT", "KilpSrj.xml")) Files.copy(Harness.RELAY_DATA.resolve(f), dir.resolve(f));
        Files.writeString(dir.resolve("laskenta.cfg"), String.join("\n", cfg) + "\n");
        return dir;
    }

    static void drain(Mqtt5BlockingClient.Mqtt5Publishes stream, Map<String, String> retained,
                      Map<String, String> events, int quietSeconds) throws Exception {
        while (true) {
            var msg = stream.receive(quietSeconds, TimeUnit.SECONDS);
            if (msg.isEmpty()) return;
            String topic = msg.get().getTopic().toString();
            String payload = new String(msg.get().getPayloadAsBytes(), StandardCharsets.UTF_8);
            if (topic.contains("/passing/")) events.put(topic, payload);
            else retained.put(topic, payload);
        }
    }

    static void drainPassings(Mqtt5BlockingClient.Mqtt5Publishes stream, Map<String, String> retained,
                              List<JsonNode> passings, int quietSeconds) throws Exception {
        while (true) {
            var msg = stream.receive(quietSeconds, TimeUnit.SECONDS);
            if (msg.isEmpty()) return;
            String topic = msg.get().getTopic().toString();
            String payload = new String(msg.get().getPayloadAsBytes(), StandardCharsets.UTF_8);
            if (topic.contains("/passing/")) passings.add(JSON.readTree(payload));
            else retained.put(topic, payload);
        }
    }

    static boolean reachable() {
        try (Socket s = new Socket()) {
            s.connect(new InetSocketAddress(MQTT_HOST, MQTT_PORT), 800);
            return true;
        } catch (Exception e) {
            return false;
        }
    }
}
