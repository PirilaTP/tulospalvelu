package fi.pirila.demo;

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
import java.util.PriorityQueue;
import java.util.Set;
import java.util.concurrent.ConcurrentHashMap;
import java.util.concurrent.CopyOnWriteArrayList;
import java.util.concurrent.TimeUnit;

/**
 * Simulates the competitors: a workstation SI, connected to MA like any other,
 * sends their times as they happen and now and then a status. What is sent
 * comes from {@link #plan}: {@link IndividualSimulator} for an individual
 * competition, {@link RelaySimulator} for a relay.
 *
 * <p>Runs in real time against the start times in the data, or paced (one
 * event every N seconds, in time order).
 */
public abstract class Simulator {

    private static final Logger log = LoggerFactory.getLogger(Simulator.class);

    /** Sends one event over the connection to MA. */
    protected interface Send {
        void to(TulospalveluConnection connection) throws Exception;
    }

    /** Writes one event straight into a KILP.DAT (prefill; no program has it open). */
    protected interface Write {
        void to(Path kilpDat) throws IOException;
    }

    /** Whether the event still applies: a visitor may have dealt with it already. */
    protected interface Check {
        boolean open(Path kilpDat) throws IOException;
    }

    /** A message to send at a clock time (epoch ms); {@code key} identifies it across restarts. */
    protected record Event(long at, String key, String text, Send send, Write write, Check check) {
    }

    protected final Path maData;
    private final String host;
    private final int peerPort;
    private final int localPort;
    private final Deque<String> recent = new ArrayDeque<>();
    private final List<Runnable> listeners = new CopyOnWriteArrayList<>();

    /** Events already written into the data by a reset (prefill). */
    private final Set<String> done = ConcurrentHashMap.newKeySet();
    private volatile boolean running;
    private volatile int sent;
    private volatile int total;
    private EventLoopGroup group;
    private Channel channel;
    private Thread worker;

    protected Simulator(Path maData, String host, int peerPort, int localPort) {
        this.maData = maData;
        this.host = host;
        this.peerPort = peerPort;
        this.localPort = localPort;
    }

    /** All events of the competition in time order (the same every time). */
    protected abstract List<Event> plan() throws IOException;

    /** The connection of SI to MA. */
    protected abstract TulospalveluConnection connection(String host, int port) throws IOException;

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
        PriorityQueue<Event> events = new PriorityQueue<>(Comparator.comparingLong(Event::at));
        for (Event e : plan()) {
            if (!done.contains(e.key())) {
                events.add(e);
            }
        }
        total = events.size();
        sent = 0;

        TulospalveluConnection connection = connection(host, peerPort);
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
        Path kilp = maData.resolve("KILP.DAT");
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
                e.send().to(connection);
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

    private static boolean stillOpen(Path kilp, Event e) {
        try {
            return e.check().open(kilp);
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
        for (Event e : plan()) {
            if (e.at() > now) {
                break;
            }
            for (Path f : kilpFiles) {
                e.write().to(f);
            }
            done.add(e.key());
            count++;
        }
        note("Kelattu nykyhetkeen: " + count + " tapahtumaa kirjoitettu valmiiksi.");
        return count;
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

    /**
     * A random source per competitor or team. Mixed: java.util.Random's first
     * values of nearby seeds are correlated, which would put e.g. every "did
     * not start" in the same few classes.
     */
    protected static java.util.Random random(long seed) {
        long z = seed * 0x9E3779B97F4A7C15L;
        z = (z ^ (z >>> 30)) * 0xBF58476D1CE4E5B9L;
        z = (z ^ (z >>> 27)) * 0x94D049BB133111EBL;
        return new java.util.Random(z ^ (z >>> 31));
    }

    /** Epoch ms of a time in ms from t0 today. */
    protected static long clock(int msFromT0) {
        LocalDateTime t = LocalDate.now().atStartOfDay().plusNanos((long) (msFromT0 + DemoData.T0_MS) * 1_000_000);
        return t.atZone(ZoneId.systemDefault()).toInstant().toEpochMilli();
    }

    protected static String time(long epochMs) {
        LocalTime t = LocalDateTime.ofInstant(java.time.Instant.ofEpochMilli(epochMs), ZoneId.systemDefault())
                .toLocalTime().withNano(0);
        return t.toString();
    }

    protected static String duration(int ms) {
        int s = ms / 1000;
        return s >= 3600 ? String.format("%d:%02d:%02d", s / 3600, s / 60 % 60, s % 60)
                : String.format("%d:%02d", s / 60, s % 60);
    }

    protected void note(String text) {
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
