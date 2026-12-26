package in.virit.pirila.live.relay;

import java.util.Collection;

/** Changes of the relay live model (RelayLiveService). */
public interface RelayLiveListener {

    /** The model was built anew: publish everything. */
    default void onRelayReset() {}

    default void onTeamsChanged(Collection<RelayLiveModel.Team> changed) {}

    default void onRelayPassing(RelayLiveModel.Passing passing) {}
}
