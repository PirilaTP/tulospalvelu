package in.virit.pirila.live;

/**
 * One recorded time of a competitor.
 *
 * @param order          0 = finish, 1..N = intermediate point in course order
 * @param code           control code of the point, null when the class has no
 *                       configured code for it
 * @param timeMs         elapsed time from the start in milliseconds
 * @param position       placement at this point within the class, null while unranked
 * @param timeOfDay      wall-clock epoch milliseconds, null when the start time is unknown
 * @param behindLeaderMs gap to the fastest time at this point, null when unranked
 */
public record LiveSplit(
        int order,
        Integer code,
        int timeMs,
        Integer position,
        Long timeOfDay,
        Integer behindLeaderMs) {

    /** Topic/label form of {@link #order}: "finish" or the point number. */
    public String controlName() {
        return controlName(order);
    }

    /** Topic/label form of a point index: -1 start, 0 finish, otherwise the number. */
    public static String controlName(int order) {
        return switch (order) {
            case -1 -> "start";
            case 0 -> "finish";
            default -> String.valueOf(order);
        };
    }
}
