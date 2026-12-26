package in.virit.pirila.live.mqtt;

import com.hivemq.client.mqtt.MqttClient;
import com.hivemq.client.mqtt.datatypes.MqttQos;
import com.hivemq.client.mqtt.mqtt5.Mqtt5AsyncClient;
import com.hivemq.client.mqtt.mqtt5.Mqtt5ClientBuilder;
import org.slf4j.Logger;
import org.slf4j.LoggerFactory;

import java.net.URI;
import java.nio.charset.StandardCharsets;

/**
 * Publishes to an external MQTT broker (mosquitto, HiveMQ, ...) over MQTT 5.
 *
 * <p>Reconnection is left to the client library's exponential backoff. Losing
 * the broker mid-race must never take live-mqtt's own timing connection down
 * with it, so every failure here is logged and swallowed.
 */
public class ExternalMqttPublisher implements MqttPublisher {

    private static final Logger log = LoggerFactory.getLogger(ExternalMqttPublisher.class);

    private final MqttProperties props;
    private final Runnable onReconnected;
    private volatile Mqtt5AsyncClient client;
    /**
     * Our own view of connectedness rather than the client's state enum: the
     * connected listener — which is where the full republish happens — runs
     * before the library flips that enum, so gating on it would drop the very
     * burst it triggers.
     */
    private volatile boolean connected;

    /**
     * @param onReconnected run after every successful (re)connect. The broker may
     *                      have been restarted and lost its retained set, so the
     *                      publisher republishes the full state from scratch.
     */
    public ExternalMqttPublisher(MqttProperties props, Runnable onReconnected) {
        this.props = props;
        this.onReconnected = onReconnected;
    }

    @Override
    public synchronized void connect(String willTopic, byte[] willPayload) {
        if (client != null) return;

        URI uri = URI.create(props.getUrl());
        boolean tls = "ssl".equalsIgnoreCase(uri.getScheme()) || "tls".equalsIgnoreCase(uri.getScheme());
        int port = uri.getPort() > 0 ? uri.getPort() : (tls ? 8883 : 1883);
        String host = uri.getHost() != null ? uri.getHost() : "localhost";

        Mqtt5ClientBuilder builder = MqttClient.builder()
                .useMqttVersion5()
                .identifier(props.getClientId())
                .serverHost(host)
                .serverPort(port)
                .automaticReconnectWithDefaultConfig()
                .addConnectedListener(ctx -> {
                    connected = true;
                    log.info("MQTT connected to {}:{}", host, port);
                    try {
                        onReconnected.run();
                    } catch (Exception e) {
                        log.warn("Republishing live state after connect failed", e);
                    }
                })
                .addDisconnectedListener(ctx -> {
                    connected = false;
                    log.warn("MQTT disconnected from {}:{}: {}", host, port,
                            ctx.getCause().getMessage());
                });
        if (tls) {
            builder = builder.sslWithDefaultConfig();
        }

        Mqtt5AsyncClient c = builder.buildAsync();
        var connect = c.connectWith()
                .cleanStart(true)
                .willPublish()
                    .topic(willTopic)
                    .payload(willPayload)
                    .qos(MqttQos.AT_LEAST_ONCE)
                    .retain(true)
                    .applyWillPublish();
        if (!props.getUsername().isBlank()) {
            connect = connect.simpleAuth()
                    .username(props.getUsername())
                    .password(props.getPassword().getBytes(StandardCharsets.UTF_8))
                    .applySimpleAuth();
        }

        this.client = c;
        connect.send().whenComplete((ack, error) -> {
            if (error != null) {
                // Not fatal: automatic reconnect keeps retrying in the background.
                log.warn("Initial MQTT connect to {}:{} failed: {}", host, port, error.toString());
            }
        });
    }

    @Override
    public void publish(String topic, byte[] payload, boolean retained) {
        Mqtt5AsyncClient c = client;
        // Drop rather than queue while offline. The client blocks the calling
        // thread inside send() until the connection is up, and that thread may
        // be the Netty loop carrying the Pirilä timing protocol — a broker that
        // is down or refusing us must never stall the actual competition. The
        // reconnect callback republishes the whole state anyway, so nothing
        // dropped here is lost.
        if (c == null || !connected) return;
        try {
            c.publishWith()
                    .topic(topic)
                    .payload(payload)
                    .qos(MqttQos.AT_LEAST_ONCE)
                    .retain(retained)
                    .send()
                    .exceptionally(e -> {
                        log.warn("MQTT publish to {} failed: {}", topic, e.toString());
                        return null;
                    });
        } catch (Exception e) {
            log.warn("MQTT publish to {} failed: {}", topic, e.toString());
        }
    }

    @Override
    public boolean isConnected() {
        return connected;
    }

    @Override
    public synchronized void disconnect() {
        Mqtt5AsyncClient c = client;
        client = null;
        connected = false;
        if (c == null) return;
        try {
            c.disconnect().get(2, java.util.concurrent.TimeUnit.SECONDS);
        } catch (Exception e) {
            log.debug("MQTT disconnect failed: {}", e.toString());
        }
    }
}
