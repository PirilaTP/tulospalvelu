package fi.pirila.demo;

import com.vaadin.flow.component.dependency.StyleSheet;
import com.vaadin.flow.component.page.AppShellConfigurator;
import com.vaadin.flow.component.page.Push;
import com.vaadin.flow.shared.ui.Transport;
import com.vaadin.flow.theme.aura.Aura;
import org.springframework.boot.SpringApplication;
import org.springframework.boot.autoconfigure.SpringBootApplication;

/**
 * The control application of the demo container: one competition network of two
 * HkMaali workstations and webadmin on this machine, shown in the browser.
 */
@SpringBootApplication
@StyleSheet(Aura.STYLESHEET)
// Keys travel over the same WebSocket as the screen updates, not as one HTTP
// request per key.
@Push(transport = Transport.WEBSOCKET)
public class OhjaamoApplication implements AppShellConfigurator {

    public static void main(String[] args) {
        SpringApplication.run(OhjaamoApplication.class, args);
    }
}
