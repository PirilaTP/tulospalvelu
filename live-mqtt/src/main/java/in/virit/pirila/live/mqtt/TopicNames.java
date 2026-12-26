package in.virit.pirila.live.mqtt;

/**
 * Builds the topic tree of one event.
 *
 * <pre>
 * {prefix}/v1/{eventId}/meta/event                        retained
 * {prefix}/v1/{eventId}/meta/online                       retained
 * {prefix}/v1/{eventId}/meta/class/{classId}              retained
 * {prefix}/v1/{eventId}/competitor/{classId}/{kilpno}     retained
 * {prefix}/v1/{eventId}/passing/{classId}/{control}       not retained
 * </pre>
 *
 * <p>Class and control sit in their own levels so both of the filters an
 * announcer actually wants are plain MQTT wildcards: {@code passing/+/3} is
 * "everyone through control 3", {@code passing/H21/+} is "class H21 everywhere",
 * and {@code competitor/H21/+} is the class's current standings plus every
 * later change.
 */
public record TopicNames(String prefix, String eventId) {

    public String base() {
        return prefix + "/v1/" + eventId;
    }

    public String event() {
        return base() + "/meta/event";
    }

    public String online() {
        return base() + "/meta/online";
    }

    public String summary() {
        return base() + "/meta/summary";
    }

    public String clazz(String classId) {
        return base() + "/meta/class/" + classId;
    }

    public String competitor(String classId, int kilpno) {
        return base() + "/competitor/" + classId + "/" + kilpno;
    }

    public String passing(String classId, String control) {
        return base() + "/passing/" + classId + "/" + control;
    }

    /** Relay: a team's state. */
    public String team(String classId, int bib) {
        return base() + "/team/" + classId + "/" + bib;
    }

    /** Relay: a passing of leg {@code leg} at {@code control} ("1", "2", ..., "finish"). */
    public String relayPassing(String classId, int leg, String control) {
        return base() + "/passing/" + classId + "/" + leg + "/" + control;
    }
}
