///usr/bin/env jbang "$0" "$@" ; exit $?
//JAVA 21

// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see TPsource/V52/Tp/RestApp.h.

/*
 * REST API load test: simulates the traffic of end users (commentators and
 * spectators using CIS-like clients) against HkKisaWin or ViestiWin, directly
 * or through the Caddy proxy (requirements V-KUO-3..6, V-PRX-9, V-SUO-2;
 * doc/rest-api-toteutus.md 9.10, 10.10). The operations of phases 2 and 3,
 * and the result documents of phase 4 (V-KUO-3a, V-KUO-5a).
 *
 * Clients (each a virtual thread on a fixed schedule):
 *   --standings 50     class standings once a second, each its own class (and
 *                      leg); every third with splits=all; If-None-Match with
 *                      the last ETag
 *   --same-class       all standings clients on the largest class (worst case)
 *   --passings 5       control passings once a second, since = last seq
 *   --competitors 5    one competitor (relay: team leg) every 2 s, If-None-Match
 *   --search 1         a name search every 5 s
 *   --safety 5         safety picture once a second: summary, and in a relay
 *                      every other request the changeover (role safety)
 *   --websocket 10     WebSocket clients, each subscribed to one control
 *                      (the finish and the controls in turn); counts the
 *                      events, gaps and closes (V-WS-1..7)
 *   --documents 5      a result list every 10 s: a random class (relay: class
 *                      and leg; --same-class: the largest class) as HTML,
 *                      JSON or PDF (V-KUO-3a)
 *   --iof 1            the IOF XML of the whole competition every 60 s
 *                      A document answer is "cached" when its X-Result-Version
 *                      was already returned for the same path, "new" otherwise
 *                      (built for this request or after a change). Build and
 *                      lock times come from /api/v1/status/api (documents).
 * Run:
 *   --base http://127.0.0.1:8080   API (or the proxy, e.g. http://127.0.0.1:8090)
 *   --duration 120 --warmup 10     seconds; the warm-up is not measured
 *   --ops-key <key>                operations key for /api/v1/status/api
 *   --safety-key <key>             safety key for /api/v1/safety/*
 *   --pid <pid>                    program process for CPU and memory
 *   --label <text> --report <file> Markdown report (Tests/load/results/)
 *
 * Exit code 0 when every acceptance limit holds, 1 otherwise, 2 on setup errors.
 */

import java.io.IOException;
import java.net.URI;
import java.net.URLEncoder;
import java.net.http.HttpClient;
import java.net.http.HttpRequest;
import java.net.http.HttpResponse;
import java.net.http.WebSocket;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.time.Duration;
import java.time.LocalDateTime;
import java.time.format.DateTimeFormatter;
import java.util.*;
import java.util.concurrent.*;
import java.util.concurrent.atomic.AtomicLong;
import java.util.regex.Matcher;
import java.util.regex.Pattern;

public class LoadTest {

    // ---------------------------------------------------------- options
    String base = "http://127.0.0.1:8080", opsKey = "", safetyKey = "", label = "", report = "", profile = "direct";
    int duration = 120, warmup = 10, standings = 50, passings = 5, competitors = 5, search = 1, safety = 5,
            websocket = 10, documents = 5, iof = 1;
    boolean sameClass = false;
    String stream = "";   // report of ResultStream.java running at the same time
    long pid = 0;

    // ------------------------------------------------------------ state
    HttpClient http;
    boolean relay;
    final List<String> classes = new ArrayList<>();
    final List<Integer> legs = new ArrayList<>();
    final List<Integer> classSize = new ArrayList<>();
    final List<String> controls = new ArrayList<>();
    int registered;
    volatile long measureFrom, stopAt;

    static final class Stats {
        final List<Long> micros = Collections.synchronizedList(new ArrayList<>());
        final AtomicLong ok = new AtomicLong(), notModified = new AtomicLong(), errors = new AtomicLong();
        final ConcurrentHashMap<String, AtomicLong> errorKinds = new ConcurrentHashMap<>();
    }
    final Map<String, Stats> stats = new ConcurrentSkipListMap<>();

    public static void main(String[] args) throws Exception {
        LoadTest t = new LoadTest();
        try {
            t.parse(args);
            t.discover();
        } catch (Exception e) {
            System.err.println("setup failed: " + e.getMessage());
            System.exit(2);
        }
        System.exit(t.run() ? 0 : 1);
    }

