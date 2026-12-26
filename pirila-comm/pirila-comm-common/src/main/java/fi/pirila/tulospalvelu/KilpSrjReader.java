package fi.pirila.tulospalvelu;

import java.io.IOException;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.HashMap;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;
import java.util.regex.Matcher;
import java.util.regex.Pattern;

/**
 * Reads class/series info from KilpSrj.xml.
 *
 * Maps ClassNo (1-based) to ClassId (e.g. "H18", "D21A", "VAKANTIT").
 * KILP.DAT sarja field is 0-based, so sarja + 1 = ClassNo.
 *
 * Also tracks the &lt;VacantClass&gt;Yes&lt;/VacantClass&gt; flag so callers
 * can hide placeholder entries from default views, the event-level metadata
 * from &lt;EventData&gt;, and each class's intermediate timing points.
 */
public class KilpSrjReader {

    private static final Pattern CLASS_BLOCK = Pattern.compile(
            "<Class\\s+ClassNo=\"(\\d+)\"[\\s\\S]*?</Class>");
    private static final Pattern CLASS_ID = Pattern.compile(
            "<ClassId>([^<]+)</ClassId>");
    private static final Pattern VACANT_CLASS = Pattern.compile(
            "<VacantClass>\\s*Yes\\s*</VacantClass>");
    private static final Pattern RACE_BLOCK = Pattern.compile(
            "<Race\\s+RaceNo=\"(\\d+)\"[\\s\\S]*?</Race>");
    private static final Pattern INTERMEDIARY_BLOCK = Pattern.compile(
            "<Intermediary\\s+Order=\"(\\d+)\"[\\s\\S]*?</Intermediary>");
    private static final Pattern EVENT_CODE = Pattern.compile("<EventCode>([^<]*)</EventCode>");
    private static final Pattern TITLE = Pattern.compile("<Title>([\\s\\S]*?)</Title>");
    private static final Pattern DISCIPLINE = Pattern.compile("<Discipline>([^<]*)</Discipline>");
    private static final Pattern FILE_FORMAT = Pattern.compile("<FileFormat>[\\s\\S]*?</FileFormat>");
    private static final Pattern INTERMEDIARIES_COUNT = Pattern.compile(
            "<Intermediaries>\\s*(\\d+)\\s*</Intermediaries>");

    /**
     * One intermediate timing point ("väliaikapiste") of a class.
     *
     * @param order      1-based position on the course; matches the va[] slot used
     *                   by the C++ side (see {@link KilpReader.SplitTime})
     * @param code       control code of the timing point, 0 if not configured
     * @param distance   distance from the start as written in the xml (Finnish
     *                   decimal comma, e.g. "2,2" km), empty if not configured
     * @param visibility raw &lt;Public&gt; value: "Yes", "No" or "LevelN"
     */
    public record Intermediary(int order, int code, String distance, String visibility) {
        /** True when the point may be shown publicly (Public=Yes). */
        public boolean isPublic() {
            return "Yes".equalsIgnoreCase(visibility);
        }

        /** Distance in kilometres, or null when the xml carries no value. */
        public Double distanceKm() {
            if (distance == null || distance.isBlank()) return null;
            try {
                return Double.valueOf(distance.trim().replace(',', '.'));
            } catch (NumberFormatException e) {
                return null;
            }
        }
    }

    private final Map<Integer, String> classNames = new LinkedHashMap<>();
    private final Map<Integer, Boolean> vacantFlags = new HashMap<>();
    /** (classNo, raceNo) -> intermediaries, keyed as classNo * 1000 + raceNo. */
    private final Map<Integer, List<Intermediary>> intermediaries = new HashMap<>();

    private String eventCode = "";
    private String eventTitle = "";
    private String discipline = "";
    private int intermediaryCount;

    public void read(Path xmlFile) throws IOException {
        String content = Files.readString(xmlFile);
        readEventData(content);
        Matcher block = CLASS_BLOCK.matcher(content);
        while (block.find()) {
            int classNo = Integer.parseInt(block.group(1));
            String body = block.group();
            Matcher id = CLASS_ID.matcher(body);
            if (id.find()) {
                classNames.put(classNo, id.group(1).trim());
            }
            vacantFlags.put(classNo, VACANT_CLASS.matcher(body).find());
            readRaces(classNo, body);
        }
    }

