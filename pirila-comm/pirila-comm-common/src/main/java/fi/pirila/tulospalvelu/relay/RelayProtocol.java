package fi.pirila.tulospalvelu.relay;

import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.charset.StandardCharsets;

/**
 * Workstation messages of the relay (Juk/VCom.cpp, combufrec in Juk/VDef.h).
 *
 * <p>The frame, acknowledgements and the ALKUT handshake are those of the
 * individual competition (TulospalveluProtocol), with two differences that
 * matter: ALKUT carries stage 0, and the message classes and their payloads are
 * the relay's own. Class 2 is OSUUST here, not KILPPVT. The receiver checks every
 * payload against its expected length (init_class_len), and a relay station stops
 * receiving for good on a class it does not know (H-026), so a relay peer must
 * send only these classes with exactly these lengths.
 *
 * <p>All payloads start with {@code tarf, pakota, INT16 dk} (dk = record index in
 * KILP.DAT), then for all but KILPT {@code INT16 bib, INT16 leg} (1-based).
 */
public final class RelayProtocol {

    public static final byte KILPT = 1;          // team data
    public static final byte OSUUST = 2;         // one leg, fields chosen by a mask
    public static final byte VAIN_TULOST = 3;    // one time of a leg
    public static final byte TARKT = 5;          // status and penalties of a leg
    public static final byte VEMITT = 8;         // emit card moved to another leg
    public static final byte YHTEISLAHTOT = 9;   // mass start times of a class

    public static final int KILPT_LENGTH = 6 + RelayLayout.BASE_SIZE;        // 144
    public static final int OSUUST_LENGTH = 12 + RelayLayout.LEG_SIZE0;      // 160
    public static final int VAIN_TULOST_LENGTH = 18;
    public static final int TARKT_LENGTH = 17;

    /** Leg fields an OSUUST message can carry, with their mask bit (tark_osuus). */
    public enum LegField {
        NAME(0x1, RelayLeg.OFF_NAME, 40),               // kilpparam.lnimi = OSNIMIL
        LICENCE(0x2, RelayLeg.OFF_LICENCE, 4),
        CLUB(0x4, RelayLeg.OFF_CLUB, 31),
        RANK(0x8, RelayLeg.OFF_RANK, 16),
        FORKING(0x10, RelayLeg.OFF_FORKING, 9),
        BADGE(0x20, RelayLeg.OFF_BADGE, 4),
        BADGE2(0x40, RelayLeg.OFF_BADGE + 4, 4),
        RENTAL(0x80, RelayLeg.OFF_RENTAL, 1),
        RENTAL2(0x100, RelayLeg.OFF_RENTAL + 1, 1),
        NOTE(0x200, RelayLeg.OFF_NOTE, 10),
        NEW(0x400, RelayLeg.OFF_NEW, 1),
        TRACKING(0x800, RelayLeg.OFF_TRACKING, 1),
        START(0x4000, RelayLeg.OFF_START, 4),
        START_KIND(0x8000, RelayLeg.OFF_START_KIND, 1),
        STATUS(0x10000, RelayLeg.OFF_STATUS, 1),
        PENALTIES(0x20000, RelayLeg.OFF_PENALTIES, 6),
        PENALTY(0x40000, RelayLeg.OFF_PENALTY, 4);

        public final int flag;
        final int offset;
        final int size;

        LegField(int flag, int offset, int size) {
            this.flag = flag;
            this.offset = offset;
            this.size = size;
        }
    }

    /** Runner, licence, club and both cards: what a runner order entry changes. */
    public static final int RUNNER_FIELDS = LegField.NAME.flag | LegField.LICENCE.flag
            | LegField.CLUB.flag | LegField.BADGE.flag | LegField.BADGE2.flag;

    public record TeamMessage(int dk, int entno, byte[] base) {
    }

    public record LegMessage(int dk, int bib, int leg, int mask, byte[] legData) {
    }

    public record TimeMessage(int dk, int bib, int leg, int point, int time, int position) {
    }

    public record StatusMessage(int dk, int bib, int leg, String penalties, int penalty, char status) {
    }

    private RelayProtocol() {
    }