    void parse(String[] a) {
        for (int i = 0; i < a.length; i++) {
            String v = i + 1 < a.length ? a[i + 1] : "";
            switch (a[i]) {
                case "--base" -> { base = v.replaceAll("/+$", ""); i++; }
                case "--duration" -> { duration = Integer.parseInt(v); i++; }
                case "--warmup" -> { warmup = Integer.parseInt(v); i++; }
                case "--standings" -> { standings = Integer.parseInt(v); i++; }
                case "--passings" -> { passings = Integer.parseInt(v); i++; }
                case "--competitors" -> { competitors = Integer.parseInt(v); i++; }
                case "--search" -> { search = Integer.parseInt(v); i++; }
                case "--safety" -> { safety = Integer.parseInt(v); i++; }
                case "--websocket" -> { websocket = Integer.parseInt(v); i++; }
                case "--documents" -> { documents = Integer.parseInt(v); i++; }
                case "--iof" -> { iof = Integer.parseInt(v); i++; }
                case "--safety-key" -> { safetyKey = v; i++; }
                case "--same-class" -> sameClass = true;
                case "--stream" -> { stream = v; i++; }
                case "--ops-key" -> { opsKey = v; i++; }
                case "--pid" -> { pid = Long.parseLong(v); i++; }
                case "--label" -> { label = v; i++; }
                case "--report" -> { report = v; i++; }
                case "--profile" -> { profile = v; i++; }
                default -> throw new IllegalArgumentException("unknown argument " + a[i]);
            }
        }
    }

    // ------------------------------------------------------------ HTTP

    record Answer(int status, String body, String etag, String version) {}

    Answer get(String path, String key, String etag) throws IOException, InterruptedException {
        HttpRequest.Builder b = HttpRequest.newBuilder(URI.create(base + path)).timeout(Duration.ofSeconds(30))
                .header("Accept", path.startsWith("/api/v1/results") ? "*/*" : "application/json");
        if (key != null && !key.isEmpty()) b.header("Authorization", "Bearer " + key);
        if (etag != null) b.header("If-None-Match", etag);
        HttpResponse<String> r = http.send(b.GET().build(), HttpResponse.BodyHandlers.ofString(StandardCharsets.ISO_8859_1));
        // ISO-8859-1 keeps every byte (PDF); JSON answers are re-decoded as UTF-8.
        String body = r.body();
        if (!path.startsWith("/api/v1/results"))
            body = new String(body.getBytes(StandardCharsets.ISO_8859_1), StandardCharsets.UTF_8);
        return new Answer(r.statusCode(), body, r.headers().firstValue("ETag").orElse(null),
                r.headers().firstValue("X-Result-Version").orElse(null));
    }

    /** One measured request; returns the answer or null on failure. */
    Answer timed(String group, String path, String etag) { return timed(group, path, etag, null); }

    Answer timed(String group, String path, String etag, String key) {
        long t0 = System.nanoTime();
        Answer a = null;
        String error = null;
        try {
            a = get(path, key, etag);
            if (a.status != 200 && a.status != 304) error = "HTTP " + a.status;
        } catch (Exception e) {
            error = e.getClass().getSimpleName();
        }
        long us = (System.nanoTime() - t0) / 1000;
        if (System.currentTimeMillis() >= measureFrom) {
            Stats s = stats.computeIfAbsent(group, k -> new Stats());
            s.micros.add(us);
            if (error != null) {
                s.errors.incrementAndGet();
                s.errorKinds.computeIfAbsent(error, k -> new AtomicLong()).incrementAndGet();
            } else if (a.status == 304) s.notModified.incrementAndGet();
            else s.ok.incrementAndGet();
        }
        return error == null ? a : null;
    }

    /** Versions already returned per document path: an answer with one of them was cached. */
    final ConcurrentHashMap<String, Set<String>> docVersions = new ConcurrentHashMap<>();
    final List<Long> cachedDocMicros = Collections.synchronizedList(new ArrayList<>());

    /** One measured document request; the group is "doc <format> cached|new". */
    void timedDoc(String format, String path) {
        long t0 = System.nanoTime();
        Answer a = null;
        String error = null;
        try {
            a = get(path, null, null);
            if (a.status != 200) error = "HTTP " + a.status;
        } catch (Exception e) {
            error = e.getClass().getSimpleName();
        }
        long us = (System.nanoTime() - t0) / 1000;
        boolean cached = false;
        if (error == null && a.version != null)
            cached = !docVersions.computeIfAbsent(path, k -> ConcurrentHashMap.newKeySet()).add(a.version);
        if (System.currentTimeMillis() < measureFrom) return;
        String group = "doc " + format + (error != null ? "" : cached ? " cached" : " new");
        Stats s = stats.computeIfAbsent(group, k -> new Stats());
        s.micros.add(us);
        if (error != null) {
            s.errors.incrementAndGet();
            s.errorKinds.computeIfAbsent(error, k -> new AtomicLong()).incrementAndGet();
        } else {
            s.ok.incrementAndGet();
            if (cached) cachedDocMicros.add(us);
        }
    }

