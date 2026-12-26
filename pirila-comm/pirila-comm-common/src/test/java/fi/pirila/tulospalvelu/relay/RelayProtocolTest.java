package fi.pirila.tulospalvelu.relay;

import org.junit.jupiter.api.Test;

import static org.junit.jupiter.api.Assertions.*;

class RelayProtocolTest {

    @Test
    void lengthsAreThoseOfTheRelayReceiver() {
        // Juk/VCom.cpp init_class_len with kilprecsize0 138 and osrecsize0 148.
        assertEquals(144, RelayProtocol.buildTeam(1, 0, new byte[138]).length);
        assertEquals(160, RelayProtocol.buildLeg(1, 1, 1, 0, new byte[148]).length);
        assertEquals(18, RelayProtocol.buildTime(1, 1, 1, 0, 0).length);
        assertEquals(17, RelayProtocol.buildStatus(1, 1, 1, '-', "", 0).length);
    }

    @Test
    void messagesRoundTrip() {
        byte[] leg = new byte[148];
        RelayLeg.putName(leg, 0, "Mäkelä", "Säde");
        var l = RelayProtocol.parseLeg(RelayProtocol.buildLeg(17, 24, 3, RelayProtocol.RUNNER_FIELDS, leg));
        assertEquals(17, l.dk());
        assertEquals(24, l.bib());
        assertEquals(3, l.leg());
        assertEquals(RelayProtocol.RUNNER_FIELDS, l.mask());
        assertEquals("Mäkelä", RelayLeg.decode(l.legData(), 0, 0).surname());
        assertEquals("Säde", RelayLeg.decode(l.legData(), 0, 0).firstName());

        var t = RelayProtocol.parseTime(RelayProtocol.buildTime(17, 24, 2, 1, -1_000_000));
        assertEquals(new RelayProtocol.TimeMessage(17, 24, 2, 1, -1_000_000, 0), t);

        var s = RelayProtocol.parseStatus(RelayProtocol.buildStatus(17, 24, 1, 'K', "12", 3));
        assertEquals(new RelayProtocol.StatusMessage(17, 24, 1, "12", 3, 'K'), s);

        byte[] base = new byte[138];
        base[2] = 24;
        var k = RelayProtocol.parseTeam(RelayProtocol.buildTeam(17, 24, base));
        assertEquals(17, k.dk());
        assertEquals(24, k.entno());
        assertEquals(24, k.base()[2]);
    }

    @Test
    void longNamesAreCutAtACharacterBoundary() {
        byte[] leg = new byte[148];
        RelayLeg.putName(leg, 0, "Äääääääääääääääääääää", "Öööööööööö");
        RelayLeg decoded = RelayLeg.decode(leg, 0, 0);
        assertTrue(decoded.surname().matches("Ää+"), decoded.surname());
        assertTrue(decoded.surname().getBytes(java.nio.charset.StandardCharsets.UTF_8).length <= 40);
        assertEquals(0, leg[40], "the 41st byte stays the terminator");
    }
}
