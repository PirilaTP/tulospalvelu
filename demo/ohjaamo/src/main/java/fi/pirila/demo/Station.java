package fi.pirila.demo;

import com.pty4j.PtyProcess;
import com.pty4j.PtyProcessBuilder;

import java.io.IOException;
import java.io.InputStreamReader;
import java.io.OutputStream;
import java.io.Reader;
import java.nio.charset.StandardCharsets;
import java.nio.file.Path;
import java.util.HashMap;
import java.util.List;
import java.util.Map;
import java.util.concurrent.CopyOnWriteArrayList;
import java.util.concurrent.Executors;
import java.util.concurrent.ScheduledExecutorService;
import java.util.concurrent.TimeUnit;
import java.util.function.Consumer;

/**
 * One HkMaali workstation on a pseudo terminal. Its screen output goes to every
 * listener (the browser terminals that show it); keys come from the one viewer
 * that has the turn ({@link #takeTurn}).
 */
public class Station {

    /** The console of HkMaali is 80 x 50; a smaller terminal shows only part of it. */
    public static final int COLUMNS = 80;
    public static final int ROWS = 50;
    /** A viewer that types nothing for this long loses the turn. */
    private static final long TURN_IDLE_MS = 3 * 60_000;

    /**
     * Questions HkMaali asks when it starts, and the answers that take it to the
     * main menu (as IT/jbang/Harness.java answers them). Answered only during
     * the first seconds after a start, so a visitor is never second-guessed.
     */
    private static final String[][] STARTUP_ANSWERS = {
            {"H)yväksy valinnat", "H"},
            {"<Return>: hyväksy valinnat", "\r"},      // ViestiMaali
            // A restart on existing data: keep the messages not yet sent.
            {"T)uhoa", "S"},                            // ASCII: the screen may split "ä"
            {"J)atka ilman", "J"},
            {"Vahvista kilpailup", "\r"},
            {"Paina Enter", "\r"},
    };
    private static final long STARTUP_WINDOW_MS = 30_000;
    /**
     * Output is passed on at most this often, gathered into one piece: one push
     * to the browsers instead of one for every small write of the program.
     */
    private static final long FLUSH_MS = 25;
    private static final ScheduledExecutorService FLUSHER = Executors.newSingleThreadScheduledExecutor(r -> {
        Thread t = new Thread(r, "pty-flush");
        t.setDaemon(true);
        return t;
    });

    private final String name;
    private final String role;
    private volatile Path executable;
    private final Path directory;
    private final List<Consumer<String>> listeners = new CopyOnWriteArrayList<>();
    private final List<Runnable> turnListeners = new CopyOnWriteArrayList<>();

    private final StringBuilder screenTail = new StringBuilder();
    private final StringBuilder pending = new StringBuilder();
    private volatile PtyProcess process;
    private volatile Object turn;
    private volatile String turnName;
    private volatile long lastInput;

    public Station(String name, String role, Path executable, Path directory) {
        this.name = name;
        this.role = role;
        this.executable = executable;
        this.directory = directory;
        FLUSHER.scheduleWithFixedDelay(this::flush, FLUSH_MS, FLUSH_MS, TimeUnit.MILLISECONDS);
    }

    private void flush() {
        String out;
        synchronized (pending) {
            if (pending.isEmpty()) {
                return;
            }
            out = pending.toString();
            pending.setLength(0);
        }
        for (Consumer<String> l : listeners) {
            l.accept(out);
        }
    }

    public String getName() {
        return name;
    }

    public String getRole() {
        return role;
    }

    /** HkMaali or ViestiMaali (JukMaali); takes effect at the next start. */
    public void setExecutable(Path executable) {
        this.executable = executable;
    }

    public Path getDirectory() {
        return directory;
    }

    public boolean isRunning() {
        PtyProcess p = process;
        return p != null && p.isAlive();
    }

    public synchronized void start() throws IOException {
        if (isRunning()) {
            return;
        }
        Map<String, String> env = new HashMap<>(System.getenv());
        env.put("TERM", "xterm-256color");
        env.put("LANG", "C.UTF-8");
        PtyProcess p = new PtyProcessBuilder(new String[]{executable.toString()})
                .setDirectory(directory.toString())
                .setEnvironment(env)
                .setInitialColumns(COLUMNS)
                .setInitialRows(ROWS)
                .start();
        synchronized (screenTail) {
            screenTail.setLength(0);
        }
        process = p;
        Thread reader = new Thread(() -> pump(p), "pty-" + name);
        reader.setDaemon(true);
        reader.start();
    }

