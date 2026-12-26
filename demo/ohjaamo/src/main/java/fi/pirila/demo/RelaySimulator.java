package fi.pirila.demo;

import fi.pirila.tulospalvelu.TulospalveluConnection;
import fi.pirila.tulospalvelu.relay.RelayClass;
import fi.pirila.tulospalvelu.relay.RelayKilpReader;
import fi.pirila.tulospalvelu.relay.RelayLayout;
import fi.pirila.tulospalvelu.relay.RelayLeg;
import fi.pirila.tulospalvelu.relay.RelayTeam;

import java.io.IOException;
import java.nio.file.Path;
import java.time.LocalTime;
import java.util.ArrayList;
import java.util.Comparator;
import java.util.List;
import java.util.Map;
import java.util.Random;
import java.util.concurrent.TimeUnit;
import java.util.function.Function;
import java.util.stream.Collectors;

/**
 * Relay: for every team leg after leg the intermediate times and the
 * changeover (the finish on the last leg), as clock times; now and then a team
 * does not start, a runner does not finish, or the team is disqualified at the
 * finish. Each leg starts at the previous changeover.
 */
public class RelaySimulator extends Simulator {

    private static final double DNS = 0.01;
    private static final double DNF = 0.012;     // per leg
    private static final double DSQ = 0.015;
    /** An intermediate point at the leg distance (a pre-finish control) is this far. */
    private static final double LAST_SHARE = 0.96;

    public RelaySimulator(Path maData, String host, int peerPort, int localPort) {
        super(maData, host, peerPort, localPort);
    }

    private RelayLayout layout() throws IOException {
        return RelayLayout.fromKilpSrj(maData.resolve("KilpSrj.xml"));
    }

    @Override
    protected TulospalveluConnection connection(String host, int port) throws IOException {
        return TulospalveluConnection.relay(host, port, "SI", RelayKilpReader.readNumrec(maData.resolve("KILP.DAT")));
    }

    @Override
    protected List<Event> plan() throws IOException {
        RelayLayout layout = layout();
        Map<Integer, RelayClass> classes = RelayClass.read(maData.resolve("KilpSrj.xml")).stream()
                .collect(Collectors.toMap(RelayClass::index, Function.identity()));
        List<Event> events = new ArrayList<>();
        for (RelayTeam t : RelayKilpReader.read(maData.resolve("KILP.DAT"), layout)) {
            RelayClass c = classes.get(t.classIndex());
            if (c != null && t.bib() > 0 && !c.startTime().isBlank()) {
                plan(layout, t, c, events);
            }
        }
        events.sort(Comparator.comparingLong(Event::at));
        return events;
    }

    private void plan(RelayLayout layout, RelayTeam t, RelayClass c, List<Event> events) {
        Random rnd = random(31L * t.bib() + t.recordIndex());
        int legStart = LocalTime.parse(c.startTime()).toSecondOfDay() * 1000 - DemoData.T0_MS;
        String team = t.bib() + " " + t.displayName() + " (" + c.id() + ")";
        if (rnd.nextDouble() < DNS) {
            int at = legStart + 60_000;
            events.add(status(layout, t, 1, 'E', at, time(clock(at)) + " Ei lähtenyt: " + team));
            return;
        }
        for (int leg = 1; leg <= c.legs() && leg <= t.legs().size(); leg++) {
            double km = km(leg <= c.distances().size() ? c.distances().get(leg - 1) : "");
            if (km <= 0) {
                return;
            }
            RelayLeg runner = t.leg(leg);
            double pace = basePace(c.id()) * Math.exp(rnd.nextGaussian() * 0.12);
            int run = (int) Math.round(km * pace * 60_000 / 1000) * 1000;
            boolean dnf = rnd.nextDouble() < DNF;
            double reach = dnf ? 0.3 + rnd.nextDouble() * 0.5 : 1.0;
            List<RelayClass.Intermediary> points = leg <= c.intermediaries().size()
                    ? c.intermediaries().get(leg - 1) : List.of();
            for (RelayClass.Intermediary p : points) {
                double share = Math.min(km(p.distance()) / km, LAST_SHARE);
                if (share <= 0 || share > reach || p.order() > layout.intermediaries()) {
                    continue;
                }
                int at = legStart + (int) Math.round(run * share / 1000) * 1000;
                events.add(time(layout, t, leg, p.order(), at, null));
            }
            String who = runner.name().isBlank() ? leg + ". osuus" : leg + ". os. " + runner.firstName()
                    + " " + runner.surname();
            if (dnf) {
                int at = legStart + (int) (run * reach);
                events.add(status(layout, t, leg, 'K', at, time(clock(at)) + " Keskeytti: " + team + ", " + who));
                return;
            }
            int at = legStart + run;
            boolean last = leg == c.legs();
            events.add(time(layout, t, leg, 0, at, time(clock(at)) + (last ? " Maali " : " Vaihto ") + team
                    + ", " + who + " " + duration(run)));
            if (last && rnd.nextDouble() < DSQ) {
                int dsq = at + 60_000;
                events.add(status(layout, t, leg, 'H', dsq,
                        time(clock(dsq)) + " Hylätty (leimantarkastus): " + team + ", " + who));
            }
            legStart = at;
        }
    }

    private Event time(RelayLayout layout, RelayTeam t, int leg, int point, int clockMs, String text) {
        int dk = t.recordIndex();
        return new Event(clock(clockMs), dk + ":" + leg + ":" + point, text,
                c -> c.sendRelayTime(dk, t.bib(), leg, point, clockMs).get(10, TimeUnit.SECONDS),
                f -> RelayKilpReader.writeTime(f, layout, dk, leg, point, clockMs),
                f -> {
                    RelayLeg l = RelayKilpReader.readTeam(f, layout, dk).leg(leg);
                    return "KHE".indexOf(l.status()) < 0 && l.times()[point] == RelayLeg.NO_TIME;
                });
    }

    private Event status(RelayLayout layout, RelayTeam t, int leg, char status, int clockMs, String text) {
        int dk = t.recordIndex();
        return new Event(clock(clockMs), dk + ":" + leg + ":" + status, text,
                c -> c.sendRelayStatus(dk, t.bib(), leg, status, "", 0).get(10, TimeUnit.SECONDS),
                f -> RelayKilpReader.writeStatus(f, layout, dk, leg, status, "", 0),
                f -> "KHE".indexOf(RelayKilpReader.readTeam(f, layout, dk).leg(leg).status()) < 0);
    }

    private static double km(String s) {
        try {
            return s == null || s.isBlank() ? 0 : Double.parseDouble(s.trim().replace(',', '.'));
        } catch (NumberFormatException e) {
            return 0;
        }
    }
}