    // --- KILPT: tarf, pakota, dk, entno (old bib, 0 = new team), team data ---

    public static byte[] buildTeam(int dk, int entno, byte[] base) {
        ByteBuffer b = buffer(KILPT_LENGTH);
        b.putShort(2, (short) dk).putShort(4, (short) entno);
        b.put(6, base, 0, RelayLayout.BASE_SIZE);
        return b.array();
    }

    public static TeamMessage parseTeam(byte[] d) {
        if (d.length < KILPT_LENGTH) {
            return null;
        }
        ByteBuffer b = wrap(d);
        byte[] base = new byte[RelayLayout.BASE_SIZE];
        System.arraycopy(d, 6, base, 0, base.length);
        return new TeamMessage(b.getShort(2), b.getShort(4), base);
    }

    // --- OSUUST: tarf, pakota, dk, bib, leg, INT32 mask, leg data (148 bytes) ---

    public static byte[] buildLeg(int dk, int bib, int leg, int mask, byte[] legData) {
        ByteBuffer b = buffer(OSUUST_LENGTH);
        b.putShort(2, (short) dk).putShort(4, (short) bib).putShort(6, (short) leg).putInt(8, mask);
        b.put(12, legData, 0, RelayLayout.LEG_SIZE0);
        return b.array();
    }

    public static LegMessage parseLeg(byte[] d) {
        if (d.length < OSUUST_LENGTH) {
            return null;
        }
        ByteBuffer b = wrap(d);
        byte[] leg = new byte[RelayLayout.LEG_SIZE0];
        System.arraycopy(d, 12, leg, 0, leg.length);
        return new LegMessage(b.getShort(2), b.getShort(4), b.getShort(6), b.getInt(8), leg);
    }

    // --- VAIN_TULOST: tarf, pakota, dk, bib, leg, point, INT32 time, INT16 position, UINT16 machine ---

    /**
     * One time of a leg: {@code point} 0 is the changeover or finish, 1.. the
     * intermediate points; {@code time} is the clock time in ms from t0 (not the
     * leg time), as the relay record keeps it.
     */
    public static byte[] buildTime(int dk, int bib, int leg, int point, int time) {
        ByteBuffer b = buffer(VAIN_TULOST_LENGTH);
        b.putShort(2, (short) dk).putShort(4, (short) bib).putShort(6, (short) leg)
                .putShort(8, (short) point).putInt(10, time).putShort(14, (short) 0);
        return b.array();
    }

    public static TimeMessage parseTime(byte[] d) {
        if (d.length < VAIN_TULOST_LENGTH) {
            return null;
        }
        ByteBuffer b = wrap(d);
        return new TimeMessage(b.getShort(2), b.getShort(4), b.getShort(6), b.getShort(8),
                b.getInt(10), b.getShort(14));
    }

    // --- TARKT: tarf, pakota, dk, bib, leg, ampsakot[6], INT16 penalty, status ---

    public static byte[] buildStatus(int dk, int bib, int leg, char status, String penalties, int penalty) {
        ByteBuffer b = buffer(TARKT_LENGTH);
        b.putShort(2, (short) dk).putShort(4, (short) bib).putShort(6, (short) leg);
        byte[] p = penalties.getBytes(StandardCharsets.UTF_8);
        b.put(8, p, 0, Math.min(p.length, 5));
        b.putShort(14, (short) penalty).put(16, (byte) status);
        return b.array();
    }

    public static StatusMessage parseStatus(byte[] d) {
        if (d.length < TARKT_LENGTH) {
            return null;
        }
        ByteBuffer b = wrap(d);
        return new StatusMessage(b.getShort(2), b.getShort(4), b.getShort(6),
                RelayLeg.text(d, 8, 6), b.getShort(14), (char) (d[16] & 0xFF));
    }

    private static ByteBuffer buffer(int length) {
        return ByteBuffer.allocate(length).order(ByteOrder.LITTLE_ENDIAN);
    }

    private static ByteBuffer wrap(byte[] d) {
        return ByteBuffer.wrap(d).order(ByteOrder.LITTLE_ENDIAN);
    }
}
