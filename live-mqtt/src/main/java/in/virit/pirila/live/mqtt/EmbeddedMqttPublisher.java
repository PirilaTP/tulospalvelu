package in.virit.pirila.live.mqtt;

import io.moquette.broker.Server;
import io.moquette.broker.config.IConfig;
import io.moquette.broker.config.MemoryConfig;
import io.netty.buffer.Unpooled;
import io.netty.handler.codec.mqtt.MqttMessageBuilders;
import io.netty.handler.codec.mqtt.MqttPublishMessage;
import io.netty.handler.codec.mqtt.MqttQoS;
import org.slf4j.Logger;
import org.slf4j.LoggerFactory;

import java.util.Properties;

/**
 * Runs the broker inside live-mqtt, so an event needs one process instead of two.
 *
 * <p>Messages are injected with {@link Server#internalPublish}, below the
 * network layer — there is no client connection to ourselves, and consequently
 * no need for credentials on the publishing side.
 *
 * <p>Three differences from {@link ExternalMqttPublisher} worth knowing:
 * <ul>
 *   <li><b>MQTT 3.1.1 only.</b> Moquette 0.17 answers an MQTT 5 CONNECT with a
 *       CONNACK that v5 clients reject ("wrong reason code"), so a consumer
 *       written against MQTT 5 cannot connect at all. Browser clients are fine —
 *       mqtt.js speaks 3.1.1 by default — but this is the reason to prefer an
 *       external broker when consumers are out of your control.</li>
 *   <li><b>No last will.</b> There is no connection to lose, so the online flag
 *       is only cleared on orderly shutdown. In practice this loses nothing:
 *       the broker dies <em>with</em> live-mqtt, so a crash drops every
 *       subscriber's connection outright — a louder signal than a will message.</li>
 *   <li><b>Retained state is in memory.</b> Persistence is off, so restarting
 *       live-mqtt starts the broker empty. Also fine: the model is rebuilt from
 *       KILP.DAT and republished during the same startup.</li>
 * </ul>
 */
public class EmbeddedMqttPublisher implements MqttPublisher {

    private static final Logger log = LoggerFactory.getLogger(EmbeddedMqttPublisher.class);
    /** Client id attributed to our own injected messages. */
    private static final String INTERNAL_CLIENT_ID = "tulospalvelu-live-mqtt";

    private final MqttProperties props;
    private final Server broker = new Server();
    private volatile boolean running;

    public EmbeddedMqttPublisher(MqttProperties props) {
        this.props = props;
    }

    @Override
    public synchronized void connect(String willTopic, byte[] willPayload) {
        if (running) return;

        Properties p = new Properties();
        p.setProperty(IConfig.HOST_PROPERTY_NAME, props.getBindAddress());
        p.setProperty(IConfig.PORT_PROPERTY_NAME, String.valueOf(props.getPort()));
        p.setProperty(IConfig.WEB_SOCKET_PORT_PROPERTY_NAME, String.valueOf(props.getWsPort()));
        p.setProperty(IConfig.WEB_SOCKET_PATH_PROPERTY_NAME, props.getWsPath());
        p.setProperty(IConfig.ALLOW_ANONYMOUS_PROPERTY_NAME,
                String.valueOf(props.isAllowAnonymous()));
        // Nothing here outlives the competition, and a stray broker data file in
        // the competition directory would only confuse.
        p.setProperty(IConfig.PERSISTENCE_ENABLED_PROPERTY_NAME, "false");
        p.setProperty(IConfig.ENABLE_TELEMETRY_NAME, "false");

        MqttAuth auth = new MqttAuth(props);
        try {
            broker.startServer(new MemoryConfig(p), null, null, auth, auth);
        } catch (Exception e) {
            // Same contract as the external publisher: the live feed must never
            // take the competition down with it. Most likely cause is a port
            // already in use.
            log.error("Embedded MQTT broker failed to start on {}:{} (ws {}): {}",
                    props.getBindAddress(), props.getPort(), props.getWsPort(), e.toString());
            return;
        }
        running = true;
        log.info("Embedded MQTT broker listening on {}:{} (WebSocket {}{}), anonymous {}",
                props.getBindAddress(), props.getPort(), props.getWsPort(), props.getWsPath(),
                props.isAllowAnonymous() ? "allowed" : "denied");
    }

    @Override
    public void publish(String topic, byte[] payload, boolean retained) {
        if (!running) return;
        try {
            MqttPublishMessage msg = MqttMessageBuilders.publish()
                    .topicName(topic)
                    .retained(retained)
                    .qos(MqttQoS.AT_LEAST_ONCE)
                    .payload(Unpooled.copiedBuffer(payload))
                    .build();
            broker.internalPublish(msg, INTERNAL_CLIENT_ID);
        } catch (Exception e) {
            log.warn("Embedded publish to {} failed: {}", topic, e.toString());
        }
    }

    @Override
    public boolean isConnected() {
        return running;
    }

    @Override
    public synchronized void disconnect() {
        if (!running) return;
        running = false;
        try {
            broker.stopServer();
            log.info("Embedded MQTT broker stopped");
        } catch (Exception e) {
            log.debug("Embedded broker shutdown failed: {}", e.toString());
        }
    }
}
