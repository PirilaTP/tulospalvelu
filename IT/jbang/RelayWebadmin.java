///usr/bin/env jbang "$0" "$@" ; exit $?
//JAVA 21
//SOURCES Harness.java
//DEPS org.jetbrains.pty4j:pty4j:0.14.0
//DEPS com.microsoft.playwright:playwright:1.66.1
//DEPS fi.pirila:pirila-comm-common:1.0.0-SNAPSHOT
//DEPS fi.pirila:pirila-udp:1.0.0-SNAPSHOT
//DEPS io.netty:netty-all:4.2.22.Final

/**
 * webadmin with a relay competition, end to end.
 *
 * Topology:   webadmin J1 ──UDP──▶ ViestiMaali MA ──UDP──▶ P2 (Java)
 *
 * 1. In webadmin's team view a runner and card are entered for an open leg:
 *    MA stores them and passes them on to P2.
 * 2. A card another team already uses is refused with a message.
 * 3. P2 changes the runner of a leg: webadmin shows the new runner.
 *
 * Data: TPsource/V52/Tests/data/juk/smviesti2026. Needs ViestiMaali (make),
 * webadmin (mvn package) and pirila-comm installed.
 */

import com.microsoft.playwright.*;
import fi.pirila.tulospalvelu.TulospalveluConnection;
import fi.pirila.tulospalvelu.relay.*;
import io.netty.bootstrap.Bootstrap;
import io.netty.channel.*;
import io.netty.channel.nio.NioEventLoopGroup;
import io.netty.channel.socket.nio.NioDatagramChannel;

import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.file.*;
import java.util.*;
import java.util.concurrent.*;

import static java.lang.System.out;

public class RelayWebadmin {

    static final int MA_J1 = 47901, MA_P2 = 47902, J1 = 47921, P2 = 47912, HTTP = 48190;

