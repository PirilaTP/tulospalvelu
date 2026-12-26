package in.virit.pirila.views;

import com.vaadin.flow.component.AttachEvent;
import com.vaadin.flow.component.grid.ColumnTextAlign;
import com.vaadin.flow.component.grid.Grid;
import com.vaadin.flow.component.html.Div;
import com.vaadin.flow.component.html.Span;
import com.vaadin.flow.component.icon.VaadinIcon;
import com.vaadin.flow.component.orderedlayout.FlexLayout;
import com.vaadin.flow.component.orderedlayout.VerticalLayout;
import com.vaadin.flow.dom.Style;
import com.vaadin.flow.router.PageTitle;
import com.vaadin.flow.router.Route;
import in.virit.pirila.service.CompetitionSummary;
import in.virit.pirila.service.CompetitionSummary.Counts;
import in.virit.pirila.service.TulospalveluService;
import org.vaadin.firitin.appframework.MenuItem;

import java.io.IOException;
import java.util.ArrayList;
import java.util.List;
import java.util.function.ToIntFunction;

/**
 * Where the competition is, at a glance (e.g. for the info desk): how many
 * have finished, are on the course, have not started, did not start or finish
 * or were disqualified, and how many results are still open; for the whole
 * event and by class. Competitors, or teams in a relay. Refreshed every few
 * seconds.
 */
@Route(value = "yleistilanne", layout = TopLayout.class)
@MenuItem(title = "Yleistilanne", icon = VaadinIcon.DASHBOARD)
@PageTitle("Yleistilanne")
public class SummaryView extends VerticalLayout {

    private final TulospalveluService tulospalvelu;
    private final Figures figures = new Figures();
    private final SummaryGrid grid = new SummaryGrid();

    public SummaryView(TulospalveluService tulospalvelu) {
        this.tulospalvelu = tulospalvelu;
        setSizeFull();
        add(figures, grid);
    }

    @Override
    protected void onAttach(AttachEvent attachEvent) {
        super.onAttach(attachEvent);
        refresh();
        // ConnectionStatusIndicator in the drawer polls every 3 s.
        attachEvent.getUI().addPollListener(e -> refresh());
    }

    private void refresh() {
        if (!tulospalvelu.isStarted()) {
            return;
        }
        try {
            CompetitionSummary.Summary s = CompetitionSummary.of(tulospalvelu);
            figures.show(s);
            grid.show(s);
        } catch (IOException e) {
            figures.removeAll();
            figures.add(new Span("Tilannetta ei voitu lukea: " + e.getMessage()));
        }
    }

    /** The headline numbers, large. */
    private static class Figures extends FlexLayout {
        Figures() {
            setFlexWrap(FlexWrap.WRAP);
            getStyle().setGap("1rem");
        }

        void show(CompetitionSummary.Summary s) {
            removeAll();
            Counts t = s.total();
            add(new Figure(s.relay() ? "Joukkueita" : "Ilmoittautuneita", t.entries(), null),
                    new Figure("Maalissa", t.finished(), "#1a7f37"),
                    new Figure("Radalla", t.onCourse(), "#0b76c4"),
                    new Figure("Lähtemättä", t.notStarted(), null),
                    new Figure("Avoinna", t.open(), "#b35c00"),
                    new Figure("Ei lähtenyt / keskeytti / hylätty", t.dns() + t.dnf() + t.dsq(), "#b3261e"));
        }
    }

    private static class Figure extends Div {
        Figure(String label, int value, String color) {
            Span number = new Span(String.valueOf(value));
            number.getStyle().setFontSize("2.2rem").setFontWeight(Style.FontWeight.BOLD)
                    .setDisplay(Style.Display.BLOCK).setLineHeight("1.1");
            if (color != null) {
                number.getStyle().setColor(color);
            }
            Span text = new Span(label);
            text.getStyle().setColor("var(--vaadin-text-color-secondary)").setFontSize("0.9rem");
            add(number, text);
            getStyle().setPadding("0.6rem 1rem").setBorder("1px solid var(--vaadin-border-color-secondary, #ddd)")
                    .setBorderRadius("8px").setMinWidth("8rem");
        }
    }

    private static class SummaryGrid extends Grid<Counts> {
        SummaryGrid() {
            addColumn(c -> c.classId() == null ? "Koko kisa" : c.classId()).setHeader("Sarja").setAutoWidth(true);
            number("Ilmoitt.", Counts::entries);
            number("Lähtemättä", Counts::notStarted);
            number("Radalla", Counts::onCourse);
            number("Maalissa", Counts::finished);
            number("Ei lähtenyt", Counts::dns);
            number("Keskeytti", Counts::dnf);
            number("Hylätty", Counts::dsq);
            number("Avoinna", Counts::open);
            // Bold whole-event row: styles.css, vaadin-grid::part(summary-total).
            setPartNameGenerator(c -> c.classId() == null ? "summary-total" : null);
            setSizeFull();
        }

        private void number(String header, ToIntFunction<Counts> value) {
            addColumn(c -> value.applyAsInt(c)).setHeader(header).setTextAlign(ColumnTextAlign.END)
                    .setAutoWidth(true);
        }

        void show(CompetitionSummary.Summary s) {
            getColumns().get(1).setHeader(s.relay() ? "Joukkueita" : "Ilmoitt.");
            List<Counts> rows = new ArrayList<>();
            rows.add(s.total());
            rows.addAll(s.classes());
            setItems(rows);
        }
    }
}
