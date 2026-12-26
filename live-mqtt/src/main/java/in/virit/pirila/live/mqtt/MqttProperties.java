package in.virit.pirila.live.mqtt;

import org.springframework.boot.context.properties.ConfigurationProperties;

/**
 * Settings for the read-only MQTT live feed.
 *
 * <p>Disabled by default, matching how the write REST API stays off until an
 * api key is configured: starting live-mqtt should not begin talking to a broker
 * nobody asked for.
 */
@ConfigurationProperties(prefix = "tulospalvelu.mqtt")
public class MqttProperties {

    /** Master switch. Nothing is published and no connection is made when false. */
    private boolean enabled = false;

    /**
     * Run the broker inside live-mqtt instead of connecting to an external one,
     * so a competition centre laptop needs only the one process.
     */
    private boolean embedded = false;

    /** External mode only. Broker URL: {@code tcp://host:port} or {@code ssl://host:port}. */
    private String url = "tcp://localhost:1883";

    /**
     * External mode: the account live-mqtt publishes with.
     * Embedded mode: the account consumers may log in with — same credential,
     * one side of the connection each. Blank means no account.
     */
    private String username = "";

    private String password = "";

    // --- Embedded broker ---------------------------------------------------

    /** Address the embedded broker binds to. */
    private String bindAddress = "0.0.0.0";

    /** Plain MQTT port of the embedded broker. */
    private int port = 1883;

    /** WebSocket port of the embedded broker. Browsers cannot use the plain port. */
    private int wsPort = 8083;

    /**
     * WebSocket path. Moquette matches this exactly, unlike mosquitto which
     * accepts any path — so the default is "/", what mqtt.js sends when the
     * URL has no path. That keeps one broker URL working against both.
     */
    private String wsPath = "/";

    /** Whether consumers may connect to the embedded broker without credentials. */
    private boolean allowAnonymous = true;

    /** MQTT client identifier of this live-mqtt instance. */
    private String clientId = "tulospalvelu-live-mqtt";

    /** First level of the topic tree. */
    private String topicPrefix = "tp";

    /**
     * How long to gather competitor state changes before publishing them.
     * One finish re-ranks everyone slower in the class, so a short window
     * collapses that burst into one message per competitor.
     */
    private long stateFlushMillis = 200;

    public boolean isEnabled() { return enabled; }
    public void setEnabled(boolean enabled) { this.enabled = enabled; }

    public boolean isEmbedded() { return embedded; }
    public void setEmbedded(boolean embedded) { this.embedded = embedded; }

    public String getBindAddress() { return bindAddress; }
    public void setBindAddress(String bindAddress) { this.bindAddress = bindAddress; }

    public int getPort() { return port; }
    public void setPort(int port) { this.port = port; }

    public int getWsPort() { return wsPort; }
    public void setWsPort(int wsPort) { this.wsPort = wsPort; }

    public String getWsPath() { return wsPath; }
    public void setWsPath(String wsPath) { this.wsPath = wsPath; }

    public boolean isAllowAnonymous() { return allowAnonymous; }
    public void setAllowAnonymous(boolean allowAnonymous) { this.allowAnonymous = allowAnonymous; }

    public String getUrl() { return url; }
    public void setUrl(String url) { this.url = url; }

    public String getUsername() { return username; }
    public void setUsername(String username) { this.username = username; }

    public String getPassword() { return password; }
    public void setPassword(String password) { this.password = password; }

    public String getClientId() { return clientId; }
    public void setClientId(String clientId) { this.clientId = clientId; }

    public String getTopicPrefix() { return topicPrefix; }
    public void setTopicPrefix(String topicPrefix) { this.topicPrefix = topicPrefix; }

    public long getStateFlushMillis() { return stateFlushMillis; }
    public void setStateFlushMillis(long stateFlushMillis) { this.stateFlushMillis = stateFlushMillis; }
}
