package fi.pirila.demo.ui;

import com.vaadin.flow.component.AttachEvent;
import com.vaadin.flow.component.UI;
import com.vaadin.flow.component.button.Button;
import com.vaadin.flow.component.button.ButtonVariant;
import com.vaadin.flow.component.confirmdialog.ConfirmDialog;
import com.vaadin.flow.component.html.Anchor;
import com.vaadin.flow.component.html.AnchorTarget;
import com.vaadin.flow.component.html.H1;
import com.vaadin.flow.component.html.Paragraph;
import com.vaadin.flow.component.html.Span;
import com.vaadin.flow.component.notification.Notification;
import com.vaadin.flow.component.orderedlayout.FlexLayout;
import com.vaadin.flow.component.orderedlayout.HorizontalLayout;
import com.vaadin.flow.component.orderedlayout.VerticalLayout;
import com.vaadin.flow.router.PageTitle;
import com.vaadin.flow.router.Route;
import com.vaadin.flow.dom.Style;
import fi.pirila.demo.DemoNetwork;
import fi.pirila.demo.Station;

import java.io.IOException;
import java.util.concurrent.atomic.AtomicInteger;

@Route("")
@PageTitle("Tulospalvelun demo")
public class MainView extends VerticalLayout {

    private static final AtomicInteger VISITORS = new AtomicInteger();
    private static final String MQTT_DOC =
            "https://github.com/PirilaTP/tulospalvelu/blob/java-comm/webadmin/MQTT-API.md";

    private final DemoNetwork network;
    private final String viewerName = "Kävijä " + VISITORS.incrementAndGet();
    private final StatusRow status;
    private final Anchor announcer = new Anchor("#", "Kuuluttajan näkymä (MQTT)");
    private final Span brokerUrl = new Span();

    public MainView(DemoNetwork network) {
        this.network = network;
        this.status = new StatusRow();
        add(new H1("Pekka Pirilän tulospalvelu – demo"),
                new Paragraph("Yksi kisaverkko tässä palvelimessa: kaksi HkMaali-työasemaa "
                        + "(Linux-versio) ja webadmin, jotka vaihtavat tietoja UDP:llä kuten "
                        + "kisatoimiston koneet. Aineistona on kevään 2025 suunnistuskilpailu ennen "
                        + "lähtöä (1 493 kilpailijaa, nimet ja numerot vaihdettu). Kaikki kävijät "
                        + "näkevät samat ruudut; ota vuoro, kun haluat näppäillä. Nollaa kisa, jos "
                        + "jokin menee sekaisin."),
                new Links(), status, new Terminals());
    }

    private class Links extends HorizontalLayout {
        Links() {
            setWrap(true);
            Anchor webadmin = new Anchor("/webadmin/", "Webadmin");
            webadmin.setTarget(AnchorTarget.BLANK);
            announcer.setTarget(AnchorTarget.BLANK);
            Anchor doc = new Anchor(MQTT_DOC, "MQTT-rajapinnan kuvaus");
            doc.setTarget(AnchorTarget.BLANK);
            add(webadmin, announcer, doc, brokerUrl);
        }
    }

    private class StatusRow extends HorizontalLayout {
        private final Span stations = new Span();
        private final Span webadmin = new Span();
        private final Span broker = new Span();

        StatusRow() {
            setWrap(true);
            setAlignItems(Alignment.CENTER);
            Button restartWebadmin = new Button("Käynnistä webadmin uudelleen", e -> run(network::restartWebadmin));
            restartWebadmin.addThemeVariants(ButtonVariant.SMALL);
            Button reset = new Button("Nollaa kisa", e -> new ResetDialog().open());
            reset.addThemeVariants(ButtonVariant.SMALL, ButtonVariant.ERROR);
            add(stations, webadmin, broker, restartWebadmin, reset);
            for (Station s : network.getStations()) {
                Button b = new Button("Käynnistä " + s.getName() + " uudelleen", e -> run(() -> network.restart(s)));
                b.addThemeVariants(ButtonVariant.SMALL);
                add(b);
            }
        }

        void refresh() {
            stations.removeAll();
            for (Station s : network.getStations()) {
                stations.add(new StatusBadge(s.getName(), s.isRunning()));
            }
            webadmin.removeAll();
            webadmin.add(new StatusBadge("Webadmin", network.isWebadminRunning()));
            broker.removeAll();
            broker.add(new StatusBadge("MQTT", network.isBrokerRunning()));
        }
    }

    /** A name with a green "käynnissä" or red "pysähtynyt" mark. */
    private static class StatusBadge extends Span {
        StatusBadge(String name, boolean running) {
            super((running ? "● " : "○ ") + name + (running ? " käynnissä" : " pysähtynyt"));
            getStyle().setColor(running ? "#1a7f37" : "#c62828");
            getStyle().setMarginRight("0.75em");
            getStyle().setFontWeight(Style.FontWeight.BOLD);
        }
    }

    private class ResetDialog extends ConfirmDialog {
        ResetDialog() {
            setHeader("Nollataanko kisa?");
            setText("Kaikkien asemien tiedot palautetaan alkutilaan ja ohjelmat käynnistetään "
                    + "uudelleen. Muutokset häviävät kaikilta kävijöiltä.");
            setCancelable(true);
            setConfirmText("Nollaa");
            setConfirmButtonTheme("error primary");
            addConfirmListener(e -> run(network::reset));
        }
    }

    private class Terminals extends FlexLayout {
        Terminals() {
            setFlexWrap(FlexWrap.WRAP);
            getStyle().setGap("var(--aura-space-l, 1.5rem)");
            for (Station s : network.getStations()) {
                add(new TerminalPanel(s, viewerName));
            }
        }
    }

    private interface Action {
        void run() throws IOException;
    }

    private void run(Action action) {
        try {
            action.run();
            Notification.show("Tehty.");
        } catch (IOException e) {
            Notification.show("Epäonnistui: " + e.getMessage());
        }
        status.refresh();
    }

    @Override
    protected void onAttach(AttachEvent attachEvent) {
        UI ui = attachEvent.getUI();
        status.refresh();
        ui.setPollInterval(5000);
        ui.addPollListener(e -> status.refresh());
        // The announcer finds the broker from ?broker=; behind Caddy it is the
        // MQTT WebSocket at /mqtt on this same address.
        ui.getPage().fetchCurrentURL(url -> {
            String ws = ("https".equals(url.getProtocol()) ? "wss" : "ws") + "://" + url.getAuthority() + "/mqtt";
            if (!network.getMqttWsToken().isBlank()) {
                ws += "?t=" + network.getMqttWsToken();
            }
            // index.html explicitly: the bare directory path goes to the Vaadin router.
            announcer.setHref("/webadmin/announcer/index.html?broker="
                    + java.net.URLEncoder.encode(ws, java.nio.charset.StandardCharsets.UTF_8));
            brokerUrl.setText("MQTT WebSocket: " + ws + " (aiheet tp/#)");
        });
    }
}
