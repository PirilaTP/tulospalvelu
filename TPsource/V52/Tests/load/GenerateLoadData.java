///usr/bin/env jbang "$0" "$@" ; exit $?
//JAVA 21

// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see TPsource/V52/Tp/RestApp.h.

/*
 * Test data for the REST API load test (requirement V-KUO-1,
 * doc/rest-api-toteutus.md 9.10).
 *
 * Writes a competition folder that HkKisaWin or ViestiWin opens directly:
 * KilpSrj.xml (classes, split points), KILP.DAT (competitors or teams),
 * laskenta.cfg (RESTAPI=1), restapi.xml (limits for the load test) and
 * Init.cfg (opens the competition at start).
 *
 *   --domain hk|relay       individual competition or relay (3 legs)
 *   --variant many|single   100 classes or one class
 *   --count 3000            competitors (hk) or teams (relay)
 *   --splits 10             split points per class (per leg in the relay)
 *   --out <dir>             target folder (created; KILP.DAT is overwritten)
 *   --seed 1                random seed (the same seed gives the same file)
 *   --udp-port 15901        add a receive-only UDP workstation connection on
 *                           this port for ResultStream.java (0 = none)
 *   --no-api                no RESTAPI line (baseline of the result stream)
 *   --shootings 0           shootings per class (hk: a biathlon competition)
 *                           or per leg (relay); 0 = none. For the entry
 *                           tests of the contract test (phase 5 batch 5).
 *
 * The race is "half way": about 60 % have finished, 25 % are on the course
 * with some splits, 10 % have not started, 3 % did not finish and 2 % are
 * disqualified. Times are whole seconds, so ties occur.
 *
 * KILP.DAT layout: doc/arkkitehtuuri/tiedostomuodot.md (HK record:
 * Hk/HkDat.cpp field tables, 360 + n_pv * (152 + (valuku + 2) * 8) bytes;
 * relay record: Juk/vdat.cpp pack, 138 + legs * (148 + (valuku + 1) * 6)
 * bytes). Clock times are stored relative to t0 = 12 h, "no time" is
 * TMAALI0 = -24 h except HK split and finish times, where it is 0.
 */

import java.io.IOException;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.security.MessageDigest;
import java.util.HexFormat;
import java.util.Random;

public class GenerateLoadData {

    static final int SEK = 1000;
    static final int TUNTI = 3600 * SEK;
    static final int T0 = 12;                    // HkGlobals.cpp / VGlobals.cpp: t0 = 12
    static final int TMAALI0 = -24 * TUNTI;
    static final int START_CLOCK = 10 * TUNTI;   // first start 10:00
    static final String OPS_KEY = "load-test-operations";
    static final String SAFETY_KEY = "load-test-safety";

    static final String[] FIRST = {"Aino", "Eero", "Helmi", "Juho", "Kaisa", "Lauri", "Mikko", "Noora",
            "Olli", "Pia", "Risto", "Saara", "Tapio", "Ulla", "Veera", "Aleksi", "Emma", "Ilkka", "Johanna", "Kalle"};
    static final String[] LAST = {"Aalto", "Berg", "Halonen", "Heikkinen", "Hämäläinen", "Järvinen", "Kallio",
            "Koskinen", "Laine", "Lehtonen", "Mäkelä", "Nieminen", "Ojala", "Peltonen", "Rantanen", "Salminen",
            "Toivonen", "Virtanen", "Väisänen", "Öhman"};

    String domain = "hk", variant = "many";
    int count = 3000, splits = 10, udpPort = 0, shootings = 0;
    long seed = 1;
    boolean api = true;
    Path out;
    Random rnd;

