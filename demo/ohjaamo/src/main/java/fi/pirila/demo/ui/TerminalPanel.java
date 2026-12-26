package fi.pirila.demo.ui;

import com.vaadin.flow.component.AttachEvent;
import com.vaadin.flow.component.DetachEvent;
import com.vaadin.flow.component.UI;
import com.vaadin.flow.component.button.Button;
import com.vaadin.flow.component.button.ButtonVariant;
import com.vaadin.flow.component.html.H3;
import com.vaadin.flow.component.html.Span;
import com.vaadin.flow.component.notification.Notification;
import com.vaadin.flow.component.orderedlayout.FlexComponent;
import com.vaadin.flow.component.orderedlayout.HorizontalLayout;
import com.vaadin.flow.component.orderedlayout.VerticalLayout;
import com.vaadin.flow.dom.Style;
import fi.pirila.demo.Station;

/**
 * The screen of one HkMaali workstation. Everyone sees the same screen; one
 * viewer at a time has the turn and types.
 */
public class TerminalPanel extends VerticalLayout {

    // The terminal sequences the program sent when it started; a fresh browser
    // terminal needs them before the redraw (alternate screen, no autowrap).
    private static final String TERMINAL_MODES = "\u001b[?1049h\u001b[?7l";

    private final Station station;
    private final String viewerName;
    private final XTerm terminal = new XTerm(Station.COLUMNS, Station.ROWS);
    private final TurnButton turnButton = new TurnButton();
    private final Span turnInfo = new Span();
    private Runnable outputRegistration;
    private Runnable turnRegistration;
    private long lastHint;

    public TerminalPanel(Station station, String viewerName) {
        this.station = station;
        this.viewerName = viewerName;
        setPadding(false);
        setSpacing(false);
        setWidth(null);
        add(new Header(), terminal);
        terminal.addDataListener(e -> {
            if (station.hasTurn(this)) {
                station.type(this, e.getData());
            } else if (System.currentTimeMillis() - lastHint > 5000) {
                lastHint = System.currentTimeMillis();
                Notification.show("Ota ensin vuoro, niin näppäimet menevät ohjelmalle.");
            }
        });
    }

    private class Header extends HorizontalLayout {
        Header() {
            setWidthFull();
            setAlignItems(FlexComponent.Alignment.BASELINE);
            H3 title = new H3(station.getName() + " – " + station.getRole());
            title.getStyle().setMargin("0");
            turnInfo.getStyle().setColor("var(--aura-secondary-text-color, gray)");
            add(title, turnButton, turnInfo);
        }
    }

    private class TurnButton extends Button {
        TurnButton() {
            addThemeVariants(ButtonVariant.SMALL);
            addClickListener(e -> {
                if (station.hasTurn(TerminalPanel.this)) {
                    station.releaseTurn(TerminalPanel.this);
                } else {
                    station.takeTurn(TerminalPanel.this, viewerName);
                    terminal.focusTerminal();
                }
            });
        }
    }

    private void updateTurn() {
        boolean mine = station.hasTurn(this);
        turnButton.setText(mine ? "Vapauta vuoro" : "Ota vuoro");
        String holder = station.getTurnName();
        turnInfo.setText(mine ? "Sinulla on vuoro: näppäimet menevät " + station.getName() + ":lle."
                : holder != null ? "Vuoro: " + holder : "Kukaan ei ohjaa.");
        terminal.getStyle().setOutline(mine ? "2px solid var(--aura-accent-color, #2a6)" : "none");
        // Grey unless the keys go here (tp-xterm.js: turn and keyboard focus).
        terminal.getElement().setAttribute("turn", mine);
    }

    @Override
    protected void onAttach(AttachEvent attachEvent) {
        UI ui = attachEvent.getUI();
        outputRegistration = station.addListener(chunk -> ui.access(() -> terminal.write(chunk)));
        turnRegistration = station.addTurnListener(() -> ui.access(this::updateTurn));
        terminal.reset();
        terminal.write(TERMINAL_MODES);
        station.redraw();
        updateTurn();
    }

    @Override
    protected void onDetach(DetachEvent detachEvent) {
        outputRegistration.run();
        turnRegistration.run();
        station.releaseTurn(this);
    }

    public Style terminalStyle() {
        return terminal.getStyle();
    }
}
