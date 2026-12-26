package in.virit.pirila.live.mqtt;

import in.virit.pirila.live.LiveResultsService;
import in.virit.pirila.service.TulospalveluService;

import java.nio.file.Files;
import java.nio.file.Path;
import java.nio.file.StandardCopyOption;
import java.util.List;
import java.util.Random;

/**
 * Publishes the demo competition to a broker and then keeps inventing splits,
 * so the announcer SPA (and any other client) has something live to render
 * without a running HkMaali.
 *
 * <pre>
 *   cd mqtt &amp;&amp; docker compose up -d
 *   cd live-mqtt &amp;&amp; mvn -o test-compile exec:java \
 *       -Dexec.classpathScope=test \
 *       -Dexec.mainClass=in.virit.pirila.live.mqtt.DemoFeed
 * </pre>
 *
 * Arguments: {@code [brokerHost] [brokerPort]}, default localhost:1883, or
 * {@code embedded} to run live-mqtt's own in-process broker instead (1883 plain,
 * 8083 WebSocket) — no external broker needed at all.
 */
public final class DemoFeed {

    private static final Path SOURCE = Path.of("../TPsource/V52/Tests/data/hk/demo");
    private static final long TICK_MS = 2500;

    public static void main(String[] args) throws Exception {
        boolean embedded = args.length > 0 && args[0].equals("embedded");
        String host = args.length > 0 && !embedded ? args[0] : "localhost";
        String port = args.length > 1 ? args[1] : "1883";

        Path dir = Files.createTempDirectory("demofeed");
        Files.copy(SOURCE.resolve("KILP.DAT"), dir.resolve("KILP.DAT"),
                StandardCopyOption.REPLACE_EXISTING);
        Files.copy(SOURCE.resolve("KilpSrj.xml"), dir.resolve("KilpSrj.xml"),
                StandardCopyOption.REPLACE_EXISTING);

        TulospalveluService tulospalvelu = new TulospalveluService();
        tulospalvelu.start(dir.toString(), null);
        LiveResultsService live = new LiveResultsService(tulospalvelu, "", "Europe/Helsinki");

        MqttProperties props = new MqttProperties();
        props.setClientId("tulospalvelu-demofeed");
        if (embedded) {
            props.setEmbedded(true);
            props.setPort(Integer.parseInt(port));
        } else {
            props.setUrl("tcp://" + host + ":" + port);
            props.setUsername("tulospalvelu");
            props.setPassword("tulospalvelu");
        }
        LiveMqttPublisher publisher = new LiveMqttPublisher(live, tulospalvelu, new MqttConnection(props));
        publisher.start();

        System.out.printf("DemoFeed: %d competitors -> %s, one split every %d ms%n",
                live.snapshot().size(),
                embedded ? "embedded broker on " + port + " (ws " + props.getWsPort() + ")"
                         : "tcp://" + host + ":" + port,
                TICK_MS);

        // Give the whole field a fresh start so the generated race is watchable
        // rather than a set of finished results.
        List<Integer> records = live.snapshot().stream()
                .map(c -> tulospalvelu.getCompetitorByKilpno(c.kilpno()).recordIndex)
                .toList();
        for (int record : records) {
            live.onStatus(record, '-');
            for (int order = 0; order <= tulospalvelu.getValuku(); order++) {
                live.onSplit(record, 0, order, 0);
            }
        }

        Random random = new Random(42);
        int[] elapsed = new int[records.size()];
        for (int i = 0; i < elapsed.length; i++) {
            elapsed[i] = 300_000 + random.nextInt(240_000);
        }

        // Walk each competitor through control 1, 2, 3 and then the finish.
        for (int order : new int[]{1, 2, 3, 0}) {
            for (int i = 0; i < records.size(); i++) {
                int step = 240_000 + random.nextInt(180_000);
                elapsed[i] += step;
                live.onSplit(records.get(i), 0, order == 0 ? 0 : order, elapsed[i]);
                Thread.sleep(TICK_MS);
            }
        }
        System.out.println("DemoFeed: race complete, holding state (Ctrl-C to stop)");
        Thread.currentThread().join();
    }
}
