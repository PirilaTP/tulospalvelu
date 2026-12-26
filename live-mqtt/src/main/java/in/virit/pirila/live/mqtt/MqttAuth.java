package in.virit.pirila.live.mqtt;

import io.moquette.broker.security.IAuthenticator;
import io.moquette.broker.security.IAuthorizatorPolicy;
import io.moquette.broker.subscriptions.Topic;
import org.slf4j.Logger;
import org.slf4j.LoggerFactory;

import java.nio.charset.StandardCharsets;
import java.security.MessageDigest;

/**
 * What {@code mqtt/acl} does for mosquitto, done in code for the embedded
 * broker: the live feed is read-only <em>by contract</em>, and this is what
 * enforces it.
 *
 * <p>No connected client may publish anything, ever. live-mqtt's own messages
 * don't go through here — {@code Server.internalPublish} injects them below the
 * network layer — so denying every client write costs us nothing and closes the
 * hole completely.
 */
class MqttAuth implements IAuthenticator, IAuthorizatorPolicy {

    private static final Logger log = LoggerFactory.getLogger(MqttAuth.class);

    private final String username;
    private final byte[] password;
    private final String topicRoot;

    MqttAuth(MqttProperties props) {
        this.username = props.getUsername();
        this.password = props.getPassword().getBytes(StandardCharsets.UTF_8);
        this.topicRoot = props.getTopicPrefix();
    }

    @Override
    public boolean checkValid(String clientId, String username, byte[] password) {
        if (this.username.isBlank()) {
            log.debug("Rejecting login for {}: no account configured", clientId);
            return false;   // credentials offered but none configured
        }
        boolean ok = this.username.equals(username)
                && password != null
                && MessageDigest.isEqual(this.password, password);
        if (!ok) log.warn("Rejected MQTT login for client {} (user '{}')", clientId, username);
        return ok;
    }

    /** Consumers never write. Rejecting the whole tree is the point of the API. */
    @Override
    public boolean canWrite(Topic topic, String user, String client) {
        log.warn("Refused publish to {} from client {} — the live API is read-only", topic, client);
        return false;
    }

    /** Reading is open, but only within this event's subtree. */
    @Override
    public boolean canRead(Topic topic, String user, String client) {
        return topic.headToken().toString().equals(rootLevel());
    }

    /**
     * First level of the topic prefix. The prefix may itself contain slashes
     * ({@code tp/it123} in tests), and Moquette matches level by level.
     */
    private String rootLevel() {
        int slash = topicRoot.indexOf('/');
        return slash < 0 ? topicRoot : topicRoot.substring(0, slash);
    }
}
