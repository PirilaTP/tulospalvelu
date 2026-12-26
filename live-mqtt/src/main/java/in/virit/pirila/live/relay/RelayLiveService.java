package in.virit.pirila.live.relay;

import fi.pirila.tulospalvelu.relay.RelayClass;
import fi.pirila.tulospalvelu.relay.RelayLeg;
import fi.pirila.tulospalvelu.relay.RelayTeam;
import in.virit.pirila.live.LiveSummary;
import in.virit.pirila.live.LiveTime;
import in.virit.pirila.live.Topics;
import in.virit.pirila.service.RelayService;
import in.virit.pirila.service.TulospalveluService;
import jakarta.annotation.PostConstruct;
import org.slf4j.Logger;
import org.slf4j.LoggerFactory;
import org.springframework.beans.factory.annotation.Value;
import org.springframework.stereotype.Service;

import java.time.LocalDate;
import java.time.LocalTime;
import java.time.ZoneId;
import java.util.ArrayList;
import java.util.Comparator;
import java.util.HashMap;
import java.util.List;
import java.util.Map;
import java.util.Objects;
import java.util.concurrent.CopyOnWriteArrayList;
import java.util.concurrent.atomic.AtomicLong;

/**
 * The live state of a relay competition, from the relay workstation's records
 * (RelayService): for every team and leg the times at the intermediate points
 * and the changeover, the leg time and the team's time, and the positions at
 * each point (team position by team time, leg position by leg time). Passings
 * are the points a team reaches that it had not reached before.
 *
 * <p>Times in the relay record are clock times from t0 (12:00). A leg starts at
 * the previous leg's changeover, the first leg at the class start, unless the
 * leg has a start time of its own (ylahto, e.g. a mass start).
 */
@Service
public class RelayLiveService {

    private static final Logger log = LoggerFactory.getLogger(RelayLiveService.class);
    private static final int T0_MS = 12 * 3_600_000;
    public static final String FINISH = "finish";

    private final TulospalveluService tulospalvelu;
    private final ZoneId zone;
    private final LocalDate configuredDate;
    private final List<RelayLiveListener> listeners = new CopyOnWriteArrayList<>();
    private final AtomicLong seq = new AtomicLong();
    private final Map<Integer, RelayLiveModel.Team> teams = new HashMap<>();   // by record index
    private RelayService relay;
    private LiveTime time;
    private String eventId;

    public RelayLiveService(TulospalveluService tulospalvelu,
                            @Value("${tulospalvelu.live.event-date:}") String eventDate,
                            @Value("${tulospalvelu.live.timezone:}") String timezone) {
        this.tulospalvelu = tulospalvelu;
        this.zone = timezone == null || timezone.isBlank() ? ZoneId.systemDefault() : ZoneId.of(timezone);
        this.configuredDate = eventDate == null || eventDate.isBlank() ? null : LocalDate.parse(eventDate);
    }

    @PostConstruct
    void init() {
        tulospalvelu.addStartedListener(this::build);
    }

    /** A listener added after the model is built hears of it at once. */
    public void addListener(RelayLiveListener l) {
        listeners.add(l);
        if (relay != null) {
            l.onRelayReset();
        }
    }

    public boolean isActive() {
        return relay != null;
    }

    public String getEventId() {
        return eventId;
    }

    private synchronized void build() {
        if (!tulospalvelu.isRelay()) {
            return;
        }
        relay = tulospalvelu.getRelayService();
        eventId = Topics.sanitize(relay.getEvent().code(), "viesti");
        time = new LiveTime(configuredDate != null ? configuredDate : LocalDate.now(zone), zone);
        teams.clear();
        for (RelayClass c : relay.getClasses()) {
            teams.putAll(computeClass(c));
        }
        relay.addListener(this::teamChanged);
        log.info("Relay live results built: event '{}', {} classes, {} teams", eventId,
                relay.getClasses().size(), teams.size());
        listeners.forEach(RelayLiveListener::onRelayReset);
    }

    // --- Read API ------------------------------------------------------------

    public synchronized RelayLiveModel.Event getEvent() {
        var e = relay.getEvent();
        return new RelayLiveModel.Event(eventId, e.name(), "relay", 1,
                time.eventDate().toString(), zone.getId(), "1.0", System.currentTimeMillis());
    }

