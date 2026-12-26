package in.virit.pirila.live;

import java.util.ArrayList;
import java.util.List;
import java.util.Map;
import java.util.TreeMap;

/**
 * meta/summary: how far the competition is, for the whole event and by class.
 * Counts competitors in an individual competition and teams in a relay.
 *
 * @param total   the whole event ({@code classId} null)
 * @param classes by class, in class id order
 */
public record LiveSummary(String eventId, String type, Counts total, List<Counts> classes) {

    /**
     * @param notStarted start time in the future (or none)
     * @param onCourse   started, no result yet
     * @param open       notStarted + onCourse: results still to come
     */
    public record Counts(String classId, int entries, int notStarted, int onCourse, int finished,
                         int dns, int dnf, int dsq, int open) {
    }

    /** Where one entry is now. */
    public enum State { NOT_STARTED, ON_COURSE, FINISHED, DNS, DNF, DSQ }

    /** Collects entries into counts. */
    public static final class Builder {
        private final Map<String, int[]> byClass = new TreeMap<>();
        private final int[] total = new int[6];

        public Builder add(String classId, State state) {
            byClass.computeIfAbsent(classId, k -> new int[6])[state.ordinal()]++;
            total[state.ordinal()]++;
            return this;
        }

        public LiveSummary build(String eventId, String type) {
            List<Counts> classes = new ArrayList<>();
            byClass.forEach((id, c) -> classes.add(counts(id, c)));
            return new LiveSummary(eventId, type, counts(null, total), classes);
        }

        private static Counts counts(String classId, int[] c) {
            int entries = 0;
            for (int v : c) entries += v;
            return new Counts(classId, entries, c[0], c[1], c[2], c[3], c[4], c[5], c[0] + c[1]);
        }
    }
}
