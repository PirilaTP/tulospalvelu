package in.virit.pirila.live;

import java.util.Collection;

/** Sink for {@link LiveResultsService} output. */
public interface LiveUpdateListener {

    /**
     * These competitors' published state changed. One timing message can touch
     * many of them: a new finish re-ranks everyone slower in the class.
     * Implementations are expected to deduplicate and to skip republishing
     * states whose payload did not actually change.
     */
    default void onStateChanged(Collection<LiveCompetitor> changed) {}

    /** A competitor reached a timing point. */
    default void onPassing(LivePassing passing) {}

    /** The whole model was (re)built and every state should be republished. */
    default void onReset() {}
}
