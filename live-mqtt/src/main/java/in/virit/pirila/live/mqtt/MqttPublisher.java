package in.virit.pirila.live.mqtt;

/**
 * The one thing {@link LiveMqttPublisher} needs from a broker connection.
 *
 * <p>Kept this narrow so the transport can be swapped — an in-process broker
 * would implement the same three methods — and so tests can assert on published
 * topics without a broker at all.
 */
public interface MqttPublisher {

    /**
     * Publish at QoS 1.
     *
     * @param topic    full topic
     * @param payload  UTF-8 bytes; an empty array on a retained topic clears it
     * @param retained whether the broker should keep this as the topic's
     *                 last-known value for future subscribers
     */
    void publish(String topic, byte[] payload, boolean retained);

    boolean isConnected();

    /**
     * Connect, registering a last will that clears the online flag if this
     * process dies. Called once the event id — and therefore the topic tree —
     * is known.
     *
     * @param willTopic   topic to publish the will on, retained
     * @param willPayload payload of the will
     */
    void connect(String willTopic, byte[] willPayload);

    void disconnect();
}
