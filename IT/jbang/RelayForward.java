///usr/bin/env jbang "$0" "$@" ; exit $?
//JAVA 21
//SOURCES Harness.java
//DEPS org.jetbrains.pty4j:pty4j:0.14.0
//DEPS com.microsoft.playwright:playwright:1.66.1
//DEPS fi.pirila:pirila-comm-common:1.0.0-SNAPSHOT
//DEPS fi.pirila:pirila-udp:1.0.0-SNAPSHOT
//DEPS io.netty:netty-all:4.2.22.Final

/**
 * The relay messages of pirila-comm against a real relay station.
 *
 * Topology:   P1 (Java) ──UDP──▶ ViestiMaali MA ──UDP──▶ P2 (Java)
 *
 * P1 sends a runner and card for an open leg (OSUUST), an intermediate and a
 * changeover time (VAIN_TULOST) and a status (TARKT). Checked: MA stores each in
 * its KILP.DAT, and MA passes each on to P2 built from its own record (Juk/VCom.cpp
 * laheta), so P2 also tests reading the messages the C++ side makes. MA adds the
 * positions to the times it passes on, and passes a status on as the whole leg
 * (OSUUST with the status bit) rather than as TARKT.
 *
 * Data: TPsource/V52/Tests/data/juk/smviesti2026. Needs the Linux build of
 * ViestiMaali (cd TPsource/V52 && make) and pirila-comm installed.
 */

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

public class RelayForward {

    static final int MA_P1 = 47801, MA_P2 = 47802, P1 = 47811, P2 = 47812;
    // Times are ms from t0 = 12:00; the class starts at 11:00.
    static final int CLASS_START = -3_600_000;

