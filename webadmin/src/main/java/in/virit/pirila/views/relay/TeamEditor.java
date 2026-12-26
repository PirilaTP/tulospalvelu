package in.virit.pirila.views.relay;

import com.vaadin.flow.component.button.Button;
import com.vaadin.flow.component.button.ButtonVariant;
import com.vaadin.flow.component.html.H3;
import com.vaadin.flow.component.html.Span;
import com.vaadin.flow.component.notification.Notification;
import com.vaadin.flow.component.notification.NotificationVariant;
import com.vaadin.flow.component.orderedlayout.FlexComponent;
import com.vaadin.flow.component.orderedlayout.HorizontalLayout;
import com.vaadin.flow.component.orderedlayout.VerticalLayout;
import com.vaadin.flow.component.textfield.IntegerField;
import com.vaadin.flow.component.textfield.TextField;
import fi.pirila.tulospalvelu.relay.RelayLeg;
import fi.pirila.tulospalvelu.relay.RelayTeam;
import in.virit.emit.Emit250ReaderButton;
import in.virit.pirila.service.RelayService;
import in.virit.pirila.service.TulospalveluService;
import in.virit.pirila.service.UserSession;

import java.util.ArrayList;
import java.util.HashMap;
import java.util.List;
import java.util.Map;

/**
 * Runner order and cards of one relay team: a runner and a card per leg. Saving
 * sends the legs that changed to the result service (OSUUST); a leg is stored
 * here only when the result service has acknowledged it.
 */
class TeamEditor extends VerticalLayout {

    private final RelayService relay;
    private final TulospalveluService tulospalveluService;
    private final UserSession userSession;
    private final H3 title = new H3();
    private final Span info = new Span();
    private final VerticalLayout legRows = new VerticalLayout();
    private final List<LegRow> rows = new ArrayList<>();
    private final Button save = new Button("Tallenna", e -> save());
    private final Button close = new Button("Sulje");
    private final Emit250ReaderButton reader;
    private RelayTeam team;
    private LegRow cardTarget;
    private Runnable closeHandler = () -> { };

    TeamEditor(RelayService relay, TulospalveluService tulospalveluService, UserSession userSession) {
        this.relay = relay;
        this.tulospalveluService = tulospalveluService;
        this.userSession = userSession;
        reader = new CardReader();
        save.addThemeVariants(ButtonVariant.PRIMARY);
        close.addClickListener(e -> closeHandler.run());
        legRows.setPadding(false);
        title.getStyle().setMargin("0");
        info.getStyle().setColor("var(--vaadin-text-color-secondary)");
        add(title, info, reader, legRows, new HorizontalLayout(save, close));
    }

    /** Emit 250 reader in the browser: a card read goes to the leg last selected. */
    private class CardReader extends Emit250ReaderButton {
        CardReader() {
            super(() -> Notification.show("Emit-lukija valmis", 3000, Notification.Position.MIDDLE),
                    ecard -> {
                        LegRow target = cardTarget != null ? cardTarget : firstWithoutCard();
                        if (target != null) {
                            target.card.setValue(ecard.ecardNumber());
                        }
                    });
            getContent().setText("yhdistä Emit-lukija");
            setFilterUsbReaders(true);
        }
    }

    void setCloseHandler(Runnable closeHandler) {
        this.closeHandler = closeHandler;
    }

    void edit(RelayTeam team) {
        this.team = team;
        title.setText(team.bib() + " " + team.displayName());
        info.setText(relay.getClassName(team.classIndex()) + ", " + relay.legCount(team) + " osuutta");
        rows.clear();
        legRows.removeAll();
        cardTarget = null;
        var cls = relay.getClass(team.classIndex());
        for (int leg = 1; leg <= relay.legCount(team); leg++) {
            int l = leg;
            String km = cls.map(c -> l <= c.distances().size() ? c.distances().get(l - 1) : "").orElse("");
            LegRow row = new LegRow(leg, km, team.leg(leg));
            rows.add(row);
            legRows.add(row);
        }
    }

    /** Another workstation changed a team: show it, unless this one is being edited. */
    void teamChanged(RelayTeam changed) {
        if (team != null && changed.recordIndex() == team.recordIndex()
                && rows.stream().noneMatch(LegRow::isChanged)) {
            edit(changed);
        }
    }

    private LegRow firstWithoutCard() {
        return rows.stream().filter(r -> r.card.isEmpty()).findFirst().orElse(null);
    }

    /** One leg: runner's surname and first name, and the card. */
    private class LegRow extends HorizontalLayout {
        final int leg;
        final RelayLeg original;
        final TextField surname = new TextField("Sukunimi");
        final TextField firstName = new TextField("Etunimi");
        final IntegerField card = new IntegerField("Emit-kortti");