    public synchronized List<RelayLiveModel.ClassInfo> getClasses() {
        List<RelayLiveModel.ClassInfo> out = new ArrayList<>();
        for (RelayClass c : relay.getClasses()) {
            long count = relay.getTeams().stream().filter(t -> t.classIndex() == c.index()).count();
            List<RelayLiveModel.ClassInfo.Leg> legs = new ArrayList<>();
            for (int leg = 1; leg <= c.legs(); leg++) {
                List<RelayLiveModel.ClassInfo.Control> controls = new ArrayList<>();
                if (leg <= c.intermediaries().size()) {
                    for (RelayClass.Intermediary p : c.intermediaries().get(leg - 1)) {
                        controls.add(new RelayLiveModel.ClassInfo.Control(p.order(),
                                p.code() > 0 ? p.code() : null, km(p.distance()), p.isPublic()));
                    }
                }
                legs.add(new RelayLiveModel.ClassInfo.Leg(leg,
                        leg <= c.distances().size() ? km(c.distances().get(leg - 1)) : null, controls));
            }
            out.add(new RelayLiveModel.ClassInfo(c.id(), (int) count, c.startTime(), legs));
        }
        return out;
    }

    /** Where the relay is, by class, counting teams. */
    public synchronized LiveSummary summary(long now) {
        var b = new LiveSummary.Builder();
        for (RelayLiveModel.Team t : teams.values()) {
            Long start = t.legs().isEmpty() ? null : t.legs().get(0).startTimeOfDay();
            b.add(t.classId(), switch (t.status()) {
                case "FINISHED" -> LiveSummary.State.FINISHED;
                case "DNS" -> LiveSummary.State.DNS;
                case "DNF" -> LiveSummary.State.DNF;
                case "DSQ" -> LiveSummary.State.DSQ;
                case "RUNNING" -> LiveSummary.State.ON_COURSE;
                default -> start != null && start <= now
                        ? LiveSummary.State.ON_COURSE
                        : LiveSummary.State.NOT_STARTED;
            });
        }
        return b.build(eventId, "relay");
    }

    public synchronized List<RelayLiveModel.Team> snapshot() {
        return teams.values().stream().sorted(Comparator.comparingInt(RelayLiveModel.Team::bib)).toList();
    }

    // --- Updates ---------------------------------------------------------------

    private synchronized void teamChanged(RelayTeam changed) {
        RelayClass c = relay.getClass(changed.classIndex()).orElse(null);
        if (c == null) {
            return;
        }
        RelayLiveModel.Team before = teams.get(changed.recordIndex());
        List<RelayLiveModel.Team> updated = new ArrayList<>();
        for (var e : computeClass(c).entrySet()) {
            int dk = e.getKey();
            RelayLiveModel.Team t = e.getValue();
            RelayLiveModel.Team old = teams.get(dk);
            if (old == null || !sameState(old, t)) {
                RelayLiveModel.Team stamped = withSeq(t, seq.incrementAndGet());
                teams.put(dk, stamped);
                updated.add(stamped);
            }
        }
        RelayLiveModel.Team now = teams.get(changed.recordIndex());
        if (now != null) {
            for (RelayLiveModel.Passing p : newPassings(before, now)) {
                listeners.forEach(l -> l.onRelayPassing(p));
            }
        }
        if (!updated.isEmpty()) {
            listeners.forEach(l -> l.onTeamsChanged(updated));
        }
    }

    private static boolean sameState(RelayLiveModel.Team a, RelayLiveModel.Team b) {
        return Objects.equals(withSeq(a, 0), withSeq(b, 0));
    }

    private static RelayLiveModel.Team withSeq(RelayLiveModel.Team t, long s) {
        return new RelayLiveModel.Team(t.eventId(), t.bib(), t.classId(), t.name(), t.club(), t.status(), t.leg(),
                t.control(), t.teamTimeMs(), t.position(), t.behindMs(), t.legs(), s);
    }

