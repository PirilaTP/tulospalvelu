package in.virit.pirila.live;

import java.util.List;

/**
 * Class metadata — the payload of the retained
 * {@code meta/class/{classId}} topic.
 *
 * @param classId     class identifier as used in topics
 * @param competitors how many competitors are entered
 * @param controls    intermediate timing points in course order (the finish is
 *                    implicit and always present)
 */
public record LiveClass(String classId, int competitors, List<LiveControl> controls) {

    /**
     * One intermediate timing point of the class.
     *
     * @param order      1-based position on the course
     * @param code       control code, null when not configured
     * @param distanceKm distance from the start, null when not configured
     * @param isPublic   whether the organiser marked the point as publishable
     *                   (KilpSrj.xml {@code <Public>})
     */
    public record LiveControl(int order, Integer code, Double distanceKm, boolean isPublic) {}
}