    public static void main(String[] args) throws Exception {
        GenerateLoadData g = new GenerateLoadData();
        for (int i = 0; i < args.length; i++) {
            String v = i + 1 < args.length ? args[i + 1] : "";
            switch (args[i]) {
                case "--domain" -> { g.domain = v; i++; }
                case "--variant" -> { g.variant = v; i++; }
                case "--count" -> { g.count = Integer.parseInt(v); i++; }
                case "--splits" -> { g.splits = Integer.parseInt(v); i++; }
                case "--seed" -> { g.seed = Long.parseLong(v); i++; }
                case "--udp-port" -> { g.udpPort = Integer.parseInt(v); i++; }
                case "--no-api" -> g.api = false;
                case "--shootings" -> { g.shootings = Integer.parseInt(v); i++; }
                case "--out" -> { g.out = Path.of(v); i++; }
                default -> throw new IllegalArgumentException("unknown argument " + args[i]);
            }
        }
        if (g.out == null || !(g.domain.equals("hk") || g.domain.equals("relay"))
                || !(g.variant.equals("many") || g.variant.equals("single")))
            throw new IllegalArgumentException("usage: --domain hk|relay --variant many|single --out <dir>");
        g.rnd = new Random(g.seed);
        Files.createDirectories(g.out);
        int classes = g.variant.equals("single") ? 1 : 100;
        if (g.domain.equals("hk")) g.writeHk(classes); else g.writeRelay(classes);
        g.writeConfig();
        System.out.printf("%s: %s, %d classes, %d %s, %d splits%n", g.out.toAbsolutePath(), g.domain,
                classes, g.count, g.domain.equals("hk") ? "competitors" : "teams", g.splits);
    }

    // ------------------------------------------------------------ common

    String className(int c, int classes) { return classes == 1 ? "H21" : String.format("K%03d", c + 1); }

    int code(int split) { return 31 + split; }

    String clock(int ms) {   // HH:MM:SS of a clock time (ms of day)
        int s = ms / 1000;
        return String.format("%02d:%02d:%02d", s / 3600, s / 60 % 60, s % 60);
    }

    static String xml(String s) { return s.replace("&", "&amp;").replace("<", "&lt;").replace(">", "&gt;"); }

    /** Outcome of one competitor or leg: 'F' finished, 'R' running, 'N' not started, 'K' dnf, 'H' dsq. */
    char outcome() {
        int r = rnd.nextInt(100);
        return r < 60 ? 'F' : r < 85 ? 'R' : r < 95 ? 'N' : r < 98 ? 'K' : 'H';
    }

    /** Elapsed times of the splits (index 0..splits-1) and the finish, whole seconds. */
    int[] times(int baseSeconds) {
        int finish = baseSeconds + rnd.nextInt(baseSeconds);   // spread x1 .. x2
        int[] t = new int[splits + 1];
        for (int i = 0; i < splits; i++)
            t[i] = (int) ((long) finish * (i + 1) / (splits + 1)) + rnd.nextInt(20) - 10;
        for (int i = 1; i < splits; i++)
            if (t[i] <= t[i - 1]) t[i] = t[i - 1] + 1;
        t[splits] = Math.max(finish, t[splits - 1] + 1);
        for (int i = 0; i <= splits; i++) t[i] *= SEK;
        return t;
    }

    void writeConfig() throws Exception {
        // YHTEYSn=UDPI:<port>:AUTO (Hk/HkInit.cpp, Juk/VInit.cpp getipparam):
        // receive only, the reply address is learned from the datagrams.
        String cfg = (api ? "RESTAPI=1\r\n" : "") + (udpPort > 0 ? "YHTEYS1=UDPI:" + udpPort + ":AUTO\r\n" : "");
        Files.writeString(out.resolve("laskenta.cfg"), cfg, StandardCharsets.ISO_8859_1);
        // Unacknowledged packets of an earlier run would make the program ask about them.
        Files.deleteIfExists(out.resolve("COMFILE.DAT"));
        Files.writeString(out.resolve("Init.cfg"),
                "TULOSP\r\nAVAA\r\nCFG=" + out.toAbsolutePath().resolve("laskenta.cfg") + "\r\n",
                StandardCharsets.ISO_8859_1);
        String hash = HexFormat.of().formatHex(MessageDigest.getInstance("SHA-256")
                .digest(OPS_KEY.getBytes(StandardCharsets.UTF_8)));
        String safetyHash = HexFormat.of().formatHex(MessageDigest.getInstance("SHA-256")
                .digest(SAFETY_KEY.getBytes(StandardCharsets.UTF_8)));
        Files.writeString(out.resolve("restapi.xml"), """
                <?xml version="1.0" encoding="UTF-8"?>
                <!-- Load test configuration written by Tests/load/GenerateLoadData.java.
                     The operations key is "%s" (test data only). -->
                <restapi version="1">
                  <server port="8080" bind_address="127.0.0.1" max_connections="256" trusted_proxies="127.0.0.1"/>
                  <auth mode="on" anonymous_roles="public,commentator">
                    <key client_id="load-ops" description="Load test statistics" sha256="%s" roles="operations"/>
                    <key client_id="load-safety" description="Load test safety clients" sha256="%s" roles="safety"/>
                  </auth>
                  <rate_limit requests_per_min_per_key="1000000"/>
                </restapi>
                """.formatted(OPS_KEY, hash, safetyHash), StandardCharsets.UTF_8);
    }