    public static void main(String[] args) throws Exception {
        out.println("=".repeat(70));
        out.println("TEST: webadmin with a relay competition (team view)");
        out.println("=".repeat(70));
        Path ma = dataDir("relay_web_MA", "Kone=MA",
                "yhteys1=udp:" + MA_J1 + "/127.0.0.1:" + J1,
                "yhteys2=udp:" + MA_P2 + "/127.0.0.1:" + P2);
        Path j1 = dataDir("relay_web_J1", "Kone=J1", "yhteys1=udp:" + J1 + "/127.0.0.1:" + MA_J1);
        Path kilp = ma.resolve("KILP.DAT");
        RelayLayout layout = RelayLayout.fromKilpSrj(ma.resolve("KilpSrj.xml"));
        List<RelayTeam> all = RelayKilpReader.read(kilp, layout);
        RelayTeam team = all.stream().filter(t -> t.classIndex() == 0 && !t.leg(3).hasRunner()).findFirst().orElseThrow();
        RelayTeam other = all.stream().filter(t -> t.bib() != team.bib() && t.leg(1).badge() > 0).findFirst().orElseThrow();
        RelayTeam third = all.stream().filter(t -> t.bib() != team.bib() && t.bib() != other.bib()
                && t.leg(2).hasRunner()).findFirst().orElseThrow();
        out.printf("%n  edit: %d %s leg 3; card of %d leg 1: %d; P2 changes %d leg 2%n",
                team.bib(), team.displayName(), other.bib(), other.leg(1).badge(), third.bib());

        Map<String, Boolean> results = new LinkedHashMap<>();
        BlockingQueue<RelayProtocol.LegMessage> atP2 = new LinkedBlockingQueue<>();
        EventLoopGroup elg = new NioEventLoopGroup();
        try (Harness.HkMaali viesti = new Harness.HkMaali(ma, Harness.JUKMAALI);
             Harness.Webadmin wb = new Harness.Webadmin(j1, HTTP);
             Playwright pw = Playwright.create()) {
            out.println("\n1. Starting ViestiMaali MA, webadmin J1 and P2...");
            viesti.start();
            viesti.acceptAndWait();
            wb.start();
            TulospalveluConnection p2 = TulospalveluConnection.relay("127.0.0.1", MA_P2, "P2",
                    RelayKilpReader.readNumrec(kilp));
            p2.setRelayListener(new RelayListener() {
                @Override public void onRelayLeg(RelayProtocol.LegMessage m) { atP2.add(m); }
            });
            Channel c2 = new Bootstrap().group(elg).channel(NioDatagramChannel.class)
                    .handler(new ChannelInitializer<NioDatagramChannel>() {
                        @Override protected void initChannel(NioDatagramChannel ch) { ch.pipeline().addLast(p2); }
                    }).bind(P2).sync().channel();
            results.put("P2 handshake", p2.awaitConnected(20, TimeUnit.SECONDS));

            Browser browser = pw.chromium().launch();
            Page page = browser.newContext(new Browser.NewContextOptions().setViewportSize(1400, 900)).newPage();
            page.navigate("http://localhost:" + HTTP + "/joukkueet");
            page.waitForTimeout(3000);
            results.put("team view listed", page.locator("vaadin-grid").innerText().contains(team.displayName())
                    || page.locator("vaadin-grid-cell-content").count() > 10);

            out.println("\n2. webadmin: runner and card for leg 3 of " + team.bib());
            openTeam(page, team.bib());
            fill(page, "Sukunimi", 2, "Selaininen");
            fill(page, "Etunimi", 2, "Säde");
            fill(page, "Emit-kortti", 2, "7700770");
            page.locator("vaadin-button:has-text('Tallenna')").click();
            page.waitForTimeout(2500);
            results.put("saved message", page.locator("vaadin-notification-card").allInnerTexts().stream()
                    .anyMatch(t -> t.contains("Tallennettu")));
            RelayLeg stored = poll(() -> RelayKilpReader.readTeam(kilp, layout, team.recordIndex()).leg(3),
                    l -> "Selaininen".equals(l.surname()), 10);
            results.put("MA stored the runner", stored != null && stored.badge() == 7700770 && "Säde".equals(stored.firstName()));
            RelayProtocol.LegMessage fwd = atP2.poll(10, TimeUnit.SECONDS);
            results.put("MA passed it on to P2", fwd != null && fwd.leg() == 3
                    && "Selaininen".equals(RelayLeg.decode(fwd.legData(), 0, 0).surname()));

            out.println("\n3. webadmin: a card in use is refused");
            fill(page, "Emit-kortti", 1, String.valueOf(other.leg(1).badge()));
            page.locator("vaadin-button:has-text('Tallenna')").click();
            page.waitForTimeout(1000);
            String err = (String) page.locator("vaadin-integer-field").nth(1).evaluate("e => e.invalid ? e.errorMessage : null");
            results.put("card in use refused", err != null && err.startsWith("Käytössä: " + other.bib()));
            out.println("   message: " + err);

            out.println("\n4. P2 changes the runner of " + third.bib() + " leg 2");
            byte[] leg = RelayKilpReader.readLeg(kilp, layout, third.recordIndex(), 2);
            RelayLeg.putName(leg, 0, "Vaihdettu", "Juoksija");
            p2.sendRelayLeg(third.recordIndex(), third.bib(), 2, RelayProtocol.LegField.NAME.flag, leg).get(10, TimeUnit.SECONDS);
            page.locator("vaadin-button:has-text('Sulje')").click();
            page.waitForTimeout(800);
            openTeam(page, third.bib());
            boolean shown = false;
            for (int i = 0; i < 20 && !shown; i++) {
                page.waitForTimeout(500);
                shown = "Vaihdettu".equals(page.getByLabel("Sukunimi").nth(1).inputValue());
            }
            results.put("webadmin shows P2's change", shown);

            out.println("\n5. webadmin: swap the runners of legs 1 and 2 of " + third.bib());
            RelayTeam before = RelayKilpReader.readTeam(kilp, layout, third.recordIndex());
            page.locator("vaadin-button:has-text('⇅')").first().click();   // legs 1 and 2
            page.locator("vaadin-button:has-text('Tallenna')").click();
            RelayTeam after = poll(() -> RelayKilpReader.readTeam(kilp, layout, third.recordIndex()),
                    t -> t.leg(1).surname().equals(before.leg(2).surname())
                            && t.leg(2).surname().equals(before.leg(1).surname()), 10);
            results.put("legs 1 and 2 swapped", after != null
                    && after.leg(2).surname().equals(before.leg(1).surname())
                    && after.leg(1).badge() == before.leg(2).badge() && after.leg(2).badge() == before.leg(1).badge());
            out.println("\n6. webadmin: drag the runner of leg 3 to leg 1 of " + third.bib());
            RelayTeam beforeDrag = RelayKilpReader.readTeam(kilp, layout, third.recordIndex());
            Locator legs = page.locator("vaadin-horizontal-layout:has(> span[draggable=true])");
            legs.nth(2).locator("span[draggable=true]").dragTo(legs.nth(0));
            page.waitForTimeout(800);
            out.println("   leg 1 after drag: " + page.getByLabel("Sukunimi").nth(0).inputValue()
                    + " (leg 3 was " + beforeDrag.leg(3).surname() + ")");
            page.locator("vaadin-button:has-text('Tallenna')").click();
            // Leg 3's runner to leg 1, the runners of legs 1 and 2 one leg on.
            RelayTeam dragged = poll(() -> RelayKilpReader.readTeam(kilp, layout, third.recordIndex()),
                    t -> t.leg(1).surname().equals(beforeDrag.leg(3).surname())
                            && t.leg(2).surname().equals(beforeDrag.leg(1).surname())
                            && t.leg(3).surname().equals(beforeDrag.leg(2).surname()), 10);
            results.put("drag and drop order", dragged != null);
            page.navigate("http://localhost:" + HTTP + "/yleistilanne");
            page.waitForTimeout(2500);
            String summary = page.locator("vaadin-app-layout").innerText();
            results.put("Yleistilanne: 653 teams", summary.contains("Koko kisa") && summary.contains("653")
                    && summary.contains("Joukkueita"));
            page.screenshot(new Page.ScreenshotOptions().setPath(Harness.SCRIPT_DIR.resolve("relay-webadmin-summary.png")));
            String drawer = page.locator("vaadin-app-layout").innerText();
            results.put("drawer: competition and kind", drawer.contains("SM-viesti 2026") && drawer.contains("Viesti"));
            page.screenshot(new Page.ScreenshotOptions().setPath(Harness.SCRIPT_DIR.resolve("relay-webadmin.png")));
            browser.close();
            c2.close().sync();
        } finally {
            elg.shutdownGracefully();
        }
        boolean ok = results.values().stream().allMatch(b -> b);
        out.println("\n" + "=".repeat(70));
        results.forEach((k, v) -> out.printf("    %-30s %s%n", k + ":", Harness.tag(v)));
        out.println("    " + (ok ? "PASS ✓" : "FAIL — see /tmp/webadmin-" + HTTP + ".log"));
        if (ok) { Harness.deleteRecursive(ma); Harness.deleteRecursive(j1); }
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

    static void openTeam(Page page, int bib) {
        Locator search = page.locator("vaadin-text-field[placeholder='Numero, joukkue tai juoksija'] input");
        search.fill(String.valueOf(bib));
        search.press("Enter");
        page.waitForTimeout(1200);
        page.locator("vaadin-grid-cell-content").filter(new Locator.FilterOptions().setHasText(
                java.util.regex.Pattern.compile("^" + bib + "$"))).first().click();
        page.waitForTimeout(1000);
    }

    static void fill(Page page, String field, int index, String value) {
        Locator input = page.getByLabel(field).nth(index);
        input.fill(value);
        input.press("Tab");
    }

    interface Read<T> { T get() throws Exception; }

    static <T> T poll(Read<T> read, java.util.function.Predicate<T> ok, int seconds) throws Exception {
        long end = System.currentTimeMillis() + seconds * 1000L;
        while (System.currentTimeMillis() < end) {
            T v = read.get();
            if (ok.test(v)) return v;
            Thread.sleep(500);
        }
        return null;
    }
}
