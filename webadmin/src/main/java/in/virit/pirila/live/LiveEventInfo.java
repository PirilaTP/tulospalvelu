package in.virit.pirila.live;

/**
 * Event metadata — the payload of the retained {@code meta/event} topic.
 *
 * @param eventId    identifier used in every topic under this event
 * @param name       human-readable event name
 * @param discipline sport, e.g. "Orienteering"
 * @param stage      1-based competition stage/day this feed covers
 * @param eventDate  ISO date the wall-clock timestamps are anchored to
 * @param timezone   IANA zone the wall-clock timestamps were computed in
 * @param apiVersion semantic version of the payload contract
 */
public record LiveEventInfo(
        String eventId,
        String name,
        String discipline,
        int stage,
        String eventDate,
        String timezone,
        String apiVersion,
        long generatedAt) {
}
