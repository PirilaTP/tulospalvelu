package fi.pirila.tulospalvelu.relay;

/** Relay messages received from a peer (see {@link RelayProtocol}). */
public interface RelayListener {

    /** KILPT: team data of record {@code dk}; {@code entno} is the old bib, 0 for a new team. */
    default void onRelayTeam(RelayProtocol.TeamMessage message) {}

    /** OSUUST: the fields {@code mask} names of one leg. */
    default void onRelayLeg(RelayProtocol.LegMessage message) {}

    /** VAIN_TULOST: one time of a leg. */
    default void onRelayTime(RelayProtocol.TimeMessage message) {}

    /** TARKT: status and penalties of a leg. */
    default void onRelayStatus(RelayProtocol.StatusMessage message) {}
}