    static String enc(String s) { return URLEncoder.encode(s, StandardCharsets.UTF_8).replace("+", "%20"); }

    static List<String> all(String json, String regex) {
        List<String> out = new ArrayList<>();
        Matcher m = Pattern.compile(regex).matcher(json);
        while (m.find()) out.add(m.group(1));
        return out;
    }

    /** The object of field in json ("" if absent): {"field":{...}}. */
    static String section(String json, String field) {
        int i = json.indexOf("\"" + field + "\":{");
        if (i < 0) return "";
        int end = json.indexOf('}', i);
        return end < 0 ? "" : json.substring(i, end + 1);
    }

    static long num(String json, String field) {
        Matcher m = Pattern.compile("\"" + field + "\":(-?\\d+)").matcher(json);
        return m.find() ? Long.parseLong(m.group(1)) : -1;
    }

    // -------------------------------------------------------- discovery

    void discover() throws Exception {
        http = HttpClient.newBuilder().version(HttpClient.Version.HTTP_1_1)
                .connectTimeout(Duration.ofSeconds(5)).executor(Executors.newVirtualThreadPerTaskExecutor()).build();
        Answer v = get("/api/version", null, null);
        if (v.status != 200) throw new IOException("/api/version: HTTP " + v.status);
        relay = v.body.contains("\"domain\":\"relay\"");
        Answer c = get("/api/v1/classes", null, null);
        if (c.status != 200) throw new IOException("/api/v1/classes: HTTP " + c.status);
        // Class items: {"id":..,"name":"K001",...,"entries":30,...,"legs":3|null,...}
        Matcher m = Pattern.compile("\\{\"id\":\\d+,\"name\":\"([^\"]+)\"(.*?)\\}(?=,\\{\"id\"|\\])").matcher(
                c.body.substring(c.body.indexOf("\"classes\":")));
        while (m.find()) {
            classes.add(m.group(1));
            Matcher e = Pattern.compile("\"entries\":(\\d+)").matcher(m.group(2));
            classSize.add(e.find() ? Integer.parseInt(e.group(1)) : 0);
            Matcher l = Pattern.compile("\"legs\":(\\d+)").matcher(m.group(2));
            legs.add(l.find() ? Integer.parseInt(l.group(1)) : 1);
        }
        if (classes.isEmpty()) throw new IOException("no classes");
        Answer k = get("/api/v1/controls", null, null);
        controls.addAll(all(k.body, "\\{\"code\":\"(\\d+)\""));
        Answer s = get("/api/v1/status", opsKey, null);
        registered = (int) Math.max(num(s.body, "registered"), 1);
    }

    // -------------------------------------------------------- WebSocket

    /** One WebSocket client (V-WS-1..7): subscribes to one control and counts. */
    final class WsClient implements WebSocket.Listener {
        final String control;
        final StringBuilder part = new StringBuilder();
        final AtomicLong events = new AtomicLong(), gaps = new AtomicLong(), errors = new AtomicLong();
        volatile boolean subscribed, closedByServer, closing;
        volatile int closeCode;
        volatile String failure;
        WebSocket ws;
        WsClient(String control) { this.control = control; }

        void open() {
            String url = base.replaceFirst("^http", "ws") + "/api/v1/ws";
            try {
                ws = http.newWebSocketBuilder().subprotocols("tulospalvelu.v1").connectTimeout(Duration.ofSeconds(10))
                        .buildAsync(URI.create(url), this).get(15, TimeUnit.SECONDS);
            } catch (Exception e) {
                failure = "connect: " + e.getClass().getSimpleName();
            }
        }

        @Override public void onOpen(WebSocket w) {
            w.sendText("{\"op\":\"subscribe\",\"controls\":[\"" + control + "\"],\"types\":[\"passing\"]}", true);
            w.request(1);
        }