    static void writeKilpDat(Path p, int recl, byte[][] records) throws IOException {
        ByteBuffer b = ByteBuffer.allocate(recl * (records.length + 1)).order(ByteOrder.LITTLE_ENDIAN);
        // Header record 0 (dbboxm/dbbox1.cpp): firstfree none, numberfree 0,
        // int1 0, int2 = number of records including the header.
        b.putShort(0, (short) 0xFFFF);
        b.putShort(2, (short) 0);
        b.putShort(4, (short) 0);
        b.putShort(6, (short) (records.length + 1));
        for (int i = 0; i < records.length; i++)
            b.put(recl * (i + 1), records[i]);
        Files.write(p, b.array());
    }

    static void wtext(ByteBuffer b, int off, int count, String s) {   // UTF-16LE, zero-filled
        for (int i = 0; i < count - 1 && i < s.length(); i++) b.putChar(off + 2 * i, s.charAt(i));
    }

    static void ctext(ByteBuffer b, int off, int count, String s) {   // 8-bit UTF-8, zero-filled
        byte[] u = s.getBytes(StandardCharsets.UTF_8);
        for (int i = 0; i < count - 1 && i < u.length; i++) b.put(off + i, u[i]);
    }

    // ---------------------------------------------------------------- HK

    void writeHk(int classes) throws Exception {
        StringBuilder x = new StringBuilder();
        x.append("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\r\n<Event>\r\n<Software>\r\n<VersionId>HK520</VersionId>\r\n")
                .append("<FileFormat>\r\n<Races>1</Races>\r\n<Intermediaries>").append(splits)
                .append("</Intermediaries>\r\n</FileFormat>\r\n</Software>\r\n<EventData>\r\n<EventCode>LOAD</EventCode>\r\n")
                .append("<Title>Kuormitustesti ").append(classes == 1 ? "1 sarja" : classes + " sarjaa")
                .append("</Title>\r\n")
                .append(shootings > 0 ? "<Sport>\r\n<Discipline>Biathlon</Discipline>\r\n</Sport>\r\n" : "")
                .append("<RaceCount>1</RaceCount>\r\n<ClassCount>").append(classes)
                .append("</ClassCount>\r\n</EventData>\r\n<Races>\r\n<Race RaceNo=\"1\">\r\n<Date>2026-12-01</Date>\r\n")
                .append("</Race>\r\n</Races>\r\n<Classes>\r\n");
        int perClass = (count + classes - 1) / classes;
        int interval = Math.max(1, 7200 / perClass);
        for (int c = 0; c < classes; c++) {
            x.append("<Class ClassNo=\"").append(c + 1).append("\">\r\n<ClassId>").append(className(c, classes))
                    .append("</ClassId>\r\n<FirstRace>1</FirstRace>\r\n<LastRace>1</LastRace>\r\n<Races>\r\n")
                    .append("<Race RaceNo=\"1\">\r\n<Distance>\r\n<Value>10 km</Value>\r\n</Distance>\r\n")
                    .append("<FirstStart>").append(clock(START_CLOCK)).append("</FirstStart>\r\n<StartInterval>")
                    .append(interval).append("</StartInterval>\r\n")
                    .append(shootings > 0 ? "<PenaltyCount>" + shootings + "</PenaltyCount>\r\n" : "")
                    .append("<Intermediaries>\r\n");
            for (int s = 0; s < splits; s++)
                x.append("<Intermediary Order=\"").append(s + 1).append("\">\r\n<Distance>").append(s + 1)
                        .append(" km</Distance>\r\n<Id>").append(code(s)).append("</Id>\r\n<Public>Yes</Public>\r\n</Intermediary>\r\n");
            x.append("</Intermediaries>\r\n</Race>\r\n</Races>\r\n</Class>\r\n");
        }
        x.append("</Classes>\r\n</Event>\r\n");
        Files.writeString(out.resolve("KilpSrj.xml"), x, StandardCharsets.UTF_8);

        int stage = 152 + (splits + 2) * 8;
        int recl = 360 + stage;
        byte[][] recs = new byte[count][];
        for (int i = 0; i < count; i++) {
            int cls = i % classes;
            int nInClass = i / classes;
            ByteBuffer b = ByteBuffer.allocate(recl).order(ByteOrder.LITTLE_ENDIAN);
            int bib = i + 1;
            b.putShort(0, (short) 0);                     // kilpstatus: active
            b.putShort(2, (short) bib);                   // kilpno
            b.putInt(4, 100000 + bib);                    // lisno[0]: national id
            if (bib % 3 == 0) b.putInt(8, 500000 + bib);  // lisno[1]: IOF id for a third
            wtext(b, 12, 10, "LT" + bib);                 // wrkoodi
            wtext(b, 48, 25, LAST[rnd.nextInt(LAST.length)]);
            wtext(b, 98, 25, FIRST[rnd.nextInt(FIRST.length)]);
            wtext(b, 180, 32, "Seura " + (1 + rnd.nextInt(150)));
            wtext(b, 340, 4, "FIN");
            b.putShort(348, (short) cls);                 // sarja
            int p = 360;                                  // stage 1
            b.putShort(p + 62, (short) cls);              // stage sarja
            b.putShort(p + 66, (short) bib);              // stage bib
            int start = START_CLOCK + nInClass * interval * SEK;
            int tl = start - T0 * TUNTI;
            b.putInt(p + 124, tl);                        // tlahto
            char o = outcome();
            char status = o == 'K' ? 'K' : o == 'H' ? 'H' : '-';
            b.putChar(p + 128, status);                   // keskhyl
            int va = p + 152;                             // va[0] start, va[1] finish, va[2..] splits
            b.putInt(va, tl);
            if (o != 'N') {
                int[] t = times(1800 + rnd.nextInt(1800));
                int reached = switch (o) {
                    case 'F', 'H' -> splits + 1;
                    case 'R' -> rnd.nextInt(splits + 1);
                    default -> rnd.nextInt(splits);     // dnf
                };
                for (int s = 0; s < Math.min(reached, splits); s++) b.putInt(va + (s + 2) * 8, t[s]);
                if (reached == splits + 1) b.putInt(va + 8, t[splits]);
            }
            recs[i] = b.array();
        }
        writeKilpDat(out.resolve("KILP.DAT"), recl, recs);
    }