        LegRow(int leg, String km, RelayLeg original) {
            this.leg = leg;
            this.original = original;
            setDefaultVerticalComponentAlignment(FlexComponent.Alignment.BASELINE);
            Span label = new Span(leg + ". osuus" + (km.isEmpty() ? "" : " (" + km + " km)"));
            label.setWidth("8em");
            surname.setValue(original.surname());
            firstName.setValue(original.firstName());
            if (original.badge() > 0) {
                card.setValue(original.badge());
            }
            card.addFocusListener(e -> cardTarget = this);
            card.setWidth("9em");
            add(label, surname, firstName, card);
            if (leg > 1) {
                add(new SwapButton(this));
            }
        }

        /** Takes the runner (name and card) of the other row, and gives it this one's. */
        void swapWith(LegRow other) {
            String s = surname.getValue();
            String f = firstName.getValue();
            Integer c = card.getValue();
            surname.setValue(other.surname.getValue());
            firstName.setValue(other.firstName.getValue());
            card.setValue(other.card.getValue());
            other.surname.setValue(s);
            other.firstName.setValue(f);
            other.card.setValue(c);
        }

        boolean isChanged() {
            return !surname.getValue().trim().equals(original.surname())
                    || !firstName.getValue().trim().equals(original.firstName())
                    || cardValue() != original.badge();
        }

        int cardValue() {
            return card.getValue() == null ? 0 : card.getValue();
        }
    }

    /** Running order: swaps the runners of this leg and the one before (saved with Tallenna). */
    private class SwapButton extends Button {
        SwapButton(LegRow row) {
            super("⇅ " + (row.leg - 1) + "." + row.leg + ".");
            addThemeVariants(ButtonVariant.SMALL, ButtonVariant.TERTIARY);
            setTooltipText("Vaihda osuuksien " + (row.leg - 1) + " ja " + row.leg + " juoksijat keskenään");
            addClickListener(e -> row.swapWith(rows.get(rows.indexOf(row) - 1)));
        }
    }

    private boolean validate() {
        boolean ok = true;
        Map<Integer, LegRow> seen = new HashMap<>();
        for (LegRow r : rows) {
            r.card.setInvalid(false);
            int c = r.cardValue();
            if (c < 0) {
                r.card.setErrorMessage("Kortin numero ei kelpaa");
                r.card.setInvalid(true);
                ok = false;
                continue;
            }
            if (c == 0) {
                continue;
            }
            LegRow same = seen.put(c, r);
            if (same != null) {
                r.card.setErrorMessage("Sama kortti osuudella " + same.leg);
                r.card.setInvalid(true);
                ok = false;
                continue;
            }
            if (c != r.original.badge()) {
                var owner = relay.findCard(c, team, r.leg);
                if (owner.isPresent() && owner.get().team().recordIndex() != team.recordIndex()) {
                    r.card.setErrorMessage("Käytössä: " + owner.get().team().bib() + " "
                            + owner.get().team().displayName() + ", osuus " + owner.get().leg());
                    r.card.setInvalid(true);
                    ok = false;
                }
            }
        }
        return ok;
    }

    private void save() {
        if (tulospalveluService.isPasswordRequired() && !userSession.isAuthenticated()) {
            Notification.show("Kirjaudu ensin etusivulla", 3000, Notification.Position.MIDDLE);
            return;
        }
        if (team == null || !validate()) {
            return;
        }
        List<LegRow> changed = rows.stream().filter(LegRow::isChanged).toList();
        if (changed.isEmpty()) {
            Notification.show("Ei muutoksia", 2000, Notification.Position.MIDDLE);
            return;
        }
        List<Integer> failed = new ArrayList<>();
        for (LegRow r : changed) {
            if (!relay.saveRunner(team.recordIndex(), r.leg, r.surname.getValue(), r.firstName.getValue(),
                    r.cardValue())) {
                failed.add(r.leg);
            }
        }
        if (failed.isEmpty()) {
            Notification n = Notification.show("Tallennettu: " + changed.size() + " osuutta", 3000,
                    Notification.Position.BOTTOM_START);
            n.addThemeVariants(NotificationVariant.SUCCESS);
            relay.getTeam(team.recordIndex()).ifPresent(this::edit);
        } else {
            Notification n = Notification.show("Tulospalvelu ei kuitannut osuuksia " + failed
                    + ". Tarkista yhteys ja yritä uudelleen.", 6000, Notification.Position.MIDDLE);
            n.addThemeVariants(NotificationVariant.ERROR);
        }
    }
}
