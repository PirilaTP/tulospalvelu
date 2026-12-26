package in.virit.pirila.views;

import com.vaadin.flow.component.AttachEvent;
import com.vaadin.flow.component.html.Div;
import com.vaadin.flow.component.html.Span;
import com.vaadin.flow.dom.Style;
import in.virit.pirila.service.TulospalveluService;

/**
 * The competition this webadmin is working on, at the bottom of the drawer
 * above the connection status: its name, and whether it is a relay or an
 * individual competition (the menu offers different views for each).
 */
public class CompetitionInfo extends Div {

    private final TulospalveluService tulospalvelu;
    private final Span name = new Span();
    private final Span kind = new Span();

    public CompetitionInfo(TulospalveluService tulospalvelu) {
        this.tulospalvelu = tulospalvelu;
        getStyle().setPadding("0.5em 0").setFontSize("var(--lumo-font-size-s, 0.875rem)");
        name.getStyle().setFontWeight(Style.FontWeight.BOLD).setDisplay(Style.Display.BLOCK);
        kind.getStyle().setDisplay(Style.Display.INLINE_BLOCK).setMarginTop("0.25em")
                .setPadding("0.1em 0.6em").setBorderRadius("1em").setColor("white")
                .setFontSize("0.85em");
        add(name, kind);
        refresh();
    }

    @Override
    protected void onAttach(AttachEvent attachEvent) {
        super.onAttach(attachEvent);
        refresh();
        // The connection indicator next to this sets the poll interval.
        attachEvent.getUI().addPollListener(e -> refresh());
    }

    private void refresh() {
        boolean started = tulospalvelu.isStarted();
        setVisible(started);
        if (!started) {
            return;
        }
        boolean relay = tulospalvelu.isRelay();
        String eventName = tulospalvelu.getEventName();
        name.setText(eventName.isBlank() ? "(nimetön kilpailu)" : eventName);
        kind.setText(relay ? "Viesti" : "Henkilökohtainen kilpailu");
        kind.getStyle().setBackgroundColor(relay ? "#7b3fb5" : "#1f6fb2");
    }
}
