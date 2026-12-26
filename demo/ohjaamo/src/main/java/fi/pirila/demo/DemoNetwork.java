package fi.pirila.demo;

import jakarta.annotation.PreDestroy;
import org.slf4j.Logger;
import org.slf4j.LoggerFactory;
import org.springframework.beans.factory.annotation.Value;
import org.springframework.boot.context.event.ApplicationReadyEvent;
import org.springframework.context.event.EventListener;
import org.springframework.scheduling.annotation.EnableScheduling;
import org.springframework.scheduling.annotation.Scheduled;
import org.springframework.stereotype.Component;

import java.io.IOException;
import java.net.InetSocketAddress;
import java.net.Socket;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.ArrayList;
import java.util.Comparator;
import java.util.List;
import java.util.stream.Stream;

/**
 * The competition network of the demo: HkMaali MA (the result service, hub),
 * HkMaali M2 (a finish line workstation) and webadmin J1, connected over UDP on
 * 127.0.0.1 as in IT/jbang/ThreeNodeSync.java. Each has its own copy of the
 * competition data in {@code demo.data-dir}.
 */
@Component
@EnableScheduling
public class DemoNetwork {

    private static final Logger log = LoggerFactory.getLogger(DemoNetwork.class);

    // UDP ports: MA talks to M2 on 15901 <-> 15911 and to J1 on 15902 <-> 15921.
    private static final String CFG_MA = """
            Kone=MA
            Emit
            yhteys1=udp:15901/127.0.0.1:15911
            lähemit1
            yhteys2=udp:15902/127.0.0.1:15921
            lähemit2
            """;
    private static final String CFG_M2 = """
            Kone=M2
            Emit
            yhteys1=udp:15911/127.0.0.1:15901
            lähemit1
            """;
    private static final String CFG_J1 = """
            Kone=J1
            Emit
            yhteys1=udp:15921/127.0.0.1:15902
            lähemit1
            """;
    private static final String[] DATA_FILES = {"KILP.DAT", "KilpSrj.xml", "radat1.xml"};

    private final Path home;
    private final Path dataDir;
    private final Path sourceData;
    private final int webadminPort;
    private final String mqttPassword;
    private final String apiKey;
    private final String mqttWsToken;
    private final Station ma;
    private final Station m2;
    private volatile Process webadmin;

    public DemoNetwork(@Value("${demo.home:/opt/tulospalvelu}") Path home,
                       @Value("${demo.data-dir:/data/kisa}") Path dataDir,
                       @Value("${demo.webadmin-port:8082}") int webadminPort,
                       @Value("${demo.mqtt-password:}") String mqttPassword,
                       @Value("${demo.api-key:}") String apiKey,
                       @Value("${demo.mqtt-ws-token:}") String mqttWsToken) {
        this.home = home;
        this.dataDir = dataDir;
        this.sourceData = home.resolve("data/kevat2025");
        this.webadminPort = webadminPort;
        this.mqttPassword = mqttPassword;
        this.apiKey = apiKey;
        this.mqttWsToken = mqttWsToken;
        Path exe = home.resolve("HkMaali");
        this.ma = new Station("MA", "Tulospalvelu (keskuskone)", exe, dataDir.resolve("MA"));
        this.m2 = new Station("M2", "Maalikone", exe, dataDir.resolve("M2"));
    }

    public List<Station> getStations() {
        return List.of(ma, m2);
    }

    /** Key that opens the MQTT WebSocket path without the password (Caddyfile). */
    public String getMqttWsToken() {
        return mqttWsToken;
    }

    public int getWebadminPort() {
        return webadminPort;
    }

    @EventListener(ApplicationReadyEvent.class)
    public void startOnBoot() {
        try {
            if (!Files.exists(ma.getDirectory().resolve("KILP.DAT"))) {
                reset();
            } else {
                startAll();
            }
        } catch (IOException e) {
            log.error("Could not start the competition network", e);
        }
    }

    /** Stops everything, copies fresh competition data and starts again. */
    public synchronized void reset() throws IOException {
        stopAll();
        deleteRecursively(dataDir);
        prepare(ma.getDirectory(), CFG_MA);
        prepare(m2.getDirectory(), CFG_M2);
        prepare(dataDir.resolve("J1"), CFG_J1);
        log.info("Competition data reset from {}", sourceData);
        startAll();
    }

