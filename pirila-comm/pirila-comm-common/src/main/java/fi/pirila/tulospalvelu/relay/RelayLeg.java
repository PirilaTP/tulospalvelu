package fi.pirila.tulospalvelu.relay;

import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.charset.StandardCharsets;
import java.util.Arrays;

/**
 * One leg of a relay team (C++ {@code osrec}, Juk/VDef.h), decoded.
 *
 * <p>Strings of the relay record are UTF-8 (Juk/VInit.cpp forces
 * {@code kilpparam.chars} to '8'). The runner's name is stored as
 * {@code "Surname|First name"} (osrec::setNimi). Times are milliseconds from the
 * competition's zero time t0, {@link #NO_TIME} when there is none.
 *
 * @param surname     runner's surname, empty if the leg has no runner yet
 * @param firstName   runner's first name
 * @param licence     licence number (lisno), 0 if none
 * @param club        runner's own club if not the team's (osseura)
 * @param badge       emit card
 * @param badge2      second emit card
 * @param startTime   individual start time (ylahto), {@link #NO_TIME} = after the previous leg
 * @param status      '-' open, 'T' result, 'K' did not finish, 'H' disqualified, 'E' did not start
 * @param times       va[0] changeover/finish time, va[1..] intermediate times
 * @param positions   positions at the same points (0 = none)
 */
public record RelayLeg(String surname, String firstName, int licence, String club,
                       int badge, int badge2, int startTime, char status,
                       int[] times, int[] positions) {

    public static final int NO_TIME = -24 * 3600 * 1000;

    // Offsets in osrec (#pragma pack(1)).
    public static final int OFF_NAME = 0;          // char nimi[41]
    public static final int OFF_LICENCE = 41;      // INT32
    public static final int OFF_CLUB = 45;         // char osseura[31]
    public static final int OFF_RANK = 76;         // char arvo[16]
    public static final int OFF_FORKING = 92;      // char hajonta[9]
    public static final int OFF_BADGE = 101;       // INT32 badge[2]
    public static final int OFF_RENTAL = 109;      // char laina[2]
    public static final int OFF_NOTE = 111;        // union: selitys[10] ...
    public static final int OFF_NEW = 126;         // char uusi
    public static final int OFF_TRACKING = 127;    // char seuranta
    public static final int OFF_MACHINE = 128;     // UINT16 kone
    public static final int OFF_POSITION = 130;    // INT16 ossija
    public static final int OFF_START = 132;       // INT32 ylahto
    public static final int OFF_START_KIND = 136;  // UINT8 lahtolaji
    public static final int OFF_STATUS = 137;      // char keskhyl
    public static final int OFF_PENALTIES = 138;   // char ampsakot[6]
    public static final int OFF_PENALTY = 144;     // INT32 sakko
    public static final int OFF_TIMES = 148;       // vatp va[intermediaries + 1]

    public static final int NAME_SIZE = 41;
    public static final int CLUB_SIZE = 31;

    public boolean hasRunner() {
        return !surname.isEmpty() || !firstName.isEmpty();
    }

    /** "First Last", for showing. */
    public String name() {
        return (firstName + " " + surname).trim();
    }

    public int finishTime() {
        return times[0];
    }

    /** Decodes a leg from {@code buf} at {@code off} (a record or an OSUUST message). */
    public static RelayLeg decode(byte[] buf, int off, int intermediaries) {
        ByteBuffer b = ByteBuffer.wrap(buf).order(ByteOrder.LITTLE_ENDIAN);
        String name = text(buf, off + OFF_NAME, NAME_SIZE);
        int bar = name.indexOf('|');
        String surname = bar >= 0 ? name.substring(0, bar) : name;
        String first = bar >= 0 ? name.substring(bar + 1) : "";
        int[] times = new int[intermediaries + 1];
        int[] positions = new int[intermediaries + 1];
        boolean hasTimes = buf.length >= off + OFF_TIMES + (intermediaries + 1) * RelayLayout.TIME_SIZE;
        for (int i = 0; i <= intermediaries; i++) {
            if (hasTimes) {
                times[i] = b.getInt(off + OFF_TIMES + i * RelayLayout.TIME_SIZE);
                positions[i] = b.getShort(off + OFF_TIMES + i * RelayLayout.TIME_SIZE + 4);
            } else {
                times[i] = NO_TIME;
            }
        }
        return new RelayLeg(surname, first, b.getInt(off + OFF_LICENCE),
                text(buf, off + OFF_CLUB, CLUB_SIZE),
                b.getInt(off + OFF_BADGE), b.getInt(off + OFF_BADGE + 4),
                b.getInt(off + OFF_START), (char) (buf[off + OFF_STATUS] & 0xFF), times, positions);
    }

    /** Writes the runner's name as osrec::setNimi does: "Surname|First name", UTF-8, cut to fit. */
    public static void putName(byte[] buf, int off, String surname, String firstName) {
        String name = firstName == null || firstName.isEmpty() ? surname : surname + "|" + firstName;
        putText(buf, off + OFF_NAME, NAME_SIZE, name);
    }

    /** UTF-8 text into a char[size] field, zero-filled, cut at a character boundary. */
    public static void putText(byte[] buf, int off, int size, String text) {
        Arrays.fill(buf, off, off + size, (byte) 0);
        byte[] data = text.getBytes(StandardCharsets.UTF_8);
        while (data.length > size - 1) {
            text = text.substring(0, text.length() - 1);
            data = text.getBytes(StandardCharsets.UTF_8);
        }
        System.arraycopy(data, 0, buf, off, data.length);
    }

    static String text(byte[] buf, int off, int size) {
        int end = off;
        while (end < off + size && buf[end] != 0) {
            end++;
        }
        return new String(buf, off, end - off, StandardCharsets.UTF_8);
    }
}