        @Override public CompletionStage<?> onText(WebSocket w, CharSequence data, boolean last) {
            part.append(data);
            if (last) {
                String m = part.toString();
                part.setLength(0);
                if (m.startsWith("{\"type\":\"subscribed\"")) subscribed = true;
                else if (m.startsWith("{\"type\":\"gap\"")) gaps.incrementAndGet();
                else if (m.startsWith("{\"type\":\"error\"")) errors.incrementAndGet();
                else if (m.startsWith("{\"seq\":") && System.currentTimeMillis() >= measureFrom) events.incrementAndGet();
            }
            w.request(1);
            return null;
        }

        @Override public CompletionStage<?> onClose(WebSocket w, int status, String reason) {
            if (!closing) {
                closedByServer = true;
                closeCode = status;
            }
            return null;
        }

        @Override public void onError(WebSocket w, Throwable e) {
            if (failure == null) failure = e.getClass().getSimpleName();
        }

        void close() {
            closing = true;
            if (ws != null && !ws.isOutputClosed()) {
                try { ws.sendClose(WebSocket.NORMAL_CLOSURE, "done").get(5, TimeUnit.SECONDS); } catch (Exception ignored) { }
            }
        }
    }

    final List<WsClient> wsClients = new ArrayList<>();

    // ---------------------------------------------------------- clients

    interface Step { void run() throws Exception; }

    /** Runs step every periodMs from offsetMs until stopAt. */
    Thread loop(String name, long periodMs, long offsetMs, Step step) {
        return Thread.ofVirtual().name(name).start(() -> {
            long next = System.currentTimeMillis() + offsetMs;
            while (true) {
                long now = System.currentTimeMillis();
                if (next >= stopAt) return;
                if (next > now) {
                    try { Thread.sleep(next - now); } catch (InterruptedException e) { return; }
                }
                try { step.run(); } catch (Exception ignored) { }
                next += periodMs;
                // A client that falls behind skips ticks instead of bursting.
                if (next < System.currentTimeMillis()) next = System.currentTimeMillis() + periodMs;
            }
        });
    }

    int largestClass() {
        int best = 0;
        for (int i = 1; i < classSize.size(); i++) if (classSize.get(i) > classSize.get(best)) best = i;
        return best;
    }

    String classPath(int c, int leg, String what) {
        String p = "/api/v1/classes/" + enc(classes.get(c));
        return relay ? p + "/legs/" + leg + "/" + what : p + "/" + what;
    }