    private List<RelayLiveModel.Passing> newPassings(RelayLiveModel.Team before, RelayLiveModel.Team now) {
        List<RelayLiveModel.Passing> out = new ArrayList<>();
        long received = System.currentTimeMillis();
        for (RelayLiveModel.TeamLeg leg : now.legs()) {
            for (RelayLiveModel.Split s : leg.splits()) {
                if (s.teamTimeMs() == null || reached(before, leg.leg(), s.control())) {
                    continue;
                }
                out.add(new RelayLiveModel.Passing(eventId, now.classId(), now.bib(), now.name(), leg.leg(),
                        s.control(), s.order(), leg.firstName(), leg.lastName(), s.legTimeMs(), s.legPosition(),
                        s.teamTimeMs(), s.teamPosition(), s.behindMs(), s.timeOfDay(), received,
                        seq.incrementAndGet()));
            }
        }
        out.sort(Comparator.comparing(p -> p.teamTimeMs()));
        return out;
    }

    private static boolean reached(RelayLiveModel.Team team, int leg, String control) {
        if (team == null) {
            return false;
        }
        return team.legs().stream().filter(l -> l.leg() == leg).flatMap(l -> l.splits().stream())
                .anyMatch(s -> s.control().equals(control) && s.teamTimeMs() != null);
    }

    // --- Computation -----------------------------------------------------------

    /** One point of one team: times, for ranking. */
    private record Point(RelayTeam team, int leg, String control, int clock, int legTime, int teamTime) {
    }

    /** The teams of a class, by record index. */
    private Map<Integer, RelayLiveModel.Team> computeClass(RelayClass c) {
        int classStart = classStart(c);
        List<RelayTeam> classTeams = relay.getTeams().stream().filter(t -> t.classIndex() == c.index()).toList();
        // Every point every team has reached, with its times; a team out of the race
        // (DNS, DNF, DSQ on a leg) is not ranked from that leg on.
        Map<String, List<Point>> byPoint = new HashMap<>();
        Map<RelayTeam, Map<String, Point>> perTeam = new HashMap<>();
        for (RelayTeam t : classTeams) {
            Map<String, Point> points = new HashMap<>();
            int legStart = classStart;
            boolean out = false;
            for (int leg = 1; leg <= c.legs() && leg <= t.legs().size(); leg++) {
                RelayLeg l = t.leg(leg);
                if (l.startTime() != RelayLeg.NO_TIME) {
                    legStart = l.startTime();
                }
                out = out || "KHE".indexOf(l.status()) >= 0;
                int[] times = l.times();
                for (int p = 1; p < times.length; p++) {
                    if (times[p] != RelayLeg.NO_TIME && !out) {
                        add(points, byPoint, new Point(t, leg, String.valueOf(p), times[p],
                                times[p] - legStart, times[p] - classStart));
                    }
                }
                if (times[0] != RelayLeg.NO_TIME && !out) {
                    add(points, byPoint, new Point(t, leg, FINISH, times[0], times[0] - legStart, times[0] - classStart));
                }
                if (times[0] == RelayLeg.NO_TIME) {
                    break;      // the next leg has not started
                }
                legStart = times[0];
            }
            perTeam.put(t, points);
        }
        Map<Point, int[]> ranks = new HashMap<>();
        for (List<Point> pts : byPoint.values()) {
            List<Point> byTeam = new ArrayList<>(pts);
            byTeam.sort(Comparator.comparingInt(Point::teamTime));
            List<Point> byLeg = new ArrayList<>(pts);
            byLeg.sort(Comparator.comparingInt(Point::legTime));
            int leader = byTeam.get(0).teamTime();
            for (Point p : pts) {
                ranks.put(p, new int[]{rank(byTeam, p, Point::teamTime), rank(byLeg, p, Point::legTime),
                        p.teamTime() - leader});
            }
        }
        Map<Integer, RelayLiveModel.Team> out = new HashMap<>();
        for (RelayTeam t : classTeams) {
            out.put(t.recordIndex(), toModel(c, t, perTeam.get(t), ranks, classStart));
        }
        return out;
    }

    private static void add(Map<String, Point> points, Map<String, List<Point>> byPoint, Point p) {
        points.put(p.leg() + "/" + p.control(), p);
        byPoint.computeIfAbsent(p.leg() + "/" + p.control(), k -> new ArrayList<>()).add(p);
    }

