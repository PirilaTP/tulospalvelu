package in.virit.pirila;

import org.springframework.boot.SpringApplication;
import org.springframework.boot.autoconfigure.SpringBootApplication;

/**
 * The live results feed over MQTT as its own process: joins the competition
 * network as a workstation (pirila-station) and publishes to MQTT
 * (MQTT-API.md). No web server.
 */
@SpringBootApplication
public class LiveMqttApplication {

    public static void main(String[] args) {
        SpringApplication.run(LiveMqttApplication.class, args);
    }
}
