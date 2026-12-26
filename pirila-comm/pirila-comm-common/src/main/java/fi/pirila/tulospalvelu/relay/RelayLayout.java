package fi.pirila.tulospalvelu.relay;

import java.io.IOException;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.regex.Matcher;
import java.util.regex.Pattern;

/**
 * Size of the relay record of one competition (ViestiWin, ViestiMaali).
 *
 * <p>The record is the C++ struct written in pieces, {@code #pragma pack(1)}
 * (Juk/VDef.h, Juk/vdat.cpp pack/unpack): 138 bytes of team data, then for each
 * leg 148 bytes and a time array of {@code intermediaries + 1} entries of 6 bytes
 * (va[0] is the changeover or finish, va[1..] the intermediate points). The
 * number of legs and of intermediate points come from KilpSrj.xml
 * ({@code Software/FileFormat/Legs} and {@code Intermediaries}).
 * See doc/arkkitehtuuri/tiedostomuodot.md, "KILP.DAT: viestitietue".
 *
 * @param legs          legs in the file (the most any class has)
 * @param intermediaries intermediate time points per leg
 */
public record RelayLayout(int legs, int intermediaries) {

    /** kilprecsize0: team data before the legs. */
    public static final int BASE_SIZE = 138;
    /** osrecsize0: a leg without its time array (HAJONTA 8, all relay builds). */
    public static final int LEG_SIZE0 = 148;
    /** vatp: INT32 time, INT16 position. */
    public static final int TIME_SIZE = 6;

    private static final Pattern FILE_FORMAT = Pattern.compile(
            "<FileFormat>\\s*<Legs>(\\d+)</Legs>\\s*<Intermediaries>(\\d+)</Intermediaries>",
            Pattern.DOTALL);

    public int legSize() {
        return LEG_SIZE0 + (intermediaries + 1) * TIME_SIZE;
    }

    public int recordSize() {
        return BASE_SIZE + legs * legSize();
    }

    /** Offset of leg {@code leg} (1-based) in a record. */
    public int legOffset(int leg) {
        return BASE_SIZE + (leg - 1) * legSize();
    }

    /** The layout a relay KilpSrj.xml describes. */
    public static RelayLayout fromKilpSrj(Path kilpSrj) throws IOException {
        Matcher m = FILE_FORMAT.matcher(Files.readString(kilpSrj));
        if (!m.find()) {
            throw new IOException(kilpSrj + ": no relay FileFormat (Legs, Intermediaries)");
        }
        return new RelayLayout(Integer.parseInt(m.group(1)), Integer.parseInt(m.group(2)));
    }
}
