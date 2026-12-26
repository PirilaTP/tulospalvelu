package in.virit.pirila.service;

/**
 * What actually changed, as opposed to the coarse
 * {@code Consumer<Competitor>} listener the grid uses.
 *
 * <p>The grid only needs to know that a row is dirty, but the live results API
 * has to distinguish a split from a finish from a retirement — a split at
 * control 3 is an announceable event, a name correction is not. All methods are
 * defaulted so a listener implements only what it consumes.
 *
 * <p>Callbacks run on a Netty thread. Implementations must not block and must
 * arrange their own thread confinement (UI.access, executor hand-off, ...).
 */
public interface CompetitionEventListener {

    /**
     * An intermediate time was recorded.
     *
     * @param recordIndex KILP.DAT record index (dk)
     * @param stage       0-based stage index
     * @param order       1-based intermediate point, matching the class's
     *                    KilpSrj.xml {@code <Intermediary Order="n">}
     * @param timeMs      elapsed time from the start in milliseconds, 0 = cleared
     */
    default void onSplit(int recordIndex, int stage, int order, int timeMs) {}

    /** A finish time was recorded, or cleared when {@code timeMs == 0}. */
    default void onFinish(int recordIndex, int stage, int timeMs) {}

    /**
     * The start time changed. Milliseconds from noon, Pirilä convention; the
     * {@link fi.pirila.tulospalvelu.Competitor#TLAHTO_NOT_SET} sentinel means
     * "no start time".
     */
    default void onStartTime(int recordIndex, int stage, int timeMs) {}

    /** The status (keskhyl) changed: '-' open, 'E' DNS, 'K' DNF, 'H' DSQ. */
    default void onStatus(int recordIndex, char keskhyl) {}

    /** Record-level data changed: name, club, class, bib or card. */
    default void onCompetitorData(int recordIndex) {}
}
