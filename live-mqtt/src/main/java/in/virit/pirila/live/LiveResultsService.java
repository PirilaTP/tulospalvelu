package in.virit.pirila.live;

import fi.pirila.tulospalvelu.Competitor;
import fi.pirila.tulospalvelu.KilpReader;
import fi.pirila.tulospalvelu.KilpSrjReader;
import in.virit.pirila.service.CompetitionEventListener;
import in.virit.pirila.service.TulospalveluService;
import org.slf4j.Logger;
import org.slf4j.LoggerFactory;
import org.springframework.beans.factory.annotation.Value;
import org.springframework.stereotype.Service;

import java.nio.file.Path;
import java.time.LocalDate;
import java.time.ZoneId;
import java.util.ArrayList;
import java.util.Comparator;
import java.util.LinkedHashMap;
import java.util.List;
import java.util.Map;
import java.util.concurrent.ConcurrentHashMap;
import java.util.concurrent.CopyOnWriteArrayList;
import java.util.concurrent.atomic.AtomicLong;

/**
 * The read-only live view of the competition, in a model of our own rather than
 * Pirilä's: epoch timestamps, string class ids, splits as a list.
 *
 * <p>Seeded from the local KILP.DAT mirror when {@link TulospalveluService}
 * starts, then kept current from {@link CompetitionEventListener} callbacks.
 * Placements are computed here rather than taken from the C++ side's vasija
 * field, because that field is only as fresh as the last full record the
 * sending machine chose to push.
 *
 * <p>Thread confinement: all mutation happens under {@code this}, since timing
 * messages arrive on Netty threads while snapshots are read by publishers and
 * HTTP threads.
 */
@Service
public class LiveResultsService implements CompetitionEventListener {

    private static final Logger log = LoggerFactory.getLogger(LiveResultsService.class);

    /** Payload contract version, published in meta/event. */
    public static final String API_VERSION = "1.0";

    private final TulospalveluService tulospalvelu;
    private final List<LiveUpdateListener> listeners = new CopyOnWriteArrayList<>();
    private final AtomicLong seq = new AtomicLong();

    private final LocalDate configuredEventDate;
    private final ZoneId zone;

    /** recordIndex -> mutable state. */
    private final Map<Integer, State> states = new ConcurrentHashMap<>();
    private volatile LiveTime time;
    private volatile String eventId = "";
    private volatile int valuku;
    private volatile int stage;
    private volatile boolean ready;

    public LiveResultsService(
            TulospalveluService tulospalvelu,
            @Value("${tulospalvelu.live.event-date:}") String eventDate,
            @Value("${tulospalvelu.live.timezone:}") String timezone) {
        this.tulospalvelu = tulospalvelu;
        this.configuredEventDate = (eventDate == null || eventDate.isBlank())
                ? null : LocalDate.parse(eventDate.trim());
        this.zone = (timezone == null || timezone.isBlank())
                ? ZoneId.systemDefault() : ZoneId.of(timezone.trim());
        tulospalvelu.addStartedListener(this::rebuild);
        tulospalvelu.addEventListener(this);
    }

    // --- Model state -------------------------------------------------------

    /** Mutable per-competitor state. Guarded by the service monitor. */
    private static final class State {
        final int recordIndex;
        int kilpno;
        int sarja;
        String classId = "";
        String firstName = "";
        String lastName = "";
        String club = "";
        String clubShort = "";
        char keskhyl;
        int startTimeRaw = Competitor.TLAHTO_NOT_SET;
        /** Elapsed ms by point order; index 0 = finish, 1..valuku = intermediates. 0 = none. */
        final int[] times;
        /** Computed placement by point order; 0 = unranked. */
        final int[] positions;
        /** Gap to the leader by point order, in ms; -1 = unknown. */
        final int[] behind;

        State(int recordIndex, int valuku) {
            this.recordIndex = recordIndex;
            this.times = new int[valuku + 1];
            this.positions = new int[valuku + 1];
            this.behind = new int[valuku + 1];
            java.util.Arrays.fill(behind, -1);
        }

        boolean hasFinish() {
            return times[0] > 0;
        }

        CompetitorStatus status() {
            return CompetitorStatus.of(keskhyl, hasFinish());
        }
    }

    // --- Lifecycle ---------------------------------------------------------

