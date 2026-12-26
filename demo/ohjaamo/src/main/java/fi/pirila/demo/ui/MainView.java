package fi.pirila.demo.ui;

import com.vaadin.flow.component.AttachEvent;
import com.vaadin.flow.component.UI;
import com.vaadin.flow.component.button.Button;
import com.vaadin.flow.component.button.ButtonVariant;
import com.vaadin.flow.component.dialog.Dialog;
import com.vaadin.flow.component.checkbox.Checkbox;
import com.vaadin.flow.component.select.Select;
import com.vaadin.flow.component.radiobutton.RadioButtonGroup;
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
import fi.pirila.demo.DemoMode;
import fi.pirila.demo.DemoNetwork;
import fi.pirila.demo.Simulator;
import fi.pirila.demo.Station;
import com.vaadin.flow.component.html.Div;

import java.io.IOException;
import java.util.concurrent.atomic.AtomicInteger;

@Route("")
@PageTitle("Tulospalvelun demo")
public class MainView extends VerticalLayout {

    private static final AtomicInteger VISITORS = new AtomicInteger();
    private static final String MQTT_DOC =
            "https://github.com/PirilaTP/tulospalvelu/blob/java-comm/live-mqtt/MQTT-API.md";

    private final DemoNetwork network;
    private final String viewerName = "Kävijä " + VISITORS.incrementAndGet();
    private final StatusRow status;
    private final SimulationPanel simulation;
    private final Anchor announcer = new Anchor("#", "Kuuluttajan näkymä (MQTT)");
    private final Span brokerUrl = new Span();

    public MainView(DemoNetwork network) {
        this.network = network;
        this.status = new StatusRow();
        this.simulation = new SimulationPanel();
        boolean relay = network.getMode() == DemoMode.RELAY;
        Paragraph about = new Paragraph("Yksi kisaverkko tässä palvelimessa: kaksi "
                        + (relay ? "ViestiMaali" : "HkMaali") + "-työasemaa "
                        + "(Linux-versio), webadmin, MQTT-syötteen julkaiseva live-mqtt ja simulaattori, "
                        + "jotka vaihtavat tietoja UDP:llä kuten kisatoimiston koneet. Aineistona on "
                        + (relay ? "SM-viesti 2026 (653 joukkuetta, 3 osuutta, nimet ja kortit vaihdettu)."
                                 : "kevään 2025 suunnistuskilpailu (1 493 kilpailijaa, nimet ja numerot vaihdettu).")
                        + " Kaikki kävijät näkevät samat ruudut; ota vuoro, kun haluat näppäillä. "
                        + "Nollaa kisa, jos jokin menee sekaisin; nollauksessa voi vaihtaa "
                        + "henkilökohtaisen kisan ja viestin välillä.");
        setSpacing(false);
        add(new Header(), new Terminals(), simulation, about, brokerUrl);
    }

    /** Title, links and status on one row, so that the terminals fit below. */
    private class Header extends HorizontalLayout {
        Header() {
            setWidthFull();
            setWrap(true);
            setAlignItems(Alignment.BASELINE);
            H1 title = new H1("Tulospalvelun demo");
            title.getStyle().setFontSize("1.3rem").setMargin("0");
            add(title, new Competition(), new Links(), status);
        }
    }

    /** Which competition is running: its name, and individual or relay. */
    private class Competition extends Span {
        Competition() {
            boolean relay = network.getMode() == DemoMode.RELAY;
            Span name = new Span(network.getEventName());
            name.getStyle().setFontWeight(Style.FontWeight.BOLD);
            Span kind = new Span(relay ? "viesti" : "henkilökohtainen kilpailu");
            kind.getStyle().setPadding("0.1em 0.6em").setMarginLeft("0.5em").setBorderRadius("1em")
                    .setFontSize("0.85em").setColor("white")
                    .setBackgroundColor(relay ? "#7b3fb5" : "#1f6fb2");
            add(name, kind);
        }
    }

    private class Links extends HorizontalLayout {
        Links() {
            setWrap(true);
            Anchor webadmin = new Anchor("/webadmin/", "Webadmin");
            webadmin.setTarget(AnchorTarget.BLANK);
            announcer.setTarget(AnchorTarget.BLANK);
            Anchor doc = new Anchor(MQTT_DOC, "MQTT-rajapinnan kuvaus");
            doc.setTarget(AnchorTarget.BLANK);
            add(webadmin, announcer, doc);
        }
    }

    private class StatusRow extends HorizontalLayout {
        private final Span stations = new Span();
        private final Span webadmin = new Span();
        private final Span broker = new Span();
        private final Span feed = new Span();