    boolean run() throws Exception {
        String before = opsKey.isEmpty() ? "" : get("/api/v1/status/api", opsKey, null).body;
        Proc p0 = proc();
        long start = System.currentTimeMillis();
        measureFrom = start + warmup * 1000L;
        stopAt = measureFrom + duration * 1000L;
        Random rnd = new Random(7);
        List<Thread> threads = new ArrayList<>();

        for (int i = 0; i < standings; i++) {
            int c = sameClass ? largestClass() : i % classes.size();
            int leg = relay ? 1 + (i / classes.size()) % Math.max(1, legs.get(c)) : 1;
            boolean splits = i % 3 == 0;
            String path = classPath(c, leg, "standings") + (splits ? "?splits=all" : "");
            String group = splits ? "standings+splits" : "standings";
            String[] etag = {null};
            threads.add(loop("standings-" + i, 1000, rnd.nextInt(1000), () -> {
                Answer a = timed(group, path, etag[0]);
                if (a != null && a.etag != null) etag[0] = a.etag;
            }));
        }
        for (int i = 0; i < passings; i++) {
            String code = controls.isEmpty() || i == 0 ? "finish" : controls.get(i % controls.size());
            long[] since = {0};
            threads.add(loop("passings-" + i, 1000, rnd.nextInt(1000), () -> {
                Answer a = timed("passings", "/api/v1/controls/" + code + "/passings?limit=50"
                        + (since[0] > 0 ? "&since=" + since[0] : ""), null);
                if (a != null) since[0] = Math.max(since[0], num(a.body, "last_seq"));
            }));
        }
        for (int i = 0; i < competitors; i++) {
            Random r = new Random(100 + i);
            Map<String, String> etags = new ConcurrentHashMap<>();
            threads.add(loop("competitor-" + i, 2000, rnd.nextInt(2000), () -> {
                int bib = 1 + r.nextInt(registered);
                String path = relay ? "/api/v1/teams/" + bib + "/legs/" + (1 + r.nextInt(3)) : "/api/v1/competitors/" + bib;
                Answer a = timed(relay ? "team leg" : "competitor", path, etags.get(path));
                if (a != null && a.etag != null) etags.put(path, a.etag);
            }));
        }
        String[] names = {"aalto", "berg", "virtanen", "laine", "kallio", "nieminen"};
        for (int i = 0; i < search; i++) {
            Random r = new Random(200 + i);
            threads.add(loop("search-" + i, 5000, rnd.nextInt(5000), () ->
                    timed("search", "/api/v1/competitors?name=" + names[r.nextInt(names.length)], null)));
        }
        for (int i = 0; i < safety; i++) {
            int[] n = {i};
            threads.add(loop("safety-" + i, 1000, rnd.nextInt(1000), () -> {
                boolean changeover = relay && (n[0]++ % 2 == 1);
                timed(changeover ? "safety/changeover" : "safety/summary",
                        changeover ? "/api/v1/safety/changeover" : "/api/v1/safety/summary", null, safetyKey);
            }));
        }
        String[] formats = {"html", "json", "pdf"};
        for (int i = 0; i < documents; i++) {
            Random r = new Random(300 + i);
            threads.add(loop("documents-" + i, 10000, rnd.nextInt(10000), () -> {
                int c = sameClass ? largestClass() : r.nextInt(classes.size());
                String f = formats[r.nextInt(formats.length)];
                String p = "/api/v1/results/classes/" + enc(classes.get(c));
                if (relay) p += "/legs/" + (1 + r.nextInt(Math.max(1, legs.get(c))));
                timedDoc(f, p + "." + f);
            }));
        }
        for (int i = 0; i < iof; i++)
            threads.add(loop("iof-" + i, 60000, rnd.nextInt(5000), () -> timedDoc("iof", "/api/v1/results/iof.xml")));
        for (int i = 0; i < websocket; i++) {
            String code = controls.isEmpty() || i % (controls.size() + 1) == 0 ? "finish"
                    : controls.get((i - 1) % controls.size());
            WsClient c = new WsClient(code);
            wsClients.add(c);
            c.open();
        }
        System.out.printf("%d clients and %d WebSocket clients, warm-up %d s, measuring %d s against %s%n",
                threads.size(), wsClients.size(), warmup, duration, base);
        for (Thread t : threads) t.join();
        for (WsClient c : wsClients) c.close();
        Proc p1 = proc();
        String after = opsKey.isEmpty() ? "" : get("/api/v1/status/api", opsKey, null).body;
        return report(before, after, p0, p1);
    }

    // ------------------------------------------------------ measurements

    record Proc(double cpuSeconds, long workingSetKb) {}

    Proc proc() {
        if (pid <= 0) return null;
        double cpu = ProcessHandle.of(pid).flatMap(h -> h.info().totalCpuDuration())
                .map(d -> d.toMillis() / 1000.0).orElse(-1.0);
        long ws = -1;
        try {
            Process p = new ProcessBuilder("tasklist", "/FI", "PID eq " + pid, "/FO", "CSV", "/NH").start();
            // CSV in the OEM code page; the thousands separator depends on the
            // locale (space, no-break space, dot or comma): keep the digits only.
            String line = new String(p.getInputStream().readAllBytes(), StandardCharsets.ISO_8859_1);
            Matcher m = Pattern.compile("\"(\\d[^\"]*?)\\s*K\"").matcher(line);
            if (m.find()) ws = Long.parseLong(m.group(1).replaceAll("[^\\d]", ""));
        } catch (IOException ignored) { }
        return new Proc(cpu, ws);
    }

    static long pct(List<Long> sorted, double p) {
        if (sorted.isEmpty()) return 0;
        int i = (int) Math.ceil(p / 100.0 * sorted.size()) - 1;
        return sorted.get(Math.max(0, Math.min(i, sorted.size() - 1)));
    }

    static String ms(long micros) { return String.format(Locale.ROOT, "%.1f", micros / 1000.0); }

