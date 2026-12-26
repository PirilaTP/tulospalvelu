package fi.pirila.tulospalvelu.relay;

import java.io.IOException;
import java.io.RandomAccessFile;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.ArrayList;
import java.util.List;

/**
 * Reads and writes the relay KILP.DAT (ViestiWin, ViestiMaali).
 *
 * <p>Record 0 is the dbboxm header (doc/arkkitehtuuri/tiedostomuodot.md); the
 * teams follow, one {@link RelayLayout#recordSize()} record each. A record whose
 * first INT16 is not 0 is deleted. Writing is for a workstation's own copy, as the
 * C++ receiver does it (Juk/VCom.cpp tark_osuus, tark_tls, tark_trk); the programs
 * keep the file open, so do not write a file one of them is using.
 */
public final class RelayKilpReader {

    private RelayKilpReader() {
    }

    /** Number of records including the header, as the header says. */
    public static int readNumrec(Path kilpDat) throws IOException {
        try (RandomAccessFile f = new RandomAccessFile(kilpDat.toFile(), "r")) {
            byte[] header = new byte[8];
            f.readFully(header);
            return ByteBuffer.wrap(header).order(ByteOrder.LITTLE_ENDIAN).getShort(6) & 0xFFFF;
        }
    }

    /** The active teams in file order. */
    public static List<RelayTeam> read(Path kilpDat, RelayLayout layout) throws IOException {
        byte[] data = Files.readAllBytes(kilpDat);
        int recl = layout.recordSize();
        if (data.length % recl != 0) {
            throw new IOException(kilpDat + ": " + data.length + " bytes is not a whole number of "
                    + recl + "-byte relay records (" + layout + ")");
        }
        List<RelayTeam> teams = new ArrayList<>();
        ByteBuffer b = ByteBuffer.wrap(data).order(ByteOrder.LITTLE_ENDIAN);
        for (int r = 1; r < data.length / recl; r++) {
            int off = r * recl;
            if (b.getShort(off + RelayTeam.OFF_STATUS) != 0 || b.getShort(off + RelayTeam.OFF_BIB) <= 0) {
                continue;
            }
            teams.add(RelayTeam.decode(r, data, off, layout));
        }
        return teams;
    }

    public static RelayTeam readTeam(Path kilpDat, RelayLayout layout, int dk) throws IOException {
        return RelayTeam.decode(dk, readRecord(kilpDat, layout, dk), 0, layout);
    }

    public static byte[] readRecord(Path kilpDat, RelayLayout layout, int dk) throws IOException {
        byte[] rec = new byte[layout.recordSize()];
        try (RandomAccessFile f = new RandomAccessFile(kilpDat.toFile(), "r")) {
            f.seek((long) dk * rec.length);
            f.readFully(rec);
        }
        return rec;
    }

    /** The team data part (138 bytes) of a record, as KILPT carries it. */
    public static byte[] readBase(Path kilpDat, RelayLayout layout, int dk) throws IOException {
        byte[] base = new byte[RelayLayout.BASE_SIZE];
        System.arraycopy(readRecord(kilpDat, layout, dk), 0, base, 0, base.length);
        return base;
    }

    /** Leg {@code leg} (1-based) without its time array (148 bytes), as OSUUST carries it. */
    public static byte[] readLeg(Path kilpDat, RelayLayout layout, int dk, int leg) throws IOException {
        byte[] out = new byte[RelayLayout.LEG_SIZE0];
        System.arraycopy(readRecord(kilpDat, layout, dk), layout.legOffset(leg), out, 0, out.length);
        return out;
    }

    /** Replaces the team data of a record (an incoming KILPT). */
    public static void writeBase(Path kilpDat, RelayLayout layout, int dk, byte[] base) throws IOException {
        write(kilpDat, (long) dk * layout.recordSize(), base, 0, RelayLayout.BASE_SIZE);
    }

    /**
     * Applies a leg update: only the fields {@code mask} names are copied from
     * {@code legData} (148 bytes), as tark_osuus does (Juk/VCom.cpp).
     */
    public static void applyLegUpdate(Path kilpDat, RelayLayout layout, int dk, int leg,
                                      int mask, byte[] legData) throws IOException {
        long base = (long) dk * layout.recordSize() + layout.legOffset(leg);
        for (RelayProtocol.LegField field : RelayProtocol.LegField.values()) {
            if ((mask & field.flag) != 0) {
                write(kilpDat, base + field.offset, legData, field.offset, field.size);
            }
        }
    }

    /** va[point] of a leg: 0 = changeover or finish, 1.. intermediate points (tark_tls). */
    public static void writeTime(Path kilpDat, RelayLayout layout, int dk, int leg, int point,
                                 int time) throws IOException {
        byte[] t = new byte[4];
        ByteBuffer.wrap(t).order(ByteOrder.LITTLE_ENDIAN).putInt(time);
        write(kilpDat, (long) dk * layout.recordSize() + layout.legOffset(leg)
                + RelayLeg.OFF_TIMES + (long) point * RelayLayout.TIME_SIZE, t, 0, 4);
    }

    /** Status and penalties of a leg (tark_trk). */
    public static void writeStatus(Path kilpDat, RelayLayout layout, int dk, int leg, char status,
                                   String penalties, int penalty) throws IOException {
        byte[] leg0 = readLeg(kilpDat, layout, dk, leg);
        leg0[RelayLeg.OFF_STATUS] = (byte) status;
        RelayLeg.putText(leg0, RelayLeg.OFF_PENALTIES, 6, penalties);
        ByteBuffer.wrap(leg0).order(ByteOrder.LITTLE_ENDIAN).putInt(RelayLeg.OFF_PENALTY, penalty);
        applyLegUpdate(kilpDat, layout, dk, leg,
                RelayProtocol.LegField.STATUS.flag | RelayProtocol.LegField.PENALTIES.flag
                        | RelayProtocol.LegField.PENALTY.flag, leg0);
    }

    private static void write(Path kilpDat, long pos, byte[] data, int off, int len) throws IOException {
        try (RandomAccessFile f = new RandomAccessFile(kilpDat.toFile(), "rw")) {
            f.seek(pos);
            f.write(data, off, len);
        }
    }
}