    public synchronized void stop() {
        PtyProcess p = process;
        process = null;
        if (p != null) {
            p.destroy();
            try {
                if (!p.waitFor(5, java.util.concurrent.TimeUnit.SECONDS)) {
                    p.destroyForcibly();
                }
            } catch (InterruptedException e) {
                Thread.currentThread().interrupt();
            }
        }
        broadcast("\r\n\u001b[0m[" + name + " pysäytetty]\r\n");
    }

    private void pump(PtyProcess p) {
        long started = System.currentTimeMillis();
        StringBuilder startupTail = new StringBuilder();
        boolean[] answered = new boolean[STARTUP_ANSWERS.length];
        char[] buf = new char[8192];
        try (Reader in = new InputStreamReader(p.getInputStream(), StandardCharsets.UTF_8)) {
            int n;
            while ((n = in.read(buf)) > 0) {
                String chunk = new String(buf, 0, n);
                broadcast(chunk);
                synchronized (screenTail) {
                    screenTail.append(chunk);
                    if (screenTail.length() > 16000) {
                        screenTail.delete(0, screenTail.length() - 16000);
                    }
                    screenTail.notifyAll();
                }
                if (System.currentTimeMillis() - started < STARTUP_WINDOW_MS) {
                    startupTail.append(chunk);
                    if (startupTail.length() > 4000) {
                        startupTail.delete(0, startupTail.length() - 4000);
                    }
                    for (int i = 0; i < STARTUP_ANSWERS.length; i++) {
                        int at = startupTail.indexOf(STARTUP_ANSWERS[i][0]);
                        if (at >= 0 && !answered[i]) {
                            answered[i] = true;
                            startupTail.delete(0, at + STARTUP_ANSWERS[i][0].length());
                            send(STARTUP_ANSWERS[i][1]);
                        }
                    }
                }
            }
        } catch (IOException e) {
            // The process ended.
        }
        if (process == p) {
            broadcast("\r\n\u001b[0m[" + name + " päättyi]\r\n");
        }
    }

    private void broadcast(String chunk) {
        synchronized (pending) {
            pending.append(chunk);
        }
    }

    private void send(String keys) {
        PtyProcess p = process;
        if (p == null) {
            return;
        }
        try {
            OutputStream out = p.getOutputStream();
            out.write(keys.getBytes(StandardCharsets.UTF_8));
            out.flush();
        } catch (IOException e) {
            // The process is gone; the reader reports it.
        }
    }

    /**
     * Waits until the program has shown one of the texts (e.g. its main menu) since it
     * was started. False if it did not within the time.
     */
    public boolean awaitText(long timeoutMs, String... texts) throws InterruptedException {
        long end = System.currentTimeMillis() + timeoutMs;
        synchronized (screenTail) {
            while (java.util.Arrays.stream(texts).noneMatch(t -> screenTail.indexOf(t) >= 0)) {
                long left = end - System.currentTimeMillis();
                if (left <= 0) {
                    return false;
                }
                screenTail.wait(left);
            }
            return true;
        }
    }

    /** Keys from a viewer: passed on only if the viewer has the turn. */
    public void type(Object viewer, String keys) {
        if (viewer != null && viewer == turn) {
            lastInput = System.currentTimeMillis();
            send(keys);
        }
    }

    /** Gives the turn to a viewer, taking it from whoever had it. */
    public void takeTurn(Object viewer, String viewerName) {
        turn = viewer;
        turnName = viewerName;
        lastInput = System.currentTimeMillis();
        turnListeners.forEach(Runnable::run);
    }

    public void releaseTurn(Object viewer) {
        if (turn == viewer) {
            turn = null;
            turnName = null;
            turnListeners.forEach(Runnable::run);
        }
    }

    public boolean hasTurn(Object viewer) {
        return turn != null && turn == viewer;
    }

    public String getTurnName() {
        return turnName;
    }

    /** Called periodically: an idle viewer loses the turn. */
    public void expireTurn() {
        if (turn != null && System.currentTimeMillis() - lastInput > TURN_IDLE_MS) {
            turn = null;
            turnName = null;
            turnListeners.forEach(Runnable::run);
        }
    }

    /**
     * Makes HkMaali draw its whole screen again (posix/terminal.cpp redraws on
     * SIGWINCH), so that a viewer who has just opened the page sees it.
     */
    public void redraw() {
        PtyProcess p = process;
        if (p == null) {
            return;
        }
        try {
            new ProcessBuilder("kill", "-WINCH", Long.toString(p.pid())).start();
        } catch (IOException e) {
            // No redraw: the screen fills in as it changes.
        }
    }

    public Runnable addListener(Consumer<String> listener) {
        listeners.add(listener);
        return () -> listeners.remove(listener);
    }

    public Runnable addTurnListener(Runnable listener) {
        turnListeners.add(listener);
        return () -> turnListeners.remove(listener);
    }
}