    // ------------------------------------------------------------- relay

    static final int LEGS = 3;

    void writeRelay(int classes) throws Exception {
        StringBuilder x = new StringBuilder();
        x.append("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\r\n<Event>\r\n<Software>\r\n<VersionId>tp-load</VersionId>\r\n")
                .append("<FileFormat>\r\n<Legs>").append(LEGS).append("</Legs>\r\n<Intermediaries>").append(splits)
                .append("</Intermediaries>\r\n</FileFormat>\r\n</Software>\r\n<EventData>\r\n<Title>Kuormitustesti viesti</Title>\r\n")
                .append("<LegCount>").append(LEGS).append("</LegCount>\r\n<ClassCount>").append(classes)
                .append("</ClassCount>\r\n</EventData>\r\n<Classes>\r\n");
        for (int c = 0; c < classes; c++) {
            x.append("<Class ClassNo=\"").append(c + 1).append("\">\r\n<ClassId>").append(className(c, classes))
                    .append("</ClassId>\r\n<StartTime>").append(clock(START_CLOCK)).append("</StartTime>\r\n<LegCount>")
                    .append(LEGS).append("</LegCount>\r\n<Legs>\r\n");
            for (int l = 0; l < LEGS; l++) {
                x.append("<Leg LegNo=\"").append(l + 1).append("\">\r\n")
                        .append(shootings > 0 ? "<PenaltyCount>" + shootings + "</PenaltyCount>\r\n" : "")
                        .append("<Intermediaries>\r\n");
                for (int s = 0; s < splits; s++)
                    x.append("<Intermediary Order=\"").append(s + 1).append("\">\r\n<Distance>").append(s + 1)
                            .append("</Distance>\r\n<Id>").append(code(s)).append("</Id>\r\n<Public>Yes</Public>\r\n</Intermediary>\r\n");
                x.append("</Intermediaries>\r\n</Leg>\r\n");
            }
            x.append("</Legs>\r\n</Class>\r\n");
        }
        x.append("</Classes>\r\n</Event>\r\n");
        Files.writeString(out.resolve("KilpSrj.xml"), x, StandardCharsets.UTF_8);

        int base = 138, legSize = 148 + (splits + 1) * 6;
        int recl = base + LEGS * legSize;
        byte[][] recs = new byte[count][];
        for (int i = 0; i < count; i++) {
            ByteBuffer b = ByteBuffer.allocate(recl).order(ByteOrder.LITTLE_ENDIAN);
            int bib = i + 1;
            b.putShort(0, (short) 0);                       // kilpstatus
            b.putShort(2, (short) bib);                     // kilpno
            ctext(b, 8, 51, "Seura " + (1 + i / 2));       // seura
            b.putShort(59, (short) (1 + i % 2));            // joukkue
            b.putShort(61, (short) (i % classes));          // sarja
            ctext(b, 63, 4, "FIN");                        // maa
            int legStart = START_CLOCK - T0 * TUNTI;        // mass start of leg 1
            boolean stopped = false;
            for (int l = 0; l < LEGS; l++) {
                int o = base + l * legSize;
                // Relay names are "Sukunimi|Etunimi" (osrec::setNimi, Juk/vkilp.cpp).
                ctext(b, o, 41, LAST[rnd.nextInt(LAST.length)] + "|" + FIRST[rnd.nextInt(FIRST.length)]);
                b.putInt(o + 41, 200000 + bib * 10 + l);    // lisno
                b.putInt(o + 132, TMAALI0);                 // ylahto: no own start
                char oc = stopped ? 'N' : outcome();
                b.put(o + 137, (byte) (oc == 'K' ? 'K' : oc == 'H' ? 'H' : '-'));   // keskhyl
                int va = o + 148;                           // va[0] finish, va[1..] splits: aika, sija
                for (int s = 0; s <= splits; s++) b.putInt(va + s * 6, TMAALI0);
                if (oc == 'N' || stopped) { stopped = true; continue; }
                int[] t = times(1500 + rnd.nextInt(1200));
                int reached = switch (oc) {
                    case 'F', 'H' -> splits + 1;
                    case 'R' -> rnd.nextInt(splits + 1);
                    default -> rnd.nextInt(splits);
                };
                for (int s = 0; s < Math.min(reached, splits); s++) b.putInt(va + (s + 1) * 6, legStart + t[s]);
                if (reached == splits + 1) {
                    b.putInt(va, legStart + t[splits]);
                    legStart += t[splits];
                } else
                    stopped = true;                         // later legs have not started
                if (oc == 'K' || oc == 'H') stopped = true;
            }
            recs[i] = b.array();
        }
        writeKilpDat(out.resolve("KILP.DAT"), recl, recs);
    }
}