    boolean report(String before, String after, Proc p0, Proc p1) throws IOException {
        StringBuilder r = new StringBuilder();
        String when = LocalDateTime.now().format(DateTimeFormatter.ofPattern("yyyy-MM-dd HH:mm"));
        r.append("# REST API load test").append(label.isEmpty() ? "" : ": " + label).append("\n\n");
        r.append("| | |\n|---|---|\n");
        r.append("| Time | ").append(when).append(" |\n");
        r.append("| API | ").append(base).append(" (").append(profile).append(") |\n");
        r.append("| Domain | ").append(relay ? "relay" : "individual").append(", ").append(classes.size())
                .append(" classes, ").append(registered).append(relay ? " teams" : " competitors").append(" |\n");
        r.append("| Clients | ").append(standings).append(" standings").append(sameClass ? " (all on the largest class)" : "")
                .append(", ").append(passings).append(" passings, ").append(competitors).append(" competitor, ")
                .append(search).append(" search, ").append(safety).append(" safety, ").append(websocket)
                .append(" WebSocket, ").append(documents).append(" documents, ").append(iof).append(" IOF XML |\n");
        r.append("| Measured | ").append(duration).append(" s after ").append(warmup).append(" s warm-up |\n\n");

        r.append("## Response times (ms)\n\n");
        r.append("| Operation | Requests | 200 | 304 | Errors | Median | 95 % | 99 % | Max |\n");
        r.append("|---|--:|--:|--:|--:|--:|--:|--:|--:|\n");
        long errors = 0;
        long standingsP95 = 0, safetyP95 = -1;
        for (var e : stats.entrySet()) {
            Stats s = e.getValue();
            List<Long> l;
            synchronized (s.micros) { l = new ArrayList<>(s.micros); }
            Collections.sort(l);
            errors += s.errors.get();
            if (e.getKey().startsWith("standings")) standingsP95 = Math.max(standingsP95, pct(l, 95));
            if (e.getKey().equals("safety/summary")) safetyP95 = pct(l, 95);
            r.append("| ").append(e.getKey()).append(" | ").append(l.size()).append(" | ").append(s.ok.get())
                    .append(" | ").append(s.notModified.get()).append(" | ").append(s.errors.get()).append(" | ")
                    .append(ms(pct(l, 50))).append(" | ").append(ms(pct(l, 95))).append(" | ")
                    .append(ms(pct(l, 99))).append(" | ").append(ms(l.isEmpty() ? 0 : l.get(l.size() - 1))).append(" |\n");
            for (var k : s.errorKinds.entrySet())
                r.append("| &nbsp;&nbsp;").append(k.getKey()).append(" | ").append(k.getValue().get()).append(" | | | | | | | |\n");
        }

        long wsBad = 0;
        if (!wsClients.isEmpty()) {
            r.append("\n## WebSocket clients (V-WS-1..7)\n\n");
            r.append("| Control | Subscribed | Events | Gaps | Errors | Closed by server | Failure |\n|---|---|--:|--:|--:|---|---|\n");
            for (WsClient c : wsClients) {
                boolean bad = !c.subscribed || c.closedByServer || c.failure != null || c.errors.get() > 0;
                if (bad) wsBad++;
                r.append("| ").append(c.control).append(" | ").append(c.subscribed ? "yes" : "NO").append(" | ")
                        .append(c.events.get()).append(" | ").append(c.gaps.get()).append(" | ").append(c.errors.get())
                        .append(" | ").append(c.closedByServer ? "yes (" + c.closeCode + ")" : "no").append(" | ")
                        .append(c.failure == null ? "" : c.failure).append(" |\n");
            }
            r.append("\nEvents are counted during the measurement only.\n");
        }

        long lockMax = -1;
        if (!after.isEmpty()) {
            r.append("\n## Read models and cache (/api/v1/status/api, change during the run)\n\n");
            r.append("| Value | Before | After |\n|---|--:|--:|\n");
            // Field names repeat in other sections (documents, response_cache):
            // read every value from its own section.
            String brm = section(before, "read_models"), arm = section(after, "read_models");
            String brc = section(before, "response_cache"), arc = section(after, "response_cache");
            for (String f : new String[]{"builds", "failures", "stale_answers", "waits", "build_ms_avg", "build_ms_max",
                    "lock_ms_avg", "lock_ms_max", "data_version"})
                r.append("| ").append(f).append(" | ").append(num(brm, f)).append(" | ").append(num(arm, f)).append(" |\n");
            for (String f : new String[]{"hits", "misses", "stores", "evictions", "entries", "bytes"})
                r.append("| cache ").append(f).append(" | ").append(num(brc, f)).append(" | ").append(num(arc, f)).append(" |\n");
            lockMax = num(arm, "lock_ms_max");
            String bm = section(before, "competition_model"), am = section(after, "competition_model");
            if (!am.isEmpty()) {
                r.append("\nCompetition model (V-VM-5): | Value | Before | After |\n|---|--:|--:|\n");
                for (String f : new String[]{"builds", "failures", "rows", "build_ms_last", "build_ms_max", "lock_ms_last", "lock_ms_max"})
                    r.append("| ").append(f).append(" | ").append(num(bm, f)).append(" | ").append(num(am, f)).append(" |\n");
                lockMax = Math.max(lockMax, num(am, "lock_ms_max"));
            }
            String bw = section(before, "websocket"), aw = section(after, "websocket");
            if (!aw.isEmpty()) {
                r.append("\nWebSocket in the program: | Value | Before | After |\n|---|--:|--:|\n");
                for (String f : new String[]{"clients", "opened", "dropped_slow", "messages"})
                    r.append("| ").append(f).append(" | ").append(num(bw, f)).append(" | ").append(num(aw, f)).append(" |\n");
            }
        }
        // Documents (V-KUO-3a, V-KUO-5a): server statistics per format.
        Map<String, long[]> docMax = new TreeMap<>();   // format -> {build_ms_max, lock_ms_max, builds}
        if (!after.isEmpty() && (documents > 0 || iof > 0)) {
            r.append("\n## Documents (/api/v1/status/api documents, after the run)\n\n");
            String[] fields = {"requests", "hits", "stale_answers", "waits", "busy", "timeouts", "builds", "failures",
                    "build_ms_avg", "build_ms_max", "capture_ms_max", "replay_ms_max", "lock_ms_max"};
            r.append("| Format | ").append(String.join(" | ", fields)).append(" |\n|---|");
            for (String f : fields) r.append("--:|");
            r.append("\n");
            for (String fmt : new String[]{"html", "json", "pdf", "iof"}) {
                String s = section(after, fmt);
                if (s.isEmpty()) continue;
                r.append("| ").append(fmt);
                for (String f : fields) r.append(" | ").append(num(s, f));
                r.append(" |\n");
                docMax.put(fmt, new long[]{num(s, "build_ms_max"), num(s, "lock_ms_max"), num(s, "builds")});
            }
            String dc = section(after, "cache");
            r.append("\nDocument cache: ").append(num(dc, "entries")).append(" entries, ").append(num(dc, "bytes"))
                    .append(" / ").append(num(dc, "max_bytes")).append(" bytes, ").append(num(dc, "evictions"))
                    .append(" evictions, ").append(num(dc, "rejected")).append(" rejected. The values count from the")
                    .append(" program start, the warm-up included.\n");
        }
        if (p0 != null && p1 != null) {
            r.append("\n## Program process\n\n");
            double cpu = p1.cpuSeconds - p0.cpuSeconds;
            double wall = (stopAt - (measureFrom - warmup * 1000L)) / 1000.0;
            r.append(String.format(Locale.ROOT, "CPU %.1f s in %.0f s (%.0f %% of one core); working set %d -> %d KB.%n",
                    cpu, wall, 100 * cpu / wall, p0.workingSetKb, p1.workingSetKb));
        }

        r.append("\n## Acceptance (V-KUO-5)\n\n| Limit | Result | |\n|---|---|---|\n");
        boolean ok = true;
        boolean a1 = standingsP95 < 200_000;
        ok &= a1;
        r.append("| standings 95 % < 200 ms | ").append(ms(standingsP95)).append(" ms | ").append(a1 ? "ok" : "FAIL").append(" |\n");
        boolean a2 = errors == 0;
        ok &= a2;
        r.append("| no errors | ").append(errors).append(" | ").append(a2 ? "ok" : "FAIL").append(" |\n");
        if (lockMax >= 0) {
            boolean a3 = lockMax <= 20;
            ok &= a3;
            r.append("| lock held in a build <= 20 ms | ").append(lockMax).append(" ms | ").append(a3 ? "ok" : "FAIL").append(" |\n");
        }
        if (safetyP95 >= 0) {
            boolean a4 = safetyP95 < 300_000;
            ok &= a4;
            r.append("| safety/summary 95 % < 300 ms | ").append(ms(safetyP95)).append(" ms | ").append(a4 ? "ok" : "FAIL").append(" |\n");
        }
        if (!wsClients.isEmpty()) {
            boolean a5 = wsBad == 0;
            ok &= a5;
            r.append("| WebSocket clients subscribed, none closed or failed | ").append(wsClients.size() - wsBad).append(" / ")
                    .append(wsClients.size()).append(" | ").append(a5 ? "ok" : "FAIL").append(" |\n");
        }
        if (documents > 0 || iof > 0) {
            r.append("\n## Acceptance (V-KUO-5a, documents)\n\n| Limit | Result | |\n|---|---|---|\n");
            List<Long> cached;
            synchronized (cachedDocMicros) { cached = new ArrayList<>(cachedDocMicros); }
            Collections.sort(cached);
            if (!cached.isEmpty()) {
                boolean d1 = pct(cached, 95) < 100_000;
                ok &= d1;
                r.append("| cached document 95 % < 100 ms | ").append(ms(pct(cached, 95))).append(" ms (")
                        .append(cached.size()).append(" answers) | ").append(d1 ? "ok" : "FAIL").append(" |\n");
            } else {
                r.append("| cached document 95 % < 100 ms | no cached answers | not measured |\n");
            }
            // Build and lock times are maxima over all classes, so the limits follow the largest
            // class of the competition. Decision 140: PDF < 5 s up to 1000 entries, < 10 s above.
            int largest = classSize.isEmpty() ? 0 : classSize.get(largestClass());
            boolean bigClass = largest > 1000;
            Object[][] limits = {{"html", 1000L, "new HTML (build) < 1 s"},
                    {"pdf", bigClass ? 10000L : 5000L, bigClass
                            ? "new PDF (capture and replay) < 10 s (largest class " + largest + " > 1000, decision 140)"
                            : "new PDF (capture and replay) < 5 s"},
                    {"iof", 10000L, "IOF XML of the whole competition < 10 s"}};
            for (Object[] l : limits) {
                long[] v = docMax.get((String) l[0]);
                if (v == null || v[2] <= 0) {
                    r.append("| ").append(l[2]).append(" | no builds | not measured |\n");
                    continue;
                }
                boolean d = v[0] < (Long) l[1];
                ok &= d;
                r.append("| ").append(l[2]).append(" | max ").append(v[0]).append(" ms (").append(v[2]).append(" builds) | ")
                        .append(d ? "ok" : "FAIL").append(" |\n");
            }
            long docLock = -1;
            for (String f : new String[]{"html", "json"}) {
                long[] v = docMax.get(f);
                if (v != null && v[2] > 0) docLock = Math.max(docLock, v[1]);
            }
            // Decision 141: the relay PDF capture of a class over 1000 teams during the result
            // stream may hold the lock up to 63 ms (measured); otherwise the limit is 50 ms.
            long[] pv = docMax.get("pdf");
            long pdfLock = pv != null && pv[2] > 0 ? pv[1] : -1;
            long pdfLockLimit = relay && bigClass && !stream.isEmpty() ? 63 : 50;
            if (pdfLockLimit == 50) {
                docLock = Math.max(docLock, pdfLock);
                pdfLock = -1;
            }
            if (docLock >= 0) {
                boolean d = docLock <= 50;
                ok &= d;
                r.append("| lock held in one class capture <= 50 ms (HTML, JSON").append(pdfLock >= 0 ? "" : ", PDF")
                        .append(") | ").append(docLock).append(" ms | ").append(d ? "ok" : "FAIL").append(" |\n");
            }
            if (pdfLock >= 0) {
                boolean d = pdfLock <= pdfLockLimit;
                ok &= d;
                r.append("| lock held in one PDF capture <= ").append(pdfLockLimit)
                        .append(" ms (relay, class over 1000 teams, result stream; decision 141) | ").append(pdfLock)
                        .append(" ms | ").append(d ? "ok" : "FAIL").append(" |\n");
            }
            long[] io = docMax.get("iof");
            if (io != null && io[2] > 0)
                r.append("| lock held in the IOF XML of the whole competition (no limit) | ").append(io[1]).append(" ms | |\n");
            r.append("\nThe standings and save delay limits of V-KUO-5 are above; in this run they were measured with the")
                    .append(" document clients running. Build and lock times are the program's maxima since its start.\n");
        }
        String docNote = documents > 0 || iof > 0 ? "" : " Not measured: documents (--documents 0 --iof 0).";
        if (stream.isEmpty())
            r.append("\nNo result stream (V-KUO-2): the data do not change during the run.").append(docNote).append("\n");
        else
            r.append("\nResults were sent through the timing connection during the run (V-KUO-2): `")
                    .append(stream).append("`; the WebSocket delay (V-WS-5) is in that report.").append(docNote).append("\n");

        System.out.print(r);
        if (!report.isEmpty()) {
            Path out = Path.of(report);
            if (out.getParent() != null) Files.createDirectories(out.getParent());
            Files.writeString(out, r.toString(), StandardCharsets.UTF_8);
            System.out.println("report: " + out.toAbsolutePath());
        }
        return ok;
    }
}
