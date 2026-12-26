package in.virit.pirila.live.mqtt;

import jakarta.annotation.PreDestroy;
import org.springframework.boot.autoconfigure.condition.ConditionalOnProperty;
import org.springframework.boot.context.properties.EnableConfigurationProperties;
import org.springframework.stereotype.Component;

import java.util.List;
import java.util.concurrent.CopyOnWriteArrayList;

/**
 * The one MQTT connection (or embedded broker) of this program, shared by the
 * feeds that publish to it: the individual-competition feed (LiveMqttPublisher)
 * and the relay feed (RelayMqttPublisher). Only one of them is active for a
 * competition, but both are beans, and an embedded broker must start only once.
 */
@Component
@ConditionalOnProperty(prefix = "tulospalvelu.mqtt", name = "enabled", havingValue = "true")
@EnableConfigurationProperties(MqttProperties.class)
public class MqttConnection {

    private final MqttProperties props;
    private final List<Runnable> reconnectListeners = new CopyOnWriteArrayList<>();
    private MqttPublisher publisher;
    private boolean connected;

    public MqttConnection(MqttProperties props) {
        this.props = props;
    }

    public MqttProperties properties() {
        return props;
    }

    public synchronized MqttPublisher publisher() {
        if (publisher == null) {
            publisher = props.isEmbedded()
                    ? new EmbeddedMqttPublisher(props)
                    : new ExternalMqttPublisher(props, () -> reconnectListeners.forEach(Runnable::run));
        }
        return publisher;
    }

    /** Runs when an external broker connection comes back: the feed republishes its state. */
    public void addReconnectListener(Runnable listener) {
        reconnectListeners.add(listener);
    }

    /** Connects with the last will, once; the topic tree is known only when a feed starts. */
    public synchronized void connectOnce(String willTopic, byte[] willPayload) {
        if (!connected) {
            publisher().connect(willTopic, willPayload);
            connected = true;
        }
    }

    public String describe() {
        return props.isEmbedded() ? "embedded on port " + props.getPort() : props.getUrl();
    }

    @PreDestroy
    synchronized void stop() {
        if (publisher != null && connected) {
            publisher.disconnect();
        }
    }
}