    /** Rebuild the whole model from the local KILP.DAT mirror. */
    public synchronized void rebuild() {
        if (tulospalvelu.isRelay()) {
            return;     // a relay competition: RelayLiveService
        }
        Path kilpFile = tulospalvelu.getKilpFile();
        if (kilpFile == null) {
            log.warn("Live results not built: no KILP.DAT");
            return;
        }
        this.valuku = Math.max(0, tulospalvelu.getValuku());
        this.stage = tulospalvelu.getStage();
        this.eventId = Topics.sanitize(tulospalvelu.getEventCode(), "kisa");
        this.time = new LiveTime(
                configuredEventDate != null ? configuredEventDate : LocalDate.now(zone), zone);

        states.clear();
        for (Competitor c : tulospalvelu.getCompetitors()) {
            if (tulospalvelu.isVacantClass(c.sarja)) continue;
            State s = new State(c.recordIndex, valuku);
            applyRecordFields(s, c);
            s.keskhyl = c.keskhyl;
            s.startTimeRaw = c.startTime;
            try {
                for (KilpReader.SplitTime split : KilpReader.readSplits(
                        kilpFile, c.recordIndex, stage, valuku)) {
                    if (split.order() <= valuku) {
                        s.times[split.order()] = split.timeMs();
                    }
                }
            } catch (Exception e) {
                log.warn("Failed to read splits for record {}: {}", c.recordIndex, e.getMessage());
            }
            states.put(c.recordIndex, s);
        }
        for (int order = 0; order <= valuku; order++) {
            rankAll(order, null);
        }
        ready = true;
        log.info("Live results built: event='{}', {} competitors, {} intermediate points, stage {}",
                eventId, states.size(), valuku, stage + 1);
        listeners.forEach(l -> {
            try { l.onReset(); } catch (Exception e) { log.warn("Live listener failed", e); }
        });
    }

    private void applyRecordFields(State s, Competitor c) {
        s.kilpno = c.kilpno;
        s.sarja = c.sarja;
        s.classId = Topics.sanitize(tulospalvelu.getClassName(c.sarja), "sarja" + c.sarja);
        s.firstName = c.etunimi;
        s.lastName = c.sukunimi;
        s.club = c.seura;
        s.clubShort = c.seuralyh;
    }

    public boolean isReady() {
        return ready;
    }

    /**
     * Register a sink. Fires {@link LiveUpdateListener#onReset()} straight away
     * when the model is already built, so a publisher created after startup
     * still gets told to publish the full state rather than waiting for the
     * next timing message.
     */
    public void addListener(LiveUpdateListener listener) {
        listeners.add(listener);
        if (ready) {
            try { listener.onReset(); } catch (Exception e) { log.warn("Live listener failed", e); }
        }
    }

    public void removeListener(LiveUpdateListener listener) {
        listeners.remove(listener);
    }

    // --- Public read API ---------------------------------------------------

    public String getEventId() {
        return eventId;
    }

    public LiveTime getTime() {
        return time;
    }

    public synchronized LiveEventInfo getEventInfo() {
        String name = tulospalvelu.getEventTitle();
        return new LiveEventInfo(
                eventId,
                name == null || name.isBlank() ? eventId : name,
                tulospalvelu.getDiscipline(),
                stage + 1,
                time.eventDate().toString(),
                time.zone().getId(),
                API_VERSION,
                System.currentTimeMillis());
    }

    /** Class metadata in class order, vacant classes excluded. */
    public synchronized List<LiveClass> getClasses() {
        Map<String, Integer> counts = new LinkedHashMap<>();
        Map<String, Integer> sarjaOf = new LinkedHashMap<>();
        for (State s : states.values()) {
            counts.merge(s.classId, 1, Integer::sum);
            sarjaOf.putIfAbsent(s.classId, s.sarja);
        }
        List<LiveClass> out = new ArrayList<>();
        for (var e : counts.entrySet()) {
            List<LiveClass.LiveControl> controls = new ArrayList<>();
            for (KilpSrjReader.Intermediary im :
                    tulospalvelu.getIntermediaries(sarjaOf.get(e.getKey()), stage)) {
                controls.add(new LiveClass.LiveControl(
                        im.order(),
                        im.code() == 0 ? null : im.code(),
                        im.distanceKm(),
                        im.isPublic()));
            }
            out.add(new LiveClass(e.getKey(), e.getValue(), controls));
        }
        return out;
    }

    /** Where the competition is, by class; not-competing entries are left out. */
    public LiveSummary summary(long now) {
        LiveSummary.Builder b = new LiveSummary.Builder();
        for (LiveCompetitor c : snapshot()) {
            LiveSummary.State state = switch (c.status()) {
                case FINISHED -> LiveSummary.State.FINISHED;
                case DNS -> LiveSummary.State.DNS;
                case DNF -> LiveSummary.State.DNF;
                case DSQ -> LiveSummary.State.DSQ;
                case NOT_COMPETING -> null;
                case REGISTERED -> c.startTime() != null && c.startTime() <= now
                        ? LiveSummary.State.ON_COURSE : LiveSummary.State.NOT_STARTED;
            };
            if (state != null) {
                b.add(c.classId(), state);
            }
        }
        return b.build(getEventId(), "individual");
    }

