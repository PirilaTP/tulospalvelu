package fi.pirila.demo;

import fi.pirila.tulospalvelu.KilpReader;
import fi.pirila.tulospalvelu.TulospalveluConnection;

import java.io.IOException;
import java.nio.file.Path;
import java.util.ArrayList;
import java.util.Comparator;
import java.util.List;
import java.util.Map;
import java.util.Random;
import java.util.concurrent.TimeUnit;

/**
 * Individual competition: intermediate and finish times of the runners, and
 * now and then did not start (E), did not finish (K) or disqualified (H). The
 * times are believable: course length times a pace drawn by class and age.
 */
public class IndividualSimulator extends Simulator {

    private static final double DNS = 0.03;
    private static final double DNF = 0.02;
    private static final double DSQ = 0.015;

    public IndividualSimulator(Path maData, String host, int peerPort, int localPort) {
        super(maData, host, peerPort, localPort);
    }

    @Override
    protected TulospalveluConnection connection(String host, int port) throws IOException {
        return new TulospalveluConnection(host, port, "SI", KilpReader.readNumrec(maData.resolve("KILP.DAT")));
    }

    @Override
    protected List<Event> plan() throws IOException {
        Path srj = maData.resolve("KilpSrj.xml");
        Map<Integer, DemoData.ClassInfo> classes = DemoData.readClasses(srj);
        int valuku = DemoData.intermediaries(srj);
        List<Event> events = new ArrayList<>();
        for (DemoData.Runner r : DemoData.readRunners(maData.resolve("KILP.DAT"))) {
            plan(r, classes.get(r.classIndex()), valuku, events);
        }
        events.sort(Comparator.comparingLong(Event::at));
        return events;
    }

    private void plan(DemoData.Runner r, DemoData.ClassInfo c, int valuku, List<Event> events) {
        if (c == null || c.km() <= 0 || c.id() == null || c.id().startsWith("VAK")) {
            return;
        }
        Random rnd = random(31L * r.bib() + r.dk());
        long start = clock(r.start());
        double pace = basePace(c.id()) * Math.exp(rnd.nextGaussian() * 0.15);
        int run = (int) Math.round(c.km() * pace * 60_000 / 1000) * 1000;
        int status = valuku + 1;
        double p = rnd.nextDouble();
        String who = r.bib() + " " + r.name() + " (" + c.id() + ")";
        if (p < DNS) {
            events.add(event(start + 120_000, r, status, 'E', time(start + 120_000) + " Ei lähtenyt: " + who, valuku));
            return;
        }
        double reach = p < DNS + DNF ? 0.4 + rnd.nextDouble() * 0.4 : 1.0;
        double[] splits = c.splitKm();
        for (int i = 0; i < splits.length && i < valuku; i++) {
            double share = splits[i] / c.km();
            if (share <= 0 || share >= 1 || share > reach) {
                continue;
            }
            int t = (int) Math.round(run * share / 1000) * 1000;
            events.add(event(start + t, r, i + 1, t, null, valuku));
        }
        if (reach < 1.0) {
            long at = start + (long) (run * reach);
            events.add(event(at, r, status, 'K', time(at) + " Keskeytti: " + who, valuku));
            return;
        }
        events.add(event(start + run, r, 0, run,
                time(start + run) + " Maali " + who + " " + duration(run), valuku));
        if (p < DNS + DNF + DSQ) {
            long at = start + run + 60_000;
            events.add(event(at, r, status, 'H', time(at) + " Hylätty (leimantarkastus): " + who, valuku));
        }
    }

    /**
     * Point 0 is the finish, 1.. an intermediate time, valuku + 1 a status (the
     * value is then the status letter).
     */
    private static Event event(long at, DemoData.Runner r, int point, int value, String text, int valuku) {
        boolean status = point == valuku + 1;
        return new Event(at, r.dk() + ":" + point, text,
                c -> c.sendVainTulost(r.dk(), r.bib(), 0, point, value).get(10, TimeUnit.SECONDS),
                f -> {
                    if (status) {
                        KilpReader.writeKeskhyl(f, r.dk(), (char) value);
                    } else {
                        KilpReader.writeTimeResult(f, r.dk(), 0, point, value);
                    }
                },
                f -> {
                    // Skip a runner a visitor has already dealt with (a result or a
                    // status), except the disqualification after our own finish.
                    KilpReader.StageStatus s = KilpReader.readStageStatus(f, r.dk(), 0);
                    if (status && value == 'H') {
                        return s.keskhyl() != 'K' && s.keskhyl() != 'E' && s.keskhyl() != 'H';
                    }
                    return !s.hasResult();
                });
    }
}
