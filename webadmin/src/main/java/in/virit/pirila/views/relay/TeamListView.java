package in.virit.pirila.views.relay;

import com.vaadin.flow.component.html.Paragraph;

import com.vaadin.flow.component.AttachEvent;
import com.vaadin.flow.component.Composite;
import com.vaadin.flow.component.DetachEvent;
import com.vaadin.flow.component.UI;
import com.vaadin.flow.component.grid.Grid;
import com.vaadin.flow.component.icon.Icon;
import com.vaadin.flow.component.icon.VaadinIcon;
import com.vaadin.flow.component.masterdetaillayout.MasterDetailLayout;
import com.vaadin.flow.component.orderedlayout.HorizontalLayout;
import com.vaadin.flow.component.orderedlayout.VerticalLayout;
import com.vaadin.flow.component.select.Select;
import com.vaadin.flow.component.textfield.TextField;
import com.vaadin.flow.data.value.ValueChangeMode;
import com.vaadin.flow.router.PageTitle;
import com.vaadin.flow.router.Route;
import fi.pirila.tulospalvelu.relay.RelayClass;
import fi.pirila.tulospalvelu.relay.RelayLeg;
import fi.pirila.tulospalvelu.relay.RelayTeam;
import in.virit.pirila.service.RelayService;
import in.virit.pirila.service.TulospalveluService;
import in.virit.pirila.service.UserSession;
import in.virit.pirila.views.TopLayout;
import org.vaadin.firitin.appframework.MenuItem;

import java.util.List;
import java.util.Locale;
import java.util.function.Consumer;

/**
 * Relay teams: find a team by bib, team or runner name, and edit its runner
 * order and cards in the detail pane.
 */
@Route(value = "joukkueet", layout = TopLayout.class)
@MenuItem(title = "Joukkueet", icon = VaadinIcon.USERS)
@PageTitle("Joukkueet")
public class TeamListView extends Composite<MasterDetailLayout> implements Consumer<RelayTeam> {

    private static final String ALL_CLASSES = "Kaikki sarjat";

    private final RelayService relay;
    private final SearchField search = new SearchField();
    private final ClassSelect classSelect;
    private final TeamGrid grid = new TeamGrid();
    private final TeamEditor editor;
    private UI ui;

    public TeamListView(TulospalveluService tulospalveluService, UserSession userSession) {
        this.relay = tulospalveluService.getRelayService();
        this.classSelect = new ClassSelect();
        this.editor = new TeamEditor(relay, tulospalveluService, userSession);
        editor.setCloseHandler(() -> grid.asSingleSelect().clear());

        search.addValueChangeListener(e -> refresh());
        classSelect.addValueChangeListener(e -> refresh());
        grid.asSingleSelect().addValueChangeListener(e -> {
            if (e.getValue() != null) {
                editor.edit(e.getValue());
                getContent().setDetail(editor);
            } else {
                getContent().setDetail(null);
            }
        });

        Paragraph hint = new Paragraph("Valitse joukkue listasta: osuuksittain voit vaihtaa juoksijan "
                + "(suku- ja etunimi) ja Emit-kortin, myös 250-lukijalla. Juoksujärjestystä muutetaan "
                + "vetämällä rivin (⠿) toiselle osuudelle tai ⇅-painikkeilla. Tallenna lähettää muutokset tulospalveluun.");
        hint.getStyle().setMargin("0").setColor("var(--lumo-secondary-text-color, gray)")
                .setFontSize("var(--lumo-font-size-s, 0.875rem)");
        VerticalLayout master = new VerticalLayout(new HorizontalLayout(search, classSelect), hint, grid);
        master.setSizeFull();
        master.setPadding(false);
        getContent().setMaster(master);
        getContent().setSizeFull();
        refresh();
    }

    private class SearchField extends TextField {
        SearchField() {
            setPlaceholder("Numero, joukkue tai juoksija");
            setClearButtonVisible(true);
            setValueChangeMode(ValueChangeMode.LAZY);
            setPrefixComponent(new Icon(VaadinIcon.SEARCH));
            setAutofocus(true);
            setWidth("20em");
        }
    }

    private class ClassSelect extends Select<String> {
        ClassSelect() {
            List<String> ids = new java.util.ArrayList<>(List.of(ALL_CLASSES));
            relay.getClasses().stream().map(RelayClass::id).forEach(ids::add);
            setItems(ids);
            setValue(ALL_CLASSES);
        }
    }

    private class TeamGrid extends Grid<RelayTeam> {
        TeamGrid() {
            addColumn(RelayTeam::bib).setHeader("Nro").setAutoWidth(true).setFlexGrow(0).setSortable(true);
            addColumn(RelayTeam::displayName).setHeader("Joukkue").setFlexGrow(1).setSortable(true);
            addColumn(t -> relay.getClassName(t.classIndex())).setHeader("Sarja").setAutoWidth(true).setFlexGrow(0);
            addColumn(this::runners).setHeader("Juoksijat").setAutoWidth(true).setFlexGrow(0);
            setSizeFull();
        }

        private String runners(RelayTeam t) {
            int legs = relay.legCount(t);
            long named = t.legs().stream().limit(legs).filter(RelayLeg::hasRunner).count();
            return named + "/" + legs;
        }
    }

    private void refresh() {
        String q = search.getValue().trim().toLowerCase(Locale.ROOT);
        String cls = classSelect.getValue();
        RelayTeam selected = grid.asSingleSelect().getValue();
        grid.setItems(relay.getTeams().stream()
                .filter(t -> cls == null || ALL_CLASSES.equals(cls) || cls.equals(relay.getClassName(t.classIndex())))
                .filter(t -> q.isEmpty() || matches(t, q))
                .toList());
        if (selected != null) {
            relay.getTeam(selected.recordIndex()).ifPresent(t -> grid.asSingleSelect().setValue(t));
        }
    }

    private static boolean matches(RelayTeam t, String q) {
        if (String.valueOf(t.bib()).equals(q) || t.displayName().toLowerCase(Locale.ROOT).contains(q)) {
            return true;
        }
        return t.legs().stream().anyMatch(l -> l.name().toLowerCase(Locale.ROOT).contains(q)
                || (l.surname() + " " + l.firstName()).toLowerCase(Locale.ROOT).contains(q));
    }

    /** A team changed (here or on another workstation). */
    @Override
    public void accept(RelayTeam team) {
        if (ui != null) {
            ui.access(() -> {
                grid.getDataProvider().refreshAll();
                refresh();
                editor.teamChanged(team);
            });
        }
    }

    @Override
    protected void onAttach(AttachEvent attachEvent) {
        super.onAttach(attachEvent);
        ui = attachEvent.getUI();
        relay.addListener(this);
    }

    @Override
    protected void onDetach(DetachEvent detachEvent) {
        relay.removeListener(this);
        ui = null;
        super.onDetach(detachEvent);
    }
}