        StatusRow() {
            setWrap(true);
            setAlignItems(Alignment.CENTER);
            Button restartWebadmin = new Button("Käynnistä webadmin uudelleen", e -> run(network::restartWebadmin));
            restartWebadmin.addThemeVariants(ButtonVariant.SMALL);
            Button restartFeed = new Button("Käynnistä live-mqtt uudelleen", e -> run(network::restartLiveMqtt));
            restartFeed.addThemeVariants(ButtonVariant.SMALL);
            Button reset = new Button("Nollaa kisa", e -> new ResetDialog().open());
            reset.addThemeVariants(ButtonVariant.SMALL, ButtonVariant.ERROR);
            add(stations, webadmin, feed, broker, restartWebadmin, restartFeed, reset);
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
            feed.removeAll();
            feed.add(new StatusBadge("live-mqtt", network.isLiveMqttRunning()));
            broker.removeAll();
            broker.add(new StatusBadge("MQTT-välittäjä", network.isBrokerRunning()));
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

    /** Reset: fresh data, with the start times moved to the present. */
    private class ResetDialog extends Dialog {
        private final RadioButtonGroup<DemoMode> mode = new RadioButtonGroup<>("Kilpailu");
        private final RadioButtonGroup<Integer> firstStart = new RadioButtonGroup<>("Ensimmäinen lähtö");
        private final RadioButtonGroup<Integer> compress = new RadioButtonGroup<>("Lähtövälit");
        private final Checkbox prefill = new Checkbox("Kelaa nykyhetkeen: kirjoita valmiiksi väliajat, "
                + "maaliajat ja tilat, jotka simuloidut juoksijat olisivat jo tehneet", true);
        private final Checkbox simulate = new Checkbox("Käynnistä simulointi (tapahtuma 5 s välein)", true);

        ResetDialog() {
            setHeaderTitle("Nollaa kisa");
            mode.setItems(DemoMode.values());
            mode.setItemLabelGenerator(DemoMode::label);
            mode.setValue(network.getMode());
            firstStart.setItems(5, -20, -60);
            firstStart.setItemLabelGenerator(m -> m > 0 ? m + " min päästä" : "alkoi " + -m + " min sitten");
            firstStart.setValue(-60);
            compress.setItems(1, 2, 4);
            compress.setItemLabelGenerator(c -> c == 1 ? "kuten kisassa" : c + " kertaa tiheämmin");
            compress.setValue(4);
            add(new Paragraph("Kaikkien asemien tiedot palautetaan alkutilaan, lähtöajat siirretään "
                    + "tähän päivään ja ohjelmat käynnistetään uudelleen. Muutokset häviävät "
                    + "kaikilta kävijöiltä. Viestissä siirretään sarjojen lähtöajat (osuudet "
                    + "kestävät silti oikean ajan)."), mode, firstStart, compress, prefill, simulate);
            Button reset = new Button("Nollaa", e -> {
                close();
                run(() -> {
                    DemoMode before = network.getMode();
                    network.reset(mode.getValue(), firstStart.getValue(), compress.getValue(), prefill.getValue());
                    if (simulate.getValue()) {
                        network.getSimulator().start(5);
                    }
                    if (before != network.getMode()) {
                        // Texts and the simulator of the other competition.
                        UI.getCurrent().getPage().reload();
                    }
                });
            });
            reset.addThemeVariants(ButtonVariant.PRIMARY, ButtonVariant.ERROR);
            getFooter().add(new Button("Peruuta", e -> close()), reset);
        }
    }

    /** Start and stop of the simulated runners, and what they have done lately. */
    private class SimulationPanel extends VerticalLayout {
        private final Button toggle = new Button();
        private final Select<Integer> pace = new Select<>();
        private final Span progress = new Span();
        private final Div events = new Div();

        SimulationPanel() {
            setPadding(false);
            setSpacing(false);
            toggle.addThemeVariants(ButtonVariant.SMALL);
            toggle.addClickListener(e -> {
                Simulator simulator = network.getSimulator();
                if (simulator.isRunning()) {
                    simulator.stop();
                } else {
                    run(() -> simulator.start(pace.getValue()));
                }
                refresh();
            });
            pace.setItems(2, 5, 10, 0);
            pace.setItemLabelGenerator(p -> p == 0 ? "lähtöaikojen mukaan" : "tapahtuma " + p + " s välein");
            pace.setValue(5);
            events.getStyle().set("font-family", "ui-monospace, monospace");
            events.getStyle().setFontSize("0.8rem").setWhiteSpace(Style.WhiteSpace.PRE_LINE);
            HorizontalLayout row = new HorizontalLayout(new Span("Kilpailun simulointi:"), toggle, pace, progress);
            row.setAlignItems(Alignment.CENTER);
            add(row, new Paragraph(network.getMode() == DemoMode.RELAY
                    ? "Simuloidut joukkueet (asema SI, yhteydessä MA:han) lähettävät osuus kerrallaan "
                    + "väliajat ja vaihdon (viimeisellä osuudella maalin) aikajärjestyksessä; muutama "
                    + "joukkue ei lähde, juoksija keskeyttää tai joukkue hylätään. Ajat, jotka joku "
                    + "on jo kirjannut, ohitetaan."
                    : "Simuloidut juoksijat (asema SI, yhteydessä MA:han) lähettävät "
                    + "väliajat, maaliajan ja leimantarkastuksen tuloksen aikajärjestyksessä; muutama "
                    + "ei lähde, keskeyttää tai hylätään. Kilpailijat, joille joku on jo kirjannut "
                    + "tuloksen tai tilan, ohitetaan."), events);
        }

        void refresh() {
            Simulator simulator = network.getSimulator();
            toggle.setText(simulator.isRunning() ? "Pysäytä" : "Käynnistä");
            pace.setEnabled(!simulator.isRunning());
            progress.setText(simulator.progress());
            events.setText(String.join("\n", simulator.getRecent()));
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
        simulation.refresh();
        ui.setPollInterval(5000);
        ui.addPollListener(e -> status.refresh());
        for (Simulator s : network.getSimulators()) {
            Runnable registration = s.addListener(() -> ui.access(simulation::refresh));
            addDetachListener(e -> registration.run());
        }
        // The announcer finds the broker from ?broker=; behind Caddy it is the
        // MQTT WebSocket at /mqtt on this same address.
        ui.getPage().fetchCurrentURL(url -> {
            String ws = ("https".equals(url.getProtocol()) ? "wss" : "ws") + "://" + url.getAuthority() + "/mqtt";
            // index.html explicitly: the bare directory path goes to the Vaadin router.
            announcer.setHref("/announcer/index.html?broker="
                    + java.net.URLEncoder.encode(ws, java.nio.charset.StandardCharsets.UTF_8));
            brokerUrl.setText("MQTT WebSocket: " + ws + " (aiheet tp/#)");
        });
    }
}
