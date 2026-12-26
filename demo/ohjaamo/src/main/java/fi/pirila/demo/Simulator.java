package fi.pirila.demo;

import fi.pirila.tulospalvelu.KilpReader;
import fi.pirila.tulospalvelu.TulospalveluConnection;
import io.netty.bootstrap.Bootstrap;
import io.netty.channel.Channel;
import io.netty.channel.ChannelInitializer;
import io.netty.channel.EventLoopGroup;
import io.netty.channel.nio.NioEventLoopGroup;
import io.netty.channel.socket.nio.NioDatagramChannel;
import org.slf4j.Logger;
import org.slf4j.LoggerFactory;

import java.io.IOException;
import java.nio.file.Path;
import java.time.LocalDate;
import java.time.LocalDateTime;
import java.time.LocalTime;
import java.time.ZoneId;
import java.util.ArrayDeque;
import java.util.ArrayList;
import java.util.Comparator;
import java.util.Deque;
import java.util.List;
import java.util.Map;
import java.util.PriorityQueue;
import java.util.Random;
import java.util.concurrent.CopyOnWriteArrayList;
import java.util.concurrent.TimeUnit;

/**
 * Simulates the runners of the competition: a workstation SI, connected to MA
 * like any other, sends their intermediate and finish times as they happen and
 * now and then a status: did not start (E), did not finish (K), disqualified (H).
 * The times are believable: course length times a pace drawn by class and age.
 *
 * <p>Runs in real time against the start times in the data. Times that are
 * already past when the simulation starts are sent at once, so a competition
 * that "started half an hour ago" fills up immediately.
 */
public class Simulator {

    private static final Logger log = LoggerFactory.getLogger(Simulator.class);
    private static final double DNS = 0.03;
    private static final double DNF = 0.02;
    private static final double DSQ = 0.015;

    /**
     * A message to send at a clock time: point 0 is the finish, 1.. an
     * intermediate time, valuku + 1 a status (value is then the status letter).
     */
    private record Event(long at, DemoData.Runner runner, int point, int value, String text) {
        String key() {
            return runner.dk() + ":" + point;
        }
    }

    private final Path maData;
    private final String host;
    private final int peerPort;
    private final int localPort;
    private final Deque<String> recent = new ArrayDeque<>();
    private final List<Runnable> listeners = new CopyOnWriteArrayList<>();

    /** Events already written into the data by a reset (prefill). */
    private final java.util.Set<String> done = java.util.concurrent.ConcurrentHashMap.newKeySet();
    private volatile boolean running;
    private volatile int sent;
    private volatile int total;
    private volatile int valuku;
    private EventLoopGroup group;
    private Channel channel;
    private Thread worker;

    public Simulator(Path maData, String host, int peerPort, int localPort) {
        this.maData = maData;
        this.host = host;
        this.peerPort = peerPort;
        this.localPort = localPort;
    }

    public boolean isRunning() {
        return running;
    }

    /**
     * Starts sending.
     *
     * @param paceSeconds 0: each event at its own time (real time, by the start
     *                    times); otherwise one event every paceSeconds, in time
     *                    order, whatever their times
     */
    public synchronized void start(int paceSeconds) throws IOException {
        if (running) {
            return;
        }
        Path kilp = maData.resolve("KILP.DAT");
        PriorityQueue<Event> events = new PriorityQueue<>(Comparator.comparingLong(Event::at));
        for (Event e : plan(maData)) {
            if (!done.contains(e.key())) {
                events.add(e);
            }
        }
        total = events.size();
        sent = 0;

        TulospalveluConnection connection =
                new TulospalveluConnection(host, peerPort, "SI", KilpReader.readNumrec(kilp));
        group = new NioEventLoopGroup(1);
        try {
            channel = new Bootstrap().group(group).channel(NioDatagramChannel.class)
                    .handler(new ChannelInitializer<NioDatagramChannel>() {
                        @Override
                        protected void initChannel(NioDatagramChannel ch) {
                            ch.pipeline().addLast(connection);
                        }
                    }).bind(localPort).sync().channel();
        } catch (InterruptedException e) {
            Thread.currentThread().interrupt();
            throw new IOException(e);
        }
        running = true;
        note("Simulaatio käynnistyi: " + total + " tapahtumaa jäljellä, "
                + (paceSeconds > 0 ? "yksi " + paceSeconds + " s välein." : "lähtöaikojen mukaan."));
        worker = new Thread(() -> run(connection, kilp, events, paceSeconds * 1000L), "simulator");
        worker.setDaemon(true);
        worker.start();
    }

