package in.virit.pirila.service;

import fi.pirila.tulospalvelu.Competitor;
import fi.pirila.tulospalvelu.KilpReader;
import fi.pirila.tulospalvelu.relay.RelayClass;
import fi.pirila.tulospalvelu.relay.RelayLeg;
import fi.pirila.tulospalvelu.relay.RelayTeam;

import java.io.IOException;
import java.nio.file.Path;
import java.time.LocalTime;
import java.util.ArrayList;
import java.util.List;
import java.util.Map;
import java.util.TreeMap;

/**
 * How far the competition is, for the whole event and by class: not started,
 * on the course, finished, did not start / finish, disqualified, and how many
 * results are still open. Competitors in an individual competition, teams in a
 * relay. Read from this workstation's KILP.DAT, which the result service keeps
 * up to date. (live-mqtt publishes the same as meta/summary.)
 */
public final class CompetitionSummary {

    private static final int T0_MS = 12 * 3_600_000;

    /** One row; {@code classId} null for the whole event. */
    public record Counts(String classId, int entries, int notStarted, int onCourse, int finished,
                         int dns, int dnf, int dsq) {
        public int open() {
            return notStarted + onCourse;
        }
    }

    public record Summary(boolean relay, Counts total, List<Counts> classes) {
    }

    private enum State { NOT_STARTED, ON_COURSE, FINISHED, DNS, DNF, DSQ }

    private CompetitionSummary() {
    }

    public static Summary of(TulospalveluService service) throws IOException {
        int now = LocalTime.now().toSecondOfDay() * 1000 - T0_MS;
        Map<String, int[]> byClass = new TreeMap<>();
        if (service.isRelay()) {
            RelayService relay = service.getRelayService();
            for (RelayTeam t : relay.getTeams()) {
                RelayClass c = relay.getClass(t.classIndex()).orElse(null);
                if (c == null || t.bib() <= 0) {
                    continue;
                }
                count(byClass, c.id(), relayState(t, c, now));
            }
        } else {
            Path kilp = service.getKilpFile();
            for (Competitor c : KilpReader.read(kilp)) {
                if (c.kilpno <= 0 || service.isVacantClass(c.sarja)) {
                    continue;
                }
                State s = individualState(c, now);
                if (s != null) {
                    count(byClass, service.getClassName(c.sarja), s);
                }
            }
        }
        int[] total = new int[State.values().length];
        List<Counts> classes = new ArrayList<>();
        byClass.forEach((id, n) -> {
            classes.add(counts(id, n));
            for (int i = 0; i < n.length; i++) total[i] += n[i];
        });
        return new Summary(service.isRelay(), counts(null, total), classes);
    }

    private static void count(Map<String, int[]> byClass, String classId, State s) {
        byClass.computeIfAbsent(classId, k -> new int[State.values().length])[s.ordinal()]++;
    }

    private static Counts counts(String classId, int[] n) {
        int entries = 0;
        for (int v : n) entries += v;
        return new Counts(classId, entries, n[0], n[1], n[2], n[3], n[4], n[5]);
    }

    /** Null for a vacant or withdrawn entry (V, P), which is not counted. */
    private static State individualState(Competitor c, int now) {
        switch (c.keskhyl) {
            case 'E': return State.DNS;
            case 'K': return State.DNF;
            case 'H': return State.DSQ;
            case 'V', 'P': return null;
            default:
        }
        if (c.finishTime != 0 && c.finishTime != Competitor.TLAHTO_NOT_SET) {
            return State.FINISHED;
        }
        return c.startTime != Competitor.TLAHTO_NOT_SET && c.startTime <= now ? State.ON_COURSE : State.NOT_STARTED;
    }

    private static State relayState(RelayTeam t, RelayClass c, int now) {
        for (int leg = 1; leg <= c.legs() && leg <= t.legs().size(); leg++) {
            switch (t.leg(leg).status()) {
                case 'E': return State.DNS;
                case 'K': return State.DNF;
                case 'H': return State.DSQ;
                default:
            }
        }
        if (c.legs() <= t.legs().size() && t.leg(c.legs()).times()[0] != RelayLeg.NO_TIME) {
            return State.FINISHED;
        }
        int start;
        try {
            start = LocalTime.parse(c.startTime()).toSecondOfDay() * 1000 - T0_MS;
        } catch (RuntimeException e) {
            return State.NOT_STARTED;
        }
        return start <= now ? State.ON_COURSE : State.NOT_STARTED;
    }
}