    public static void main(String[] args) throws Exception {
        out.println("=".repeat(70));
        out.println("TEST: relay messages via ViestiMaali (OSUUST, VAIN_TULOST, TARKT)");
        out.println("=".repeat(70));
        if (!Files.exists(Harness.JUKMAALI)) {
            out.println("FAIL: " + Harness.JUKMAALI + " not found — run make in TPsource/V52");
            System.exit(1);
        }
        Path dir = Harness.SCRIPT_DIR.resolve("test_data_relay_MA");
        Harness.deleteRecursive(dir);
        Files.createDirectories(dir);
        for (String f : List.of("KILP.DAT", "KilpSrj.xml")) {
            Files.copy(Harness.RELAY_DATA.resolve(f), dir.resolve(f));
        }
        Files.writeString(dir.resolve("laskenta.cfg"), String.join("\n",
                "Kone=MA",
                "yhteys1=udp:" + MA_P1 + "/127.0.0.1:" + P1,
                "yhteys2=udp:" + MA_P2 + "/127.0.0.1:" + P2, ""));
        Path kilp = dir.resolve("KILP.DAT");
        RelayLayout layout = RelayLayout.fromKilpSrj(dir.resolve("KilpSrj.xml"));
        int nrec = RelayKilpReader.readNumrec(kilp);
        // A team of the first class whose third leg has no runner yet.
        RelayTeam team = RelayKilpReader.read(kilp, layout).stream()
                .filter(t -> t.classIndex() == 0 && !t.leg(3).hasRunner()).findFirst().orElseThrow();
        out.printf("%n  team %d %s (record %d), leg 3 open%n", team.bib(), team.displayName(), team.recordIndex());

        Map<String, Boolean> results = new LinkedHashMap<>();
        BlockingQueue<Object> atP2 = new LinkedBlockingQueue<>();
        EventLoopGroup elg = new NioEventLoopGroup();
        try (Harness.HkMaali ma = new Harness.HkMaali(dir, Harness.JUKMAALI)) {
            out.println("\n1. Starting ViestiMaali MA...");
            ma.start();
            ma.acceptAndWait();
            out.println("   main menu reached");

            TulospalveluConnection p1 = TulospalveluConnection.relay("127.0.0.1", MA_P1, "P1", nrec);
            TulospalveluConnection p2 = TulospalveluConnection.relay("127.0.0.1", MA_P2, "P2", nrec);
            p2.setRelayListener(new RelayListener() {
                @Override public void onRelayLeg(RelayProtocol.LegMessage m) { atP2.add(m); }
                @Override public void onRelayTime(RelayProtocol.TimeMessage m) { atP2.add(m); }
                @Override public void onRelayStatus(RelayProtocol.StatusMessage m) { atP2.add(m); }
                @Override public void onRelayTeam(RelayProtocol.TeamMessage m) { atP2.add(m); }
            });
            Channel c1 = bind(elg, p1, P1), c2 = bind(elg, p2, P2);
            boolean h1 = p1.awaitConnected(20, TimeUnit.SECONDS), h2 = p2.awaitConnected(20, TimeUnit.SECONDS);
            results.put("handshake with stage 0", h1 && h2);
            out.println("\n2. Handshakes: P1 " + h1 + ", P2 " + h2);

            out.println("\n3. P1 → OSUUST: runner and card for leg 3");
            byte[] leg = RelayKilpReader.readLeg(kilp, layout, team.recordIndex(), 3);
            RelayLeg.putName(leg, 0, "Testinen", "Täyttö");
            ByteBuffer.wrap(leg).order(ByteOrder.LITTLE_ENDIAN).putInt(RelayLeg.OFF_BADGE, 7654321);
            boolean ack = p1.sendRelayLeg(team.recordIndex(), team.bib(), 3,
                    RelayProtocol.LegField.NAME.flag | RelayProtocol.LegField.BADGE.flag, leg).get(10, TimeUnit.SECONDS);
            RelayProtocol.LegMessage fwdLeg = await(atP2, RelayProtocol.LegMessage.class, 10);
            RelayLeg stored = readLeg(kilp, layout, team, 3, 10, l -> "Testinen".equals(l.surname()));
            results.put("OSUUST acknowledged", ack);
            results.put("OSUUST stored by MA", stored != null && stored.badge() == 7654321
                    && "Täyttö".equals(stored.firstName()));
            RelayLeg fwd = fwdLeg == null ? null : RelayLeg.decode(fwdLeg.legData(), 0, 0);
            results.put("OSUUST passed on to P2", fwdLeg != null && fwdLeg.leg() == 3
                    && fwdLeg.dk() == team.recordIndex() && "Testinen".equals(fwd.surname())
                    && fwd.badge() == 7654321);
            out.println("   stored: " + (stored == null ? "-" : stored.name() + " " + stored.badge())
                    + "; at P2: " + (fwdLeg == null ? "nothing" : fwd.name() + " " + fwd.badge()
                    + " mask 0x" + Integer.toHexString(fwdLeg.mask())));

            out.println("\n4. P1 → VAIN_TULOST: leg 1 intermediate 1 and changeover");
            int va1 = CLASS_START + 1_228_000, change = CLASS_START + 2_594_000;
            p1.sendRelayTime(team.recordIndex(), team.bib(), 1, 1, va1).get(10, TimeUnit.SECONDS);
            p1.sendRelayTime(team.recordIndex(), team.bib(), 1, 0, change).get(10, TimeUnit.SECONDS);
            List<RelayProtocol.TimeMessage> times = new ArrayList<>();
            for (int i = 0; i < 2; i++) {
                var t = await(atP2, RelayProtocol.TimeMessage.class, 10);
                if (t != null) times.add(t);
            }
            RelayLeg leg1 = readLeg(kilp, layout, team, 1, 10, l -> l.finishTime() == change);
            results.put("times stored by MA", leg1 != null && leg1.times()[1] == va1 && leg1.finishTime() == change);
            results.put("times passed on to P2", times.stream().anyMatch(t -> t.leg() == 1 && t.point() == 1 && t.time() == va1)
                    && times.stream().anyMatch(t -> t.leg() == 1 && t.point() == 0 && t.time() == change));
            out.println("   at P2: " + times);

            out.println("\n5. P1 → TARKT: leg 2 did not finish");
            p1.sendRelayStatus(team.recordIndex(), team.bib(), 2, 'K', "", 0).get(10, TimeUnit.SECONDS);
            // MA passes a status on as a whole leg (OSUUST) with the status bit, not as TARKT.
            RelayProtocol.LegMessage st = await(atP2, RelayProtocol.LegMessage.class, 10);
            RelayLeg leg2 = readLeg(kilp, layout, team, 2, 10, l -> l.status() == 'K');
            results.put("status stored by MA", leg2 != null);
            results.put("status passed on to P2", st != null && st.leg() == 2
                    && (st.mask() & RelayProtocol.LegField.STATUS.flag) != 0
                    && RelayLeg.decode(st.legData(), 0, 0).status() == 'K');
            out.println("   at P2: " + (st == null ? "nothing" : "OSUUST leg " + st.leg() + " mask 0x"
                    + Integer.toHexString(st.mask()) + " status " + RelayLeg.decode(st.legData(), 0, 0).status()));

            c1.close().sync();
            c2.close().sync();
        } finally {
            elg.shutdownGracefully();
        }

        boolean all = results.values().stream().allMatch(b -> b);
        out.println("\n" + "=".repeat(70));
        results.forEach((k, v) -> out.printf("    %-28s %s%n", k + ":", Harness.tag(v)));
        out.println("    " + (all ? "PASS ✓" : "FAIL"));
        if (all) Harness.deleteRecursive(dir);
        System.exit(all ? 0 : 1);
    }

    static Channel bind(EventLoopGroup elg, TulospalveluConnection conn, int port) throws InterruptedException {
        return new Bootstrap().group(elg).channel(NioDatagramChannel.class)
                .handler(new ChannelInitializer<NioDatagramChannel>() {
                    @Override protected void initChannel(NioDatagramChannel ch) { ch.pipeline().addLast(conn); }
                }).bind(port).sync().channel();
    }

    static <T> T await(BlockingQueue<Object> q, Class<T> type, int seconds) throws InterruptedException {
        long end = System.currentTimeMillis() + seconds * 1000L;
        while (System.currentTimeMillis() < end) {
            Object o = q.poll(500, TimeUnit.MILLISECONDS);
            if (type.isInstance(o)) return type.cast(o);
            if (o != null) out.println("   (also at P2: " + o + ")");
        }
        return null;
    }

    /** Polls MA's KILP.DAT until the leg matches (MA writes it when it stores the message). */
    static RelayLeg readLeg(Path kilp, RelayLayout layout, RelayTeam team, int leg, int seconds,
                            java.util.function.Predicate<RelayLeg> ok) throws Exception {
        long end = System.currentTimeMillis() + seconds * 1000L;
        while (System.currentTimeMillis() < end) {
            RelayLeg l = RelayKilpReader.readTeam(kilp, layout, team.recordIndex()).leg(leg);
            if (ok.test(l)) return l;
            Thread.sleep(500);
        }
        return null;
    }
}
