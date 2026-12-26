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
import java.time.LocalTime;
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

    // UDP ports: MA talks to M2 on 15901 <-> 15911, to J1 on 15902 <-> 15921 and
    // to the simulator SI on 15903 <-> 15931.
    private static final String CFG_MA = """
            Kone=MA
            Emit
            yhteys1=udp:15901/127.0.0.1:15911
            lähemit1
            yhteys2=udp:15902/127.0.0.1:15921
            lähemit2
            yhteys3=udp:15903/127.0.0.1:15931
            lähemit3
            """;
    /**
     * Reset on boot and on schedule: started an hour ago, starts 4 times as dense,
     * what has happened by now already in the data, and the simulation running
     * with an event every 5 seconds.
     */
    private static final int DEFAULT_FIRST_START_MIN = -60;
    private static final int DEFAULT_COMPRESS = 4;
    private static final int DEFAULT_PACE_SECONDS = 5;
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
    private final Station ma;
    private final Station m2;
    private final Simulator simulator;
    private volatile Process webadmin;

    public DemoNetwork(@Value("${demo.home:/opt/tulospalvelu}") Path home,
                       @Value("${demo.data-dir:/data/kisa}") Path dataDir,
                       @Value("${demo.webadmin-port:8082}") int webadminPort,
                       @Value("${demo.mqtt-password:}") String mqttPassword,
                       @Value("${demo.api-key:}") String apiKey) {
        this.home = home;
        this.dataDir = dataDir;
        this.sourceData = home.resolve("data/kevat2025");
        this.webadminPort = webadminPort;
        this.mqttPassword = mqttPassword;
        this.apiKey = apiKey;
        Path exe = home.resolve("HkMaali");
        this.ma = new Station("MA", "Tulospalvelu (keskuskone)", exe, dataDir.resolve("MA"));
        this.m2 = new Station("M2", "Maalikone", exe, dataDir.resolve("M2"));
        this.simulator = new Simulator(dataDir.resolve("MA"), "127.0.0.1", 15903, 15931);
    }

    public Simulator getSimulator() {
        return simulator;
    }

    public List<Station> getStations() {
        return List.of(ma, m2);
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
                simulator.start(DEFAULT_PACE_SECONDS);
            }
        } catch (IOException e) {
            log.error("Could not start the competition network", e);
        }
    }

    public synchronized void reset() throws IOException {
        reset(DEFAULT_FIRST_START_MIN, DEFAULT_COMPRESS, true);
        simulator.start(DEFAULT_PACE_SECONDS);
    }

    /**
     * Stops everything, copies fresh competition data, moves the start times to
     * the present and starts again.
     *
     * @param firstStartMin minutes from now to the first start (negative: the
     *                      competition started that long ago)
     * @param compress      the gaps between starts are divided by this
     * @param prefill       write what the simulated runners would have done by now
     */
    public synchronized void reset(int firstStartMin, int compress, boolean prefill) throws IOException {
        simulator.stop();
        stopAll();
        deleteRecursively(dataDir);
        prepare(ma.getDirectory(), CFG_MA);
        prepare(m2.getDirectory(), CFG_M2);
        prepare(dataDir.resolve("J1"), CFG_J1);
        int firstStart = DemoData.fromClock(LocalTime.now().plusMinutes(firstStartMin));
        int moved = 0;
        for (Path dir : List.of(ma.getDirectory(), m2.getDirectory(), dataDir.resolve("J1"))) {
            moved = DemoData.shiftStartTimes(dir.resolve("KILP.DAT"), firstStart, compress);
        }
        log.info("Competition data reset from {}: {} start times from {}, gaps / {}",
                sourceData, moved, DemoData.toClock(firstStart), compress);
        if (prefill) {
            simulator.prefill(List.of(ma.getDirectory().resolve("KILP.DAT"),
                    m2.getDirectory().resolve("KILP.DAT"), dataDir.resolve("J1/KILP.DAT")));
        }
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
        simulator.stop();
        stopWebadmin();
        ma.stop();
        m2.stop();
    }

    public synchronized void restart(Station station) throws IOException {
        if (station == ma) {
            // webadmin and the simulator are connected to MA and would have to
            // shake hands again.
            simulator.stop();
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
