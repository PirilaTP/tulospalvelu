package fi.pirila.tulospalvelu.relay;

import org.junit.jupiter.api.BeforeAll;
import org.junit.jupiter.api.Test;
import org.junit.jupiter.api.io.TempDir;

import java.nio.file.Files;
import java.nio.file.Path;
import java.util.List;

import static org.junit.jupiter.api.Assertions.*;

/** Against the relay test data TPsource/V52/Tests/data/juk/smviesti2026 (README there). */
class RelayKilpReaderTest {

    static final Path DATA = Path.of("../../TPsource/V52/Tests/data/juk/smviesti2026");
    static RelayLayout layout;
    static List<RelayTeam> teams;

    @BeforeAll
    static void read() throws Exception {
        layout = RelayLayout.fromKilpSrj(DATA.resolve("KilpSrj.xml"));
        teams = RelayKilpReader.read(DATA.resolve("KILP.DAT"), layout);
    }

    static RelayTeam team(int bib) {
        return teams.stream().filter(t -> t.bib() == bib).findFirst().orElseThrow();
    }

    @Test
    void layoutComesFromKilpSrj() {
        assertEquals(new RelayLayout(3, 2), layout);
        assertEquals(636, layout.recordSize());
    }

    @Test
    void readsEveryTeam() throws Exception {
        assertEquals(653, teams.size());
        assertEquals(654, RelayKilpReader.readNumrec(DATA.resolve("KILP.DAT")));
        long open = teams.stream().flatMap(t -> t.legs().stream()).filter(l -> !l.hasRunner()).count();
        assertEquals(100, open);
    }

    @Test
    void teamAsViestiMaaliShowsIt() {
        // ViestiMaali's corrections screen for bib 24: H21, Angelniemen Ankkuri, team 1.
        RelayTeam t = team(24);
        assertEquals("Angelniemen Ankkuri", t.club());
        assertEquals(1, t.teamNumber());
        assertEquals(0, t.classIndex());
        assertEquals("FIN", t.country());
        assertEquals("Angelniemen Ankkuri 1", t.displayName());
        assertEquals("Holopainen", t.leg(1).surname());
        assertEquals("Paavo", t.leg(1).firstName());
        assertEquals(2058756, t.leg(1).badge());
        assertEquals("Kivelä", t.leg(2).surname());
        assertEquals(9312021, t.leg(2).badge());
        assertEquals('-', t.leg(3).status());
        assertEquals(RelayLeg.NO_TIME, t.leg(3).startTime());
        assertEquals(RelayLeg.NO_TIME, t.leg(3).finishTime());
    }

    @Test
    void legUpdateCopiesOnlyTheMaskedFields(@TempDir Path tmp) throws Exception {
        Path kilp = Files.copy(DATA.resolve("KILP.DAT"), tmp.resolve("KILP.DAT"));
        RelayTeam t = team(24);
        byte[] leg = RelayKilpReader.readLeg(kilp, layout, t.recordIndex(), 3);
        RelayLeg.putName(leg, 0, "Uusi", "Juoksija");
        java.nio.ByteBuffer.wrap(leg).order(java.nio.ByteOrder.LITTLE_ENDIAN)
                .putInt(RelayLeg.OFF_BADGE, 1234567).putInt(RelayLeg.OFF_LICENCE, 99);
        RelayKilpReader.applyLegUpdate(kilp, layout, t.recordIndex(), 3,
                RelayProtocol.LegField.NAME.flag | RelayProtocol.LegField.BADGE.flag, leg);
        RelayLeg after = RelayKilpReader.readTeam(kilp, layout, t.recordIndex()).leg(3);
        assertEquals("Uusi", after.surname());
        assertEquals("Juoksija", after.firstName());
        assertEquals(1234567, after.badge());
        assertEquals(0, after.licence(), "licence was not in the mask");
        assertEquals(t.leg(2).name(), RelayKilpReader.readTeam(kilp, layout, t.recordIndex()).leg(2).name());
    }

    @Test
    void timeAndStatusGoToTheirLeg(@TempDir Path tmp) throws Exception {
        Path kilp = Files.copy(DATA.resolve("KILP.DAT"), tmp.resolve("KILP.DAT"));
        int dk = team(24).recordIndex();
        RelayKilpReader.writeTime(kilp, layout, dk, 1, 0, 2_594_000 - 3_600_000);
        RelayKilpReader.writeTime(kilp, layout, dk, 1, 1, 1_228_000 - 3_600_000);
        RelayKilpReader.writeStatus(kilp, layout, dk, 2, 'H', "", 0);
        RelayTeam t = RelayKilpReader.readTeam(kilp, layout, dk);
        assertEquals(2_594_000 - 3_600_000, t.leg(1).finishTime());
        assertEquals(1_228_000 - 3_600_000, t.leg(1).times()[1]);
        assertEquals(RelayLeg.NO_TIME, t.leg(1).times()[2]);
        assertEquals('H', t.leg(2).status());
        assertEquals('-', t.leg(1).status());
    }
}