    /** Every competitor's current state. */
    public synchronized List<LiveCompetitor> snapshot() {
        List<LiveCompetitor> out = new ArrayList<>(states.size());
        for (State s : states.values()) {
            out.add(toDto(s, seq.get()));
        }
        return out;
    }

    // --- Incoming changes --------------------------------------------------

    @Override
    public void onFinish(int recordIndex, int stage, int timeMs) {
        onTime(recordIndex, stage, 0, timeMs);
    }

    @Override
    public void onSplit(int recordIndex, int stage, int order, int timeMs) {
        onTime(recordIndex, stage, order, timeMs);
    }

    private void onTime(int recordIndex, int msgStage, int order, int timeMs) {
        if (!ready || msgStage != stage) return;
        LivePassing passing;
        List<LiveCompetitor> changed;
        synchronized (this) {
            State s = states.get(recordIndex);
            if (s == null || order < 0 || order >= s.times.length) return;
            if (s.times[order] == timeMs) return;
            s.times[order] = timeMs;
            changed = rankAll(order, s);
            // A finish also decides the status (REGISTERED -> FINISHED), which is
            // part of the competitor payload but not of any ranking.
            passing = timeMs > 0 ? toPassing(s, order) : null;
        }
        if (passing != null) emitPassing(passing);
        emitChanged(changed);
    }

    @Override
    public void onStartTime(int recordIndex, int msgStage, int timeMs) {
        if (!ready || msgStage != stage) return;
        List<LiveCompetitor> changed;
        synchronized (this) {
            State s = states.get(recordIndex);
            if (s == null || s.startTimeRaw == timeMs) return;
            s.startTimeRaw = timeMs;
            // Start time only shifts wall-clock stamps, never elapsed times or
            // rankings, so just this competitor needs republishing.
            changed = List.of(toDto(s, seq.incrementAndGet()));
        }
        emitChanged(changed);
    }

    @Override
    public void onStatus(int recordIndex, char keskhyl) {
        if (!ready) return;
        List<LiveCompetitor> changed;
        synchronized (this) {
            State s = states.get(recordIndex);
            if (s == null || s.keskhyl == keskhyl) return;
            s.keskhyl = keskhyl;
            // A retirement removes the competitor from every ranking they were in.
            changed = rankAll(-1, s);
        }
        emitChanged(changed);
    }

    @Override
    public void onCompetitorData(int recordIndex) {
        if (!ready) return;
        List<LiveCompetitor> changed;
        synchronized (this) {
            State s = states.get(recordIndex);
            Competitor c = tulospalvelu.getCompetitorByRecordIndex(recordIndex);
            if (c == null) return;
            if (s == null) {
                // A competitor added or moved out of a vacant class mid-race.
                if (tulospalvelu.isVacantClass(c.sarja)) return;
                s = new State(recordIndex, valuku);
                states.put(recordIndex, s);
            }
            String previousClass = s.classId;
            applyRecordFields(s, c);
            s.keskhyl = c.keskhyl;
            s.startTimeRaw = c.startTime;
            changed = previousClass.equals(s.classId)
                    ? List.of(toDto(s, seq.incrementAndGet()))
                    : rankAll(-1, s);   // class change re-ranks both classes
        }
        emitChanged(changed);
    }

    // --- Ranking -----------------------------------------------------------

    /**
     * Recompute placements. {@code order >= 0} limits the work to one timing
     * point; {@code -1} redoes all of them (needed when a status or class change
     * alters who is eligible everywhere).
     *
     * @param alwaysInclude the competitor whose own data triggered this, always
     *                      republished even when no placement moved. Without it,
     *                      a competitor who holds no placement to begin with —
     *                      anyone retired or disqualified — would silently never
     *                      be republished again.
     * @return states whose published payload may have changed
     */
    private List<LiveCompetitor> rankAll(int order, State alwaysInclude) {
        long s = seq.incrementAndGet();
        Map<Integer, State> dirty = new LinkedHashMap<>();
        int from = order < 0 ? 0 : order;
        int to = order < 0 ? valuku : order;
        for (int o = from; o <= to; o++) {
            rankPoint(o, dirty);
        }
        if (alwaysInclude != null) {
            dirty.put(alwaysInclude.recordIndex, alwaysInclude);
        }
        List<LiveCompetitor> out = new ArrayList<>(dirty.size());
        for (State st : dirty.values()) {
            out.add(toDto(st, s));
        }
        return out;
    }