    public synchronized void stop() {
        if (!running) {
            return;
        }
        running = false;
        if (worker != null) {
            worker.interrupt();
        }
        if (channel != null) {
            channel.close();
        }
        if (group != null) {
            group.shutdownGracefully(0, 1, TimeUnit.SECONDS);
        }
        note("Simulaatio pysäytetty (" + sent + "/" + total + " lähetetty).");
    }

    private void run(TulospalveluConnection connection, Path kilp, PriorityQueue<Event> events, long paceMs) {
        try {
            if (!connection.awaitConnected(30, TimeUnit.SECONDS)) {
                note("SI ei saanut yhteyttä MA:han.");
            }
            long next = System.currentTimeMillis();
            while (running && !events.isEmpty()) {
                Event e = events.peek();
                long wait = (paceMs > 0 ? next : e.at()) - System.currentTimeMillis();
                if (wait > 0) {
                    Thread.sleep(Math.min(wait, 1000));
                    continue;
                }
                events.poll();
                sent++;
                if (!stillOpen(kilp, e)) {
                    continue;
                }
                connection.sendVainTulost(e.runner().dk(), e.runner().bib(), 0, e.point(), e.value())
                        .get(10, TimeUnit.SECONDS);
                done.add(e.key());
                if (e.text() != null) {
                    note(e.text());
                }
                next = System.currentTimeMillis() + paceMs;
            }
            if (running) {
                note("Simulaatio valmis: kaikki tapahtumat lähetetty.");
            }
        } catch (InterruptedException ex) {
            Thread.currentThread().interrupt();
        } catch (Exception ex) {
            log.warn("Simulation stopped", ex);
            note("Simulaatio keskeytyi: " + ex.getMessage());
        }
        running = false;
        listeners.forEach(Runnable::run);
    }

    /**
     * Skips a runner that a visitor has already dealt with on a workstation (a
     * result or a status), except the disqualification that follows our own finish.
     */
    private static boolean stillOpen(Path kilp, Event e) {
        try {
            KilpReader.StageStatus s = KilpReader.readStageStatus(kilp, e.runner().dk(), 0);
            if (e.point() > 0 && e.value() == 'H') {
                return s.keskhyl() != 'K' && s.keskhyl() != 'E' && s.keskhyl() != 'H';
            }
            return !s.hasResult();
        } catch (IOException ex) {
            return true;
        }
    }

    /**
     * Writes the events that would have happened before now straight into the
     * given KILP.DAT files (no program may have them open), so that a reset
     * competition already has its first finishers. Remembered, so that the
     * simulation does not send them again.
     */
    public int prefill(List<Path> kilpFiles) throws IOException {
        done.clear();
        long now = System.currentTimeMillis();
        int count = 0;
        for (Event e : plan(maData)) {
            if (e.at() > now) {
                break;
            }
            for (Path f : kilpFiles) {
                if (e.point() == valuku + 1) {
                    KilpReader.writeKeskhyl(f, e.runner().dk(), (char) e.value());
                } else {
                    KilpReader.writeTimeResult(f, e.runner().dk(), 0, e.point(), e.value());
                }
            }
            done.add(e.key());
            count++;
        }
        note("Kelattu nykyhetkeen: " + count + " tapahtumaa kirjoitettu valmiiksi.");
        return count;
    }

