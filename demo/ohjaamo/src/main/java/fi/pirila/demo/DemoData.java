package fi.pirila.demo;

import fi.pirila.tulospalvelu.Competitor;
import fi.pirila.tulospalvelu.KilpReader;
import org.w3c.dom.Document;
import org.w3c.dom.Element;
import org.w3c.dom.Node;
import org.w3c.dom.NodeList;

import javax.xml.parsers.DocumentBuilderFactory;
import java.io.IOException;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.file.Path;
import java.time.LocalTime;
import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;
import java.util.Map;

/**
 * The competition data of the demo: classes from KilpSrj.xml, competitors and
 * their start times from KILP.DAT (through pirila-comm's KilpReader).
 *
 * <p>Times in KILP.DAT are milliseconds from the competition's zero time t0,
 * 12:00 unless set otherwise (Hk/HkGlobals.cpp: t0 = 12).
 */
public final class DemoData {

    public static final int T0_MS = 12 * 3_600_000;
    private static final int DAY_MS = 24 * 3_600_000;
    // pv block (Hk/HkDef.h kilppvtp, KilpReader): tlahto at 124, va[0].vatulos at 152.
    private static final int PV_TLAHTO = 124;
    private static final int PV_VA0 = 152;

    /** One class: its index in KILP.DAT, id, course length and intermediate distances (km). */
    public record ClassInfo(int index, String id, double km, double[] splitKm) {
    }

    /** One competitor with a start time; start is in ms from t0. */
    public record Runner(int dk, int bib, String name, int classIndex, int start) {
    }

    private DemoData() {
    }

    /** Number of intermediate time points of the competition (kilpparam.valuku). */
    public static int intermediaries(Path kilpSrj) throws IOException {
        Document doc = parse(kilpSrj);
        NodeList n = doc.getElementsByTagName("FileFormat");
        if (n.getLength() > 0) {
            String v = text((Element) n.item(0), "Intermediaries");
            if (v != null) {
                return Integer.parseInt(v.trim());
            }
        }
        return 0;
    }

    /** The competition's name: EventData/Name, or the Title the individual programs write. */
    public static String eventName(Path kilpSrj) {
        try {
            Element data = child(parse(kilpSrj).getDocumentElement(), "EventData");
            if (data == null) {
                return "";
            }
            String name = text(data, "Name");
            return (name == null || name.isBlank() ? String.valueOf(text(data, "Title")) : name).trim();
        } catch (IOException e) {
            return "";
        }
    }

    /** Classes by their index in KILP.DAT (ClassNo - 1); data of race 1. */
    public static Map<Integer, ClassInfo> readClasses(Path kilpSrj) throws IOException {
        Document doc = parse(kilpSrj);
        Map<Integer, ClassInfo> classes = new HashMap<>();
        NodeList list = doc.getElementsByTagName("Class");
        for (int i = 0; i < list.getLength(); i++) {
            Element c = (Element) list.item(i);
            int no = Integer.parseInt(c.getAttribute("ClassNo"));
            String id = text(c, "ClassId");
            Element race = firstRace(c);
            double km = 0;
            List<Double> splits = new ArrayList<>();
            if (race != null) {
                Element distance = child(race, "Distance");
                if (distance != null) {
                    km = number(text(distance, "Value"));
                }
                Element inter = child(race, "Intermediaries");
                if (inter != null) {
                    for (Node n = inter.getFirstChild(); n != null; n = n.getNextSibling()) {
                        if (n instanceof Element e && e.getTagName().equals("Intermediary")) {
                            splits.add(number(text(e, "Distance")));
                        }
                    }
                }
            }
            classes.put(no - 1, new ClassInfo(no - 1, id, km,
                    splits.stream().mapToDouble(Double::doubleValue).toArray()));
        }
        return classes;
    }

    /** Competitors that have a start time. */
    public static List<Runner> readRunners(Path kilpDat) throws IOException {
        List<Runner> runners = new ArrayList<>();
        for (Competitor c : KilpReader.read(kilpDat)) {
            if (c.kilpno <= 0 || c.startTime == Competitor.TLAHTO_NOT_SET) {
                continue;
            }
            runners.add(new Runner(c.recordIndex, c.kilpno, (c.etunimi + " " + c.sukunimi).trim(),
                    c.sarja, c.startTime));
        }
        return runners;
    }

    /** ms from t0 of a clock time today, rounded down to the minute. */
    public static int fromClock(LocalTime time) {
        return (time.toSecondOfDay() / 60) * 60_000 - T0_MS;
    }