    /** Optional scheduled reset, e.g. DEMO_RESET_CRON="0 0 4 * * *" every night at 4. */
    @Scheduled(cron = "${demo.reset-cron:-}")
    public void scheduledReset() throws IOException {
        reset();
    }

    @Scheduled(fixedDelay = 10_000)
    public void expireTurns() {
        getStations().forEach(Station::expireTurn);
    }

    public synchronized void startAll() throws IOException {
        ma.start();
        m2.start();
        startWebadminWhenMaIsReady();
    }

    /**
     * webadmin's handshake is rejected if MA is still answering its start-up
     * questions, and webadmin does not try again; so it starts only once MA shows
     * its main menu (as IT/jbang starts it after HkMaali.acceptAndWait()).
     */
    private void startWebadminWhenMaIsReady() throws IOException {
        try {
            if (!ma.awaitText("PÄÄVALIKKO", 60_000)) {
                log.warn("MA did not reach its main menu; starting webadmin anyway");
            }
        } catch (InterruptedException e) {
            Thread.currentThread().interrupt();
        }
        startWebadmin();
    }

    @PreDestroy
    public synchronized void stopAll() {
        stopWebadmin();
        ma.stop();
        m2.stop();
    }

    public synchronized void restart(Station station) throws IOException {
        if (station == ma) {
            // webadmin is connected to MA and has to shake hands again.
            stopWebadmin();
        }
        station.stop();
        station.start();
        if (station == ma) {
            startWebadminWhenMaIsReady();
        }
    }

    public synchronized void restartWebadmin() throws IOException {
        stopWebadmin();
        startWebadminWhenMaIsReady();
    }

    public boolean isWebadminRunning() {
        Process p = webadmin;
        return p != null && p.isAlive() && isListening(webadminPort);
    }

    public boolean isBrokerRunning() {
        return isListening(1883);
    }

    private void startWebadmin() throws IOException {
        if (webadmin != null && webadmin.isAlive()) {
            return;
        }
        Path dir = dataDir.resolve("J1");
        List<String> cmd = new ArrayList<>(List.of(
                Path.of(System.getProperty("java.home"), "bin", "java").toString(),
                "-Xmx384m",
                "-jar", home.resolve("webadmin.jar").toString(),
                "--tulospalvelu.data-dir=" + dir,
                "--tulospalvelu.auto-start=true",
                "--server.port=" + webadminPort,
                "--server.servlet.context-path=/webadmin",
                "--server.forward-headers-strategy=framework",
                "--vaadin.launch-browser=false",
                "--tulospalvelu.mqtt.enabled=true",
                "--tulospalvelu.mqtt.url=tcp://127.0.0.1:1883",
                "--tulospalvelu.mqtt.username=tulospalvelu",
                "--tulospalvelu.mqtt.password=" + mqttPassword));
        if (!apiKey.isBlank()) {
            cmd.add("--tulospalvelu.api.key=" + apiKey);
        }
        webadmin = new ProcessBuilder(cmd)
                .directory(dir.toFile())
                .redirectErrorStream(true)
                .redirectOutput(dir.resolve("webadmin-console.log").toFile())
                .start();
    }

    private void stopWebadmin() {
        Process p = webadmin;
        webadmin = null;
        if (p != null) {
            p.destroy();
            try {
                if (!p.waitFor(15, java.util.concurrent.TimeUnit.SECONDS)) {
                    p.destroyForcibly();
                }
            } catch (InterruptedException e) {
                Thread.currentThread().interrupt();
            }
        }
    }

    private void prepare(Path dir, String cfg) throws IOException {
        Files.createDirectories(dir);
        for (String f : DATA_FILES) {
            Files.copy(sourceData.resolve(f), dir.resolve(f));
        }
        Files.writeString(dir.resolve("laskenta.cfg"), cfg, StandardCharsets.UTF_8);
    }

    private static boolean isListening(int port) {
        try (Socket s = new Socket()) {
            s.connect(new InetSocketAddress("127.0.0.1", port), 300);
            return true;
        } catch (IOException e) {
            return false;
        }
    }

    private static void deleteRecursively(Path dir) throws IOException {
        if (!Files.exists(dir)) {
            return;
        }
        try (Stream<Path> paths = Files.walk(dir)) {
            for (Path p : paths.sorted(Comparator.reverseOrder()).toList()) {
                Files.delete(p);
            }
        }
    }
}
