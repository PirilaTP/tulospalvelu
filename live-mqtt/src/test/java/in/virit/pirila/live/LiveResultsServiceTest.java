package in.virit.pirila.live;

import in.virit.pirila.service.TulospalveluService;
import org.junit.jupiter.api.BeforeEach;
import org.junit.jupiter.api.Test;
import org.junit.jupiter.api.io.TempDir;

import java.io.IOException;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.ArrayList;
import java.util.Collection;
import java.util.Comparator;
import java.util.List;
import java.util.Optional;

import static org.junit.jupiter.api.Assertions.*;

/**
 * Drives {@link LiveResultsService} against a real copy of the demo KILP.DAT,
 * with no network connection, and feeds it the same callbacks the UDP layer
 * would produce.
 */
class LiveResultsServiceTest {

    /** The demo dataset: 20 competitors, 2 stages, valuku=10. */
    private static final Path SOURCE = Path.of("../TPsource/V52/Tests/data/hk/demo");

    private TulospalveluService tulospalvelu;
    private LiveResultsService live;
    private Recorder recorder;

    static final class Recorder implements LiveUpdateListener {
        final List<LiveCompetitor> states = new ArrayList<>();
        final List<LivePassing> passings = new ArrayList<>();
        int resets;

        @Override public void onStateChanged(Collection<LiveCompetitor> changed) { states.addAll(changed); }
        @Override public void onPassing(LivePassing passing) { passings.add(passing); }
        @Override public void onReset() { resets++; }

        void clear() { states.clear(); passings.clear(); }

        Optional<LiveCompetitor> last(int kilpno) {
            return states.stream().filter(c -> c.kilpno() == kilpno)
                    .reduce((a, b) -> b);
        }
    }

    @BeforeEach
    void setUp(@TempDir Path dir) throws IOException {
        Files.copy(SOURCE.resolve("KILP.DAT"), dir.resolve("KILP.DAT"));
        Files.copy(SOURCE.resolve("KilpSrj.xml"), dir.resolve("KilpSrj.xml"));
        tulospalvelu = new TulospalveluService();
        // No laskenta.cfg -> no connection is attempted; the model only needs the files.
        tulospalvelu.start(dir.toString(), null);
        live = new LiveResultsService(tulospalvelu, "2026-08-15", "Europe/Helsinki");
        recorder = new Recorder();
        live.addListener(recorder);
    }

    private int recordIndexOf(int kilpno) {
        return tulospalvelu.getCompetitorByKilpno(kilpno).recordIndex;
    }

    private LiveCompetitor state(int kilpno) {
        return live.snapshot().stream().filter(c -> c.kilpno() == kilpno).findFirst().orElseThrow();
    }

    @Test
    void buildsFromKilpDat() {
        assertTrue(live.isReady());
        assertEquals(1, recorder.resets);

        List<LiveCompetitor> all = live.snapshot();
        assertFalse(all.isEmpty());

        // The demo data has finished competitors with placements in H18.
        List<LiveCompetitor> h18 = all.stream()
                .filter(c -> c.classId().equals("H18") && c.status() == CompetitorStatus.FINISHED)
                .sorted(Comparator.comparingInt(LiveCompetitor::totalTimeMs))
                .toList();
        assertTrue(h18.size() > 3, "expected several finishers in H18");
        assertEquals(1, h18.get(0).position());
        assertEquals(0, h18.get(0).behindLeaderMs());
        assertEquals(2, h18.get(1).position());
        assertEquals(h18.get(1).totalTimeMs() - h18.get(0).totalTimeMs(), h18.get(1).behindLeaderMs());

        // The finish is exposed as split order 0 as well.
        LiveSplit finish = h18.get(0).splits().stream()
                .filter(s -> s.order() == 0).findFirst().orElseThrow();
        assertEquals(h18.get(0).totalTimeMs(), finish.timeMs());
        assertEquals("finish", finish.controlName());
    }

    @Test
    void eventAndClassMetadata() {
        LiveEventInfo info = live.getEventInfo();
        assertEquals("DEMO", info.eventId());
        assertEquals("Orienteering", info.discipline());
        assertEquals("2026-08-15", info.eventDate());
        assertEquals("Europe/Helsinki", info.timezone());
        assertEquals(1, info.stage());

        assertTrue(live.getClasses().stream().anyMatch(c -> c.classId().equals("H18")));
        // Vacant classes are placeholders and must not be published at all.
        assertTrue(live.getClasses().stream().noneMatch(c -> c.classId().equals("VAKANTIT")));
    }

