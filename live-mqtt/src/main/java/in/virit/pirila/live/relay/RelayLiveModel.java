package in.virit.pirila.live.relay;

import java.util.List;

/**
 * Payloads of the relay live feed (live-mqtt/MQTT-API.md, "Relay"). Times are
 * milliseconds, wall-clock times epoch milliseconds; a value that does not apply
 * is null.
 */
public final class RelayLiveModel {

    private RelayLiveModel() {
    }

    /** meta/event of a relay. */
    public record Event(String eventId, String name, String type, int stage, String eventDate,
                        String timezone, String apiVersion, long generatedAt) {
    }

    /** meta/class/{classId}: the legs, their lengths and intermediate points. */
    public record ClassInfo(String classId, int teams, String startTime, List<Leg> legs) {

        public record Leg(int leg, Double distanceKm, List<Control> controls) {
        }

        public record Control(int order, Integer code, Double distanceKm, boolean isPublic) {
        }
    }

    /**
     * One time point of a leg. {@code control} is "1", "2", ... for the
     * intermediate points and "finish" for the changeover (or the finish of the
     * last leg).
     */
    public record Split(String control, int order, Integer legTimeMs, Integer teamTimeMs, Long timeOfDay,
                        Integer legPosition, Integer teamPosition, Integer behindMs) {
    }

    public record TeamLeg(int leg, String firstName, String lastName, String status, Long startTimeOfDay,
                          Integer legTimeMs, Integer legPosition, List<Split> splits) {
    }

    /** team/{classId}/{bib}: the team's whole current state (retained). */
    public record Team(String eventId, int bib, String classId, String name, String club, String status,
                       Integer leg, String control, Integer teamTimeMs, Integer position, Integer behindMs,
                       List<TeamLeg> legs, long seq) {
    }

    /** passing/{classId}/{leg}/{control}: a team through a point (not retained). */
    public record Passing(String eventId, String classId, int bib, String teamName, int leg, String control,
                          int order, String firstName, String lastName, Integer legTimeMs, Integer legPosition,
                          Integer teamTimeMs, Integer teamPosition, Integer behindMs, Long timeOfDay,
                          long receivedAt, long seq) {
    }
}