    private void rankPoint(int order, Map<Integer, State> dirty) {
        Map<String, List<State>> byClass = new LinkedHashMap<>();
        for (State s : states.values()) {
            if (s.times[order] > 0 && s.status().isRanked()) {
                byClass.computeIfAbsent(s.classId, k -> new ArrayList<>()).add(s);
            } else if (s.positions[order] != 0 || s.behind[order] != -1) {
                // Was ranked before (time cleared, or just retired) — reset and republish.
                s.positions[order] = 0;
                s.behind[order] = -1;
                dirty.put(s.recordIndex, s);
            }
        }
        for (List<State> group : byClass.values()) {
            group.sort(Comparator.comparingInt(a -> a.times[order]));
            int leader = group.get(0).times[order];
            int position = 0;
            int previousTime = -1;
            for (int i = 0; i < group.size(); i++) {
                State s = group.get(i);
                // Equal times share a placement; the next distinct time skips ahead.
                if (s.times[order] != previousTime) {
                    position = i + 1;
                    previousTime = s.times[order];
                }
                int gap = s.times[order] - leader;
                if (s.positions[order] != position || s.behind[order] != gap) {
                    s.positions[order] = position;
                    s.behind[order] = gap;
                    dirty.put(s.recordIndex, s);
                }
            }
        }
    }

    // --- Mapping -----------------------------------------------------------

    private LiveCompetitor toDto(State s, long sequence) {
        Long startEpoch = time.toEpochMs(s.startTimeRaw);
        List<LiveSplit> splits = new ArrayList<>();
        for (int order = 0; order <= valuku; order++) {
            if (s.times[order] <= 0) continue;
            splits.add(new LiveSplit(
                    order,
                    controlCode(s, order),
                    s.times[order],
                    s.positions[order] == 0 ? null : s.positions[order],
                    time.atElapsed(startEpoch, s.times[order]),
                    s.behind[order] < 0 ? null : s.behind[order]));
        }
        splits.sort(Comparator.comparingInt(LiveSplit::order));
        boolean finished = s.hasFinish();
        return new LiveCompetitor(
                s.kilpno,
                s.classId,
                s.firstName,
                s.lastName,
                s.club,
                s.clubShort,
                s.status(),
                startEpoch,
                finished ? time.atElapsed(startEpoch, s.times[0]) : null,
                finished ? s.times[0] : null,
                finished && s.positions[0] != 0 ? s.positions[0] : null,
                finished && s.behind[0] >= 0 ? s.behind[0] : null,
                List.copyOf(splits),
                System.currentTimeMillis(),
                sequence);
    }

    private LivePassing toPassing(State s, int order) {
        Long startEpoch = time.toEpochMs(s.startTimeRaw);
        Integer leaderKilpno = null;
        for (State other : states.values()) {
            if (other.classId.equals(s.classId) && other.positions[order] == 1) {
                leaderKilpno = other.kilpno;
                break;
            }
        }
        return new LivePassing(
                eventId,
                LiveSplit.controlName(order),
                order,
                controlCode(s, order),
                s.kilpno,
                s.classId,
                s.firstName,
                s.lastName,
                s.club,
                s.times[order],
                time.atElapsed(startEpoch, s.times[order]),
                s.positions[order] == 0 ? null : s.positions[order],
                s.behind[order] < 0 ? null : s.behind[order],
                leaderKilpno,
                System.currentTimeMillis(),
                seq.get());
    }

    private Integer controlCode(State s, int order) {
        if (order <= 0) return null;
        for (KilpSrjReader.Intermediary im : tulospalvelu.getIntermediaries(s.sarja, stage)) {
            if (im.order() == order) {
                return im.code() == 0 ? null : im.code();
            }
        }
        return null;
    }

    // --- Emitting ----------------------------------------------------------

    private void emitChanged(List<LiveCompetitor> changed) {
        if (changed.isEmpty()) return;
        for (LiveUpdateListener l : listeners) {
            try {
                l.onStateChanged(changed);
            } catch (Exception e) {
                log.warn("Live listener failed on state change", e);
            }
        }
    }

    private void emitPassing(LivePassing passing) {
        for (LiveUpdateListener l : listeners) {
            try {
                l.onPassing(passing);
            } catch (Exception e) {
                log.warn("Live listener failed on passing", e);
            }
        }
    }
}
