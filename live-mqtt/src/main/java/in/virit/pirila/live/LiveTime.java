package in.virit.pirila.live;

import fi.pirila.tulospalvelu.Competitor;

import java.time.LocalDate;
import java.time.ZoneId;

/**
 * Converts Pirilä's time representation into plain epoch milliseconds.
 *
 * <p>Two representations exist in the data and they are easy to confuse:
 * <ul>
 *   <li><b>Wall-clock values</b> (tlahto, punch times) are milliseconds
 *       <em>from noon</em>, signed — 0 is 12:00, +3 600 000 is 13:00,
 *       −3 600 000 is 11:00. See {@code NORMKELLO} in the C++ sources and
 *       {@link Competitor#formatStartTime()}.</li>
 *   <li><b>Elapsed values</b> (results, splits) are plain milliseconds and need
 *       no conversion.</li>
 * </ul>
 *
 * <p>Turning a wall-clock value into an epoch timestamp needs the competition
 * date, which <b>KilpSrj.xml does not contain</b> — it only carries a year and
 * the file's creation time. The date therefore defaults to the day live-mqtt is
 * running on (correct during a live competition) and can be pinned with
 * {@code tulospalvelu.live.event-date}.
 */
public class LiveTime {

    private static final long MS_PER_DAY = 24L * 3_600_000;
    /** Offset that maps "ms from noon" into "ms from midnight", modulo a day. */
    private static final long NOON_SHIFT = 36L * 3_600_000;

    private final ZoneId zone;
    private final LocalDate eventDate;
    private final long startOfDayEpochMs;

    public LiveTime(LocalDate eventDate, ZoneId zone) {
        this.eventDate = eventDate;
        this.zone = zone;
        this.startOfDayEpochMs = eventDate.atStartOfDay(zone).toInstant().toEpochMilli();
    }

    public LocalDate eventDate() {
        return eventDate;
    }

    public ZoneId zone() {
        return zone;
    }

    /**
     * Wall-clock value (ms from noon) to epoch milliseconds, or null when the
     * value is the "not set" sentinel.
     */
    public Long toEpochMs(int pirilaClockMs) {
        if (pirilaClockMs == Competitor.TLAHTO_NOT_SET) return null;
        long msOfDay = Math.floorMod((long) pirilaClockMs + NOON_SHIFT, MS_PER_DAY);
        return startOfDayEpochMs + msOfDay;
    }

    /**
     * Epoch milliseconds of a point reached {@code elapsedMs} after the start,
     * or null when the start time is unknown.
     */
    public Long atElapsed(Long startEpochMs, int elapsedMs) {
        return startEpochMs == null ? null : startEpochMs + elapsedMs;
    }
}