    private static int rank(List<Point> sorted, Point p, java.util.function.ToIntFunction<Point> key) {
        int v = key.applyAsInt(p);
        for (int i = 0; i < sorted.size(); i++) {
            if (key.applyAsInt(sorted.get(i)) == v) {
                return i + 1;   // ties share the position
            }
        }
        return sorted.size();
    }

    private RelayLiveModel.Team toModel(RelayClass c, RelayTeam t, Map<String, Point> points,
                                        Map<Point, int[]> ranks, int classStart) {
        List<RelayLiveModel.TeamLeg> legs = new ArrayList<>();
        String teamStatus = "REGISTERED";
        Point latest = null;
        int legStart = classStart;
        for (int leg = 1; leg <= c.legs() && leg <= t.legs().size(); leg++) {
            RelayLeg l = t.leg(leg);
            if (l.startTime() != RelayLeg.NO_TIME) {
                legStart = l.startTime();
            }
            List<RelayLiveModel.Split> splits = new ArrayList<>();
            int count = l.times().length - 1;
            for (int p = 1; p <= count; p++) {
                splits.add(split(points.get(leg + "/" + p), String.valueOf(p), p, ranks));
            }
            Point fin = points.get(leg + "/" + FINISH);
            splits.add(split(fin, FINISH, 0, ranks));
            for (int p = 1; p <= count; p++) {
                Point pt = points.get(leg + "/" + p);
                if (pt != null && (latest == null || pt.teamTime() > latest.teamTime())) latest = pt;
            }
            if (fin != null && (latest == null || fin.teamTime() >= latest.teamTime())) latest = fin;
            String legStatus = legStatus(l, fin != null);
            boolean out = teamStatus.equals("DNF") || teamStatus.equals("DSQ") || teamStatus.equals("DNS");
            if (!out && (legStatus.equals("DNF") || legStatus.equals("DSQ") || legStatus.equals("DNS"))) {
                teamStatus = legStatus;
            }
            legs.add(new RelayLiveModel.TeamLeg(leg, l.firstName(), l.surname(), legStatus,
                    time.toEpochMs(legStart), fin == null ? null : fin.legTime(),
                    fin == null ? null : ranks.get(fin)[1], splits));
            // The next leg starts at this changeover, or at a start time of its own.
            legStart = fin != null ? fin.clock() : RelayLeg.NO_TIME;
        }
        if (teamStatus.equals("REGISTERED") && latest != null) {
            Point last = points.get(c.legs() + "/" + FINISH);
            teamStatus = last != null ? "FINISHED" : "RUNNING";
        }
        int[] r = latest == null ? null : ranks.get(latest);
        String name = t.displayName();
        return new RelayLiveModel.Team(eventId, t.bib(), c.id(), name, t.club(), teamStatus,
                latest == null ? null : latest.leg(), latest == null ? null : latest.control(),
                latest == null ? null : latest.teamTime(), r == null ? null : r[0], r == null ? null : r[2],
                List.copyOf(legs), seq.get());
    }

    private RelayLiveModel.Split split(Point p, String control, int order, Map<Point, int[]> ranks) {
        if (p == null) {
            return new RelayLiveModel.Split(control, order, null, null, null, null, null, null);
        }
        int[] r = ranks.get(p);
        return new RelayLiveModel.Split(control, order, p.legTime(), p.teamTime(), time.toEpochMs(p.clock()),
                r[1], r[0], r[2]);
    }

    private static String legStatus(RelayLeg l, boolean finished) {
        return switch (l.status()) {
            case 'K' -> "DNF";
            case 'H' -> "DSQ";
            case 'E' -> "DNS";
            default -> finished ? "FINISHED" : (l.hasRunner() ? "REGISTERED" : "OPEN");
        };
    }

    private static int classStart(RelayClass c) {
        try {
            return LocalTime.parse(c.startTime()).toSecondOfDay() * 1000 - T0_MS;
        } catch (Exception e) {
            return 0;
        }
    }

    private static Double km(String s) {
        if (s == null || s.isBlank()) {
            return null;
        }
        try {
            return Double.parseDouble(s.trim().replace(',', '.'));
        } catch (NumberFormatException e) {
            return null;
        }
    }
}
