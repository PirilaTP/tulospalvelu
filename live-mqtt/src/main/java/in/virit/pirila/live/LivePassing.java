package in.virit.pirila.live;

/**
 * "Someone just went past a timing point" — the payload of the non-retained
 * {@code passing/{classId}/{control}} topic.
 *
 * <p>Carries the derived context an announcer needs at that instant (placement,
 * gap to the leader) so a client doesn't have to recompute it. The competitor's
 * full state arrives separately on the retained competitor topic.
 *
 * @param control        "start", "finish" or the intermediate point number
 * @param order          -1 start, 0 finish, 1..N intermediate
 * @param code           control code, null when the class has none configured
 * @param timeMs         elapsed time from the start, null for a start passing
 * @param timeOfDay      wall-clock epoch milliseconds, null when the start time is unknown
 * @param position       placement at this point, null when unranked
 * @param behindLeaderMs gap to the fastest time at this point, null when unranked
 * @param leaderKilpno   who currently holds the fastest time at this point, null if none
 * @param receivedAt     epoch milliseconds when live-mqtt processed the message
 * @param seq            monotonically increasing event counter
 */
public record LivePassing(
        String eventId,
        String control,
        int order,
        Integer code,
        int kilpno,
        String classId,
        String firstName,
        String lastName,
        String club,
        Integer timeMs,
        Long timeOfDay,
        Integer position,
        Integer behindLeaderMs,
        Integer leaderKilpno,
        long receivedAt,
        long seq) {
}