    /** All events of the competition in time order (the same every time: seeded by runner). */
    private List<Event> plan(Path data) throws IOException {
        Path srj = data.resolve("KilpSrj.xml");
        Map<Integer, DemoData.ClassInfo> classes = DemoData.readClasses(srj);
        valuku = DemoData.intermediaries(srj);
        List<Event> events = new ArrayList<>();
        for (DemoData.Runner r : DemoData.readRunners(data.resolve("KILP.DAT"))) {
            plan(r, classes.get(r.classIndex()), valuku, events);
        }
        events.sort(Comparator.comparingLong(Event::at));
        return events;
    }

    private void plan(DemoData.Runner r, DemoData.ClassInfo c, int valuku, List<Event> events) {
        if (c == null || c.km() <= 0 || c.id() == null || c.id().startsWith("VAK")) {
            return;
        }
        Random rnd = new Random(31L * r.bib() + r.dk());
        long start = clock(r.start());
        double pace = basePace(c.id()) * Math.exp(rnd.nextGaussian() * 0.15);
        int run = (int) Math.round(c.km() * pace * 60_000 / 1000) * 1000;
        int status = valuku + 1;
        double p = rnd.nextDouble();
        String who = r.bib() + " " + r.name() + " (" + c.id() + ")";
        if (p < DNS) {
            events.add(new Event(start + 120_000, r, status, 'E', time(start + 120_000) + " Ei lähtenyt: " + who));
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
            events.add(new Event(start + t, r, i + 1, t, null));
        }
        if (reach < 1.0) {
            long at = start + (long) (run * reach);
            events.add(new Event(at, r, status, 'K', time(at) + " Keskeytti: " + who));
            return;
        }
        events.add(new Event(start + run, r, 0, run,
                time(start + run) + " Maali " + who + " " + duration(run)));
        if (p < DNS + DNF + DSQ) {
            long at = start + run + 60_000;
            events.add(new Event(at, r, status, 'H', time(at) + " Hylätty (leimantarkastus): " + who));
        }
    }

    /** Minutes per kilometre for a class: elite fastest, children and the oldest slowest. */
    static double basePace(String classId) {
        String digits = classId.replaceAll("\\D", "");
        int age = digits.isEmpty() ? 21 : Integer.parseInt(digits);
        double pace;
        if (classId.contains("AVOIN") || classId.contains("RR") || classId.contains("TR")) {
            pace = 12;
        } else if (age <= 12) {
            pace = 11;
        } else if (age <= 16) {
            pace = 9;
        } else if (age <= 20) {
            pace = 7.5;
        } else if (age < 35) {
            pace = classId.endsWith("E") ? 6.3 : 7.5;
        } else {
            pace = 7.5 + (age - 35) * 0.12;
        }
        return classId.startsWith("D") ? pace * 1.1 : pace;
    }

    private static long clock(int msFromT0) {
        LocalDateTime t = LocalDate.now().atStartOfDay().plusNanos((long) (msFromT0 + DemoData.T0_MS) * 1_000_000);
        return t.atZone(ZoneId.systemDefault()).toInstant().toEpochMilli();
    }

    private static String time(long epochMs) {
        LocalTime t = LocalDateTime.ofInstant(java.time.Instant.ofEpochMilli(epochMs), ZoneId.systemDefault())
                .toLocalTime().withNano(0);
        return t.toString();
    }

    private static String duration(int ms) {
        int s = ms / 1000;
        return s >= 3600 ? String.format("%d:%02d:%02d", s / 3600, s / 60 % 60, s % 60)
                : String.format("%d:%02d", s / 60, s % 60);
    }

    private void note(String text) {
        log.info(text);
        synchronized (recent) {
            recent.addFirst(text);
            while (recent.size() > 15) {
                recent.removeLast();
            }
        }
        listeners.forEach(Runnable::run);
    }

    public List<String> getRecent() {
        synchronized (recent) {
            return new ArrayList<>(recent);
        }
    }

    public String progress() {
        return running ? sent + "/" + total + " tapahtumaa lähetetty" : "pysähdyksissä";
    }

    public Runnable addListener(Runnable listener) {
        listeners.add(listener);
        return () -> listeners.remove(listener);
    }
}
