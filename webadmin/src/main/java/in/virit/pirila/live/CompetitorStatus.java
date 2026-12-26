package in.virit.pirila.live;

/**
 * Competitor status as the live API exposes it.
 *
 * <p>Deliberately event-driven: every value here changes only when a message
 * arrives, never with the passing of time. That is what makes a retained MQTT
 * state message safe to cache indefinitely. "Out on the course" is therefore
 * not a status — a client derives it from {@code REGISTERED && startTime <= now}.
 */
public enum CompetitorStatus {
    /** Entered and not yet finished. */
    REGISTERED,
    /** Has a finish time. */
    FINISHED,
    /** Ei lähtenyt — did not start (Pirilä keskhyl 'E'). */
    DNS,
    /** Keskeyttänyt — did not finish (keskhyl 'K'). */
    DNF,
    /** Hylätty — disqualified (keskhyl 'H'). */
    DSQ,
    /** Vacant or withdrawn placeholder entry (keskhyl 'V' / 'P'); excluded from rankings. */
    NOT_COMPETING;

    /**
     * Map a Pirilä keskhyl character plus the presence of a finish time.
     * Marks not listed here ('T'/'I' time marks and the '-'/NUL open state) mean
     * "no decision yet" and fall through to REGISTERED/FINISHED.
     */
    public static CompetitorStatus of(char keskhyl, boolean hasFinishTime) {
        return switch (Character.toUpperCase(keskhyl)) {
            case 'E' -> DNS;
            case 'K' -> DNF;
            case 'H' -> DSQ;
            case 'V', 'P' -> NOT_COMPETING;
            default -> hasFinishTime ? FINISHED : REGISTERED;
        };
    }

    /** True when this competitor should be left out of time rankings. */
    public boolean isRanked() {
        return this == FINISHED || this == REGISTERED;
    }
}