    public static LocalTime toClock(int msFromT0) {
        return LocalTime.ofSecondOfDay((long) Math.floorMod(msFromT0 + T0_MS, DAY_MS) / 1000);
    }

    /**
     * Moves the start times (stage 1) so that the first start is at
     * {@code firstStart} and the gaps between starts are divided by
     * {@code compress}. Only for a KILP.DAT that no program has open: the change
     * is not sent to the network.
     *
     * @return how many start times were moved
     */
    public static int shiftStartTimes(Path kilpDat, int firstStart, int compress) throws IOException {
        List<Runner> runners = readRunners(kilpDat);
        int earliest = runners.stream().mapToInt(Runner::start).min().orElse(0);
        int pvSize = KilpReader.getKilppvtpsize();
        for (Runner r : runners) {
            int moved = firstStart + (r.start() - earliest) / compress;
            byte[] pv = KilpReader.readPvData(kilpDat, r.dk(), 0);
            ByteBuffer b = ByteBuffer.wrap(pv).order(ByteOrder.LITTLE_ENDIAN);
            int old = b.getInt(PV_TLAHTO);
            b.putInt(PV_TLAHTO, moved);
            // HkMaali keeps the start also as va[0] (Hk/HkDat.cpp tallenna).
            if (b.getInt(PV_VA0) == old) {
                b.putInt(PV_VA0, moved);
            }
            KilpReader.writePvData(kilpDat, r.dk(), 0, pv, pvSize);
        }
        return runners.size();
    }

    private static final java.util.regex.Pattern START_TIME =
            java.util.regex.Pattern.compile("<StartTime>(\\d{1,2}):(\\d{2}):(\\d{2})</StartTime>");

    /**
     * Relay: moves the class start times in KilpSrj.xml so that the first class
     * starts at {@code firstStart} and the gaps between class starts are divided
     * by {@code compress}. The file is changed as text, everything else stays.
     *
     * @return how many class start times were moved
     */
    public static int shiftClassStartTimes(Path kilpSrj, int firstStart, int compress) throws IOException {
        String xml = java.nio.file.Files.readString(kilpSrj, java.nio.charset.StandardCharsets.UTF_8);
        java.util.regex.Matcher m = START_TIME.matcher(xml);
        int earliest = Integer.MAX_VALUE;
        while (m.find()) {
            earliest = Math.min(earliest, msFromT0(m));
        }
        if (earliest == Integer.MAX_VALUE) {
            return 0;
        }
        StringBuilder out = new StringBuilder();
        m.reset();
        int count = 0;
        while (m.find()) {
            int moved = firstStart + (msFromT0(m) - earliest) / compress;
            m.appendReplacement(out, "<StartTime>" + java.time.format.DateTimeFormatter.ofPattern("HH:mm:ss").format(toClock(moved)) + "</StartTime>");
            count++;
        }
        m.appendTail(out);
        java.nio.file.Files.writeString(kilpSrj, out, java.nio.charset.StandardCharsets.UTF_8);
        return count;
    }

    private static int msFromT0(java.util.regex.Matcher m) {
        return (Integer.parseInt(m.group(1)) * 3600 + Integer.parseInt(m.group(2)) * 60
                + Integer.parseInt(m.group(3))) * 1000 - T0_MS;
    }

    private static Document parse(Path xml) throws IOException {
        try {
            DocumentBuilderFactory f = DocumentBuilderFactory.newInstance();
            f.setFeature("http://apache.org/xml/features/disallow-doctype-decl", true);
            return f.newDocumentBuilder().parse(xml.toFile());
        } catch (Exception e) {
            throw new IOException("Cannot read " + xml + ": " + e.getMessage(), e);
        }
    }

    private static Element firstRace(Element cls) {
        Element races = child(cls, "Races");
        return races == null ? null : child(races, "Race");
    }

    private static Element child(Element parent, String tag) {
        for (Node n = parent.getFirstChild(); n != null; n = n.getNextSibling()) {
            if (n instanceof Element e && e.getTagName().equals(tag)) {
                return e;
            }
        }
        return null;
    }

    private static String text(Element parent, String tag) {
        Element e = child(parent, tag);
        return e == null ? null : e.getTextContent();
    }

    private static double number(String s) {
        if (s == null || s.isBlank()) {
            return 0;
        }
        return Double.parseDouble(s.trim().replace(',', '.'));
    }
}