    private void readEventData(String content) {
        eventCode = firstGroup(EVENT_CODE, content, "");
        eventTitle = firstGroup(TITLE, content, "").trim();
        discipline = firstGroup(DISCIPLINE, content, "");
        // <Intermediaries> appears both as a count in <FileFormat> and as a list
        // inside each class, so scope the count lookup to the FileFormat block.
        Matcher ff = FILE_FORMAT.matcher(content);
        if (ff.find()) {
            String n = firstGroup(INTERMEDIARIES_COUNT, ff.group(), "0");
            intermediaryCount = Integer.parseInt(n);
        }
    }

    private void readRaces(int classNo, String classBody) {
        Matcher race = RACE_BLOCK.matcher(classBody);
        while (race.find()) {
            int raceNo = Integer.parseInt(race.group(1));
            List<Intermediary> points = new java.util.ArrayList<>();
            Matcher im = INTERMEDIARY_BLOCK.matcher(race.group());
            while (im.find()) {
                String body = im.group();
                points.add(new Intermediary(
                        Integer.parseInt(im.group(1)),
                        Integer.parseInt(firstGroup(
                                Pattern.compile("<Id>\\s*(\\d+)\\s*</Id>"), body, "0")),
                        firstGroup(Pattern.compile("<Distance>([^<]*)</Distance>"), body, ""),
                        firstGroup(Pattern.compile("<Public>([^<]*)</Public>"), body, "No").trim()));
            }
            if (!points.isEmpty()) {
                intermediaries.put(key(classNo, raceNo), List.copyOf(points));
            }
        }
    }

    private static String firstGroup(Pattern p, String s, String fallback) {
        Matcher m = p.matcher(s);
        return m.find() ? m.group(1) : fallback;
    }

    private static int key(int classNo, int raceNo) {
        return classNo * 1000 + raceNo;
    }

    /** Class name for a 0-based KILP.DAT sarja index. */
    public String getClassName(int sarja) {
        return classNames.getOrDefault(sarja + 1, String.valueOf(sarja));
    }

    /** True if the class at the given 0-based sarja is marked &lt;VacantClass&gt;Yes&lt;/VacantClass&gt;. */
    public boolean isVacantClass(int sarja) {
        return vacantFlags.getOrDefault(sarja + 1, false);
    }

    public Map<Integer, String> getClassNames() {
        return classNames;
    }

    /** sarja (0-based) → class name, in the order classes appear in the xml. */
    public Map<Integer, String> getAllClasses() {
        Map<Integer, String> r = new LinkedHashMap<>();
        for (var e : classNames.entrySet()) {
            r.put(e.getKey() - 1, e.getValue());
        }
        return r;
    }

    /** Short event identifier from &lt;EventData&gt;&lt;EventCode&gt;, may be empty. */
    public String getEventCode() {
        return eventCode;
    }

    /** Human-readable event name from &lt;EventData&gt;&lt;Title&gt;, may be empty. */
    public String getEventTitle() {
        return eventTitle;
    }

    /** Sport discipline, e.g. "Orienteering". May be empty. */
    public String getDiscipline() {
        return discipline;
    }

    /**
     * Maximum number of intermediate timing points in this competition
     * (C++ kilpparam.valuku, from &lt;FileFormat&gt;&lt;Intermediaries&gt;).
     * Needed to interpret VAIN_TULOST messages: split index valuku+1 carries a
     * status change rather than a time.
     */
    public int getIntermediaryCount() {
        return intermediaryCount;
    }

    /**
     * Intermediate timing points of a class, in course order.
     *
     * @param sarja  0-based KILP.DAT class index
     * @param pvIndex 0-based stage index (RaceNo = pvIndex + 1)
     */
    public List<Intermediary> getIntermediaries(int sarja, int pvIndex) {
        return intermediaries.getOrDefault(key(sarja + 1, pvIndex + 1), List.of());
    }
}
