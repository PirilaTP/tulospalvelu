package fi.pirila.tulospalvelu.relay;

import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.util.ArrayList;
import java.util.List;

/**
 * A relay team (C++ {@code kilptietue}, Juk/VDef.h), decoded.
 *
 * @param recordIndex position in KILP.DAT (dk), the key in workstation messages
 * @param bib         team number (kilpno)
 * @param club        club (seura)
 * @param teamNumber  the club's team number (joukkue): "Club 2"
 * @param classIndex  index of the class in KilpSrj.xml (ClassNo - 1)
 * @param country     country code
 * @param teamName    team name when it is not "club + number" (joukknimi)
 * @param legs        the legs, leg 1 first
 */
public record RelayTeam(int recordIndex, int bib, String club, int teamNumber, int classIndex,
                        String country, String teamName, List<RelayLeg> legs) {

    // Offsets in kilptietue (#pragma pack(1)).
    public static final int OFF_STATUS = 0;        // INT16 kilpstatus, 0 = active
    public static final int OFF_BIB = 2;           // INT16 kilpno
    public static final int OFF_UPDATED = 4;       // INT32 paivitys
    public static final int OFF_CLUB = 8;          // char seura[51]
    public static final int OFF_TEAM_NUMBER = 59;  // INT16 joukkue
    public static final int OFF_CLASS = 61;        // INT16 sarja
    public static final int OFF_COUNTRY = 63;      // char maa[4]
    public static final int OFF_TEAM_ID = 67;      // INT32 joukkid
    public static final int OFF_TEAM_NAME = 71;    // char joukknimi[31]

    /** "Club 2", or the team name when it has one. */
    public String displayName() {
        if (!teamName.isEmpty()) {
            return teamName;
        }
        return teamNumber > 0 ? club + " " + teamNumber : club;
    }

    public RelayLeg leg(int leg) {
        return legs.get(leg - 1);
    }

    /** Decodes a whole record, or only the team data when {@code buf} is shorter. */
    public static RelayTeam decode(int recordIndex, byte[] buf, int off, RelayLayout layout) {
        ByteBuffer b = ByteBuffer.wrap(buf).order(ByteOrder.LITTLE_ENDIAN);
        List<RelayLeg> legs = new ArrayList<>();
        for (int leg = 1; leg <= layout.legs(); leg++) {
            int lo = off + layout.legOffset(leg);
            if (lo + RelayLayout.LEG_SIZE0 > buf.length) {
                break;
            }
            legs.add(RelayLeg.decode(buf, lo, layout.intermediaries()));
        }
        return new RelayTeam(recordIndex, b.getShort(off + OFF_BIB),
                RelayLeg.text(buf, off + OFF_CLUB, 51), b.getShort(off + OFF_TEAM_NUMBER),
                b.getShort(off + OFF_CLASS), RelayLeg.text(buf, off + OFF_COUNTRY, 4),
                RelayLeg.text(buf, off + OFF_TEAM_NAME, 31), List.copyOf(legs));
    }
}
