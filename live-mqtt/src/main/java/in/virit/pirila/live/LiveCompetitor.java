package in.virit.pirila.live;

import java.util.List;

/**
 * A competitor's complete current state — the payload of the retained
 * {@code competitor/{classId}/{kilpno}} topic. Immutable snapshot: subscribing
 * to a class delivers one of these per competitor, and every later change
 * delivers a whole new one.
 *
 * @param kilpno      competition number, the stable external key
 * @param classId     class the competitor runs in
 * @param status      see {@link CompetitorStatus}
 * @param startTime   scheduled/actual start as epoch milliseconds, null when unset
 * @param finishTime  finish as epoch milliseconds, null when not finished
 * @param totalTimeMs finish time elapsed from the start, null when not finished
 * @param position    placement in the class, null while unranked
 * @param splits      recorded times in course order; points not reached are absent
 * @param updatedAt   epoch milliseconds when this state was produced
 * @param seq         monotonically increasing event counter, for gap detection
 */
public record LiveCompetitor(
        int kilpno,
        String classId,
        String firstName,
        String lastName,
        String club,
        String clubShort,
        CompetitorStatus status,
        Long startTime,
        Long finishTime,
        Integer totalTimeMs,
        Integer position,
        Integer behindLeaderMs,
        List<LiveSplit> splits,
        long updatedAt,
        long seq) {
}