    @Test
    void splitCreatesPassingAndRanks() {
        // Two competitors in the same class reach intermediate point 1.
        List<LiveCompetitor> h18 = live.snapshot().stream()
                .filter(c -> c.classId().equals("H18")).toList();
        int slower = h18.get(0).kilpno();
        int faster = h18.get(1).kilpno();
        recorder.clear();

        live.onSplit(recordIndexOf(slower), 0, 1, 900_000);
        live.onSplit(recordIndexOf(faster), 0, 1, 780_000);

        assertEquals(2, recorder.passings.size());
        LivePassing second = recorder.passings.get(1);
        assertEquals("1", second.control());
        assertEquals(faster, second.kilpno());
        assertEquals(780_000, second.timeMs());
        assertEquals(1, second.position());
        assertEquals(0, second.behindLeaderMs());

        // The slower one gets re-ranked to 2nd and republished.
        LiveSplit slowerSplit = state(slower).splits().stream()
                .filter(s -> s.order() == 1).findFirst().orElseThrow();
        assertEquals(2, slowerSplit.position());
        assertEquals(120_000, slowerSplit.behindLeaderMs());
        assertTrue(recorder.last(slower).isPresent(), "re-ranked competitor must be republished");
    }

    @Test
    void equalTimesShareAPlacement() {
        List<LiveCompetitor> h18 = live.snapshot().stream()
                .filter(c -> c.classId().equals("H18")).toList();
        int a = h18.get(0).kilpno(), b = h18.get(1).kilpno(), c = h18.get(2).kilpno();

        live.onSplit(recordIndexOf(a), 0, 2, 600_000);
        live.onSplit(recordIndexOf(b), 0, 2, 600_000);
        live.onSplit(recordIndexOf(c), 0, 2, 700_000);

        assertEquals(1, splitPosition(a, 2));
        assertEquals(1, splitPosition(b, 2));
        assertEquals(3, splitPosition(c, 2), "a shared 1st must push the next distinct time to 3rd");
    }

    private int splitPosition(int kilpno, int order) {
        return state(kilpno).splits().stream()
                .filter(s -> s.order() == order).findFirst().orElseThrow().position();
    }

    @Test
    void retirementDropsCompetitorFromRankings() {
        List<LiveCompetitor> h18 = live.snapshot().stream()
                .filter(c -> c.classId().equals("H18")).toList();
        int a = h18.get(0).kilpno(), b = h18.get(1).kilpno();
        live.onSplit(recordIndexOf(a), 0, 1, 600_000);
        live.onSplit(recordIndexOf(b), 0, 1, 700_000);
        assertEquals(1, splitPosition(a, 1));
        assertEquals(2, splitPosition(b, 1));

        live.onStatus(recordIndexOf(a), 'K');

        assertEquals(CompetitorStatus.DNF, state(a).status());
        assertNull(state(a).splits().get(0).position(), "a retired competitor holds no placement");
        assertEquals(1, splitPosition(b, 1), "the next competitor moves up");
    }

    @Test
    void clearingATimeRemovesTheSplit() {
        int kilpno = live.snapshot().stream()
                .filter(c -> c.classId().equals("H18")).findFirst().orElseThrow().kilpno();
        live.onSplit(recordIndexOf(kilpno), 0, 1, 600_000);
        assertTrue(state(kilpno).splits().stream().anyMatch(s -> s.order() == 1));

        live.onSplit(recordIndexOf(kilpno), 0, 1, 0);

        assertTrue(state(kilpno).splits().stream().noneMatch(s -> s.order() == 1));
    }

    @Test
    void wallClockStampsUseTheConfiguredEventDate() {
        LiveCompetitor c = live.snapshot().stream()
                .filter(x -> x.startTime() != null && x.finishTime() != null)
                .findFirst().orElseThrow();
        var start = java.time.Instant.ofEpochMilli(c.startTime())
                .atZone(java.time.ZoneId.of("Europe/Helsinki"));
        assertEquals(java.time.LocalDate.of(2026, 8, 15), start.toLocalDate());
        assertEquals(c.startTime() + c.totalTimeMs(), c.finishTime());
    }

    @Test
    void sequenceNumbersIncreaseMonotonically() {
        int kilpno = live.snapshot().stream()
                .filter(c -> c.classId().equals("H18")).findFirst().orElseThrow().kilpno();
        recorder.clear();
        live.onSplit(recordIndexOf(kilpno), 0, 1, 600_000);
        live.onSplit(recordIndexOf(kilpno), 0, 2, 900_000);

        long previous = -1;
        for (LiveCompetitor c : recorder.states) {
            assertTrue(c.seq() > previous, "seq must strictly increase across updates");
            previous = c.seq();
        }
    }
}
