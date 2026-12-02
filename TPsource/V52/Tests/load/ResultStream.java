///usr/bin/env jbang "$0" "$@" ; exit $?
//JAVA 21

// Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
// Copyright (C) 2015 Pekka Pirila
// Licensed under the GNU General Public License v3 or later; see TPsource/V52/Tp/RestApp.h.

/*
 * Result stream for the REST API load test (requirement V-KUO-2,
 * doc/rest-api-toteutus.md 9.12).
 *
 * Acts as a timing station: sends split and finish times, corrections and
 * status changes to HkKisaWin or ViestiWin over the program's own UDP
 * workstation protocol (doc/arkkitehtuuri/tiedonsiirto.md), the same way a
 * finish-line machine would. The program saves each one through its normal
 * receive path (tarkcom -> tallenna), so the REST change hooks, event log and
 * read models see real saves.
 *
 *   --domain hk|relay        must match the data
 *   --data <dir>             competition folder (KILP.DAT is read for the
 *                            current state; written by GenerateLoadData.java)
 *   --host 127.0.0.1 --port 15901   the program's UDP connection (YHTEYS1)
 *   --base http://127.0.0.1:8080    REST API, for the visibility delay
 *   --rate 20                steady saves per second
 *   --burst-rate 100 --burst-start 40 --burst-length 60   mass finish burst
 *   --duration 130           seconds
 *   --stop-when-finished     end the stream when nobody is left on the course
 *                            (a demonstration: the default keeps sending
 *                            corrections and status changes until --duration,
 *                            which suits measurements at a steady rate)
 *   --report <file.md> --label <text> --seed 2
 *
 * Wire format (Tp/TpComY.cpp, com/WinUDP.cpp; all integers little-endian):
 *   datagram to the program:  STX | reply port (2) | station id (2) | frame
 *   frame:   SOH | id | 255-id | class | len (2) | checksum (2) | data[len]
 *   reply:   0 (2) | station id (2) | ACK id 255-id id   or   ... | NAK
 * One unacknowledged frame at a time; ids start at 1 with an ALKUT frame
 * and wrap at 255. The receiver answers NAK while its single inbound slot
 * is busy (addseur), so the sender retries after a short pause.
 *
 * Packets (class lengths from HkCom32.cpp / VCom.cpp class_len):
 *   HK    VAIN_TULOST (3, 24 bytes): tarf, pakota, dk, bib, k_pv, vali, aika
 *         vali 1..splits = split, 0 = finish (elapsed ms); splits+1 = status
 *   relay VAIN_TULOST (3, 18 bytes): tarf, pakota, dk, kno, leg (1-based),
 *         point (0 = leg finish), aika (clock ms from t0), sija, kone
 *   relay TARKT (5, 17 bytes): tarf, pakota, dk, kno, leg, ampsakot[6],
 *         sakko, keskhyl
 *
 * Measurements: acknowledgement delay (send -> ACK, includes NAK retries),
 * visibility delay (first send -> the passing appears in
 * /api/v1/controls/all/passings, polled every 50 ms), WebSocket delay
 * (first send -> the passing arrives on a WebSocket subscribed to passings
 * and corrections, V-WS-5; phase 3), achieved rate and
 * backlog per phase, NAKs, time-outs and stalls (no ACK for 2 s; the sender
 * then starts a new connection with ALKUT and goes on).
 */

import java.net.DatagramPacket;
import java.net.DatagramSocket;
import java.net.InetAddress;
import java.net.SocketTimeoutException;
import java.net.URI;
import java.net.http.HttpClient;
import java.net.http.HttpRequest;
import java.net.http.HttpResponse;
import java.net.http.WebSocket;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.charset.StandardCharsets;
import java.nio.file.Files;
import java.nio.file.Path;
import java.time.Duration;
import java.time.LocalDateTime;
import java.time.format.DateTimeFormatter;
import java.util.ArrayList;
import java.util.Collections;
import java.util.List;
import java.util.Map;
import java.util.Random;
import java.util.concurrent.CompletionStage;
import java.util.concurrent.TimeUnit;
import java.util.concurrent.ConcurrentHashMap;
import java.util.concurrent.atomic.AtomicBoolean;
import java.util.regex.Matcher;
import java.util.regex.Pattern;

public class ResultStream {

    static final int SEK = 1000;
    static final int TUNTI = 3600 * SEK;
    static final int T0 = 12;
    static final int TMAALI0 = -24 * TUNTI;
    static final int START_CLOCK = 10 * TUNTI;
    static final int LEGS = 3;
    static final byte STX = 2, SOH = 1, ACK = 6, NAK = 21;
    static final int ALKUT = 0, VAIN_TULOST = 3, TARKT = 5;
    static final byte[] STATION = {'L', 'T'};
    static final long STALL_MS = 2000, REPLY_TIMEOUT_MS = 100, NAK_PAUSE_MS = 5;

    String domain = "hk", host = "127.0.0.1", base = "http://127.0.0.1:8080", label = "";
    Path data, report;
    int port = 15901, burstStart = 40, burstLength = 60, duration = 130;
    double rate = 20, burstRate = 100;
    long seed = 2;
    boolean stopWhenFinished;

    int splits, numrec;
    Random rnd;
    final List<Entity> active = new ArrayList<>();
    final List<Entity> timed = new ArrayList<>();   // have at least one time: corrections

    // ------------------------------------------------------------ state

    /** A competitor (HK) or a team (relay) that can still get times. */
    static final class Entity {
        int dk, bib, leg, next = 1;     // next point: 1..splits, 0 = finish
        int lastTime;                   // HK elapsed, relay clock (from t0)
        int lastPoint = -1, lastLeg;    // the last time sent or recorded
        int lastValue;
    }

    /** One save to send. */
    record Save(String kind, int cls, byte[] data, String key) {}

    void readState() throws Exception {
        byte[] f = Files.readAllBytes(data.resolve("KILP.DAT"));
        ByteBuffer b = ByteBuffer.wrap(f).order(ByteOrder.LITTLE_ENDIAN);
        numrec = b.getShort(6) & 0xFFFF;
        int recl = f.length / numrec;
        if (domain.equals("hk")) {
            splits = (recl - 512) / 8 - 2;
            for (int d = 1; d < numrec; d++) {
                int o = d * recl;
                if (b.getShort(o) != 0) continue;
                Entity e = new Entity();
                e.dk = d;
                e.bib = b.getShort(o + 2);
                int p = o + 360, va = p + 152;
                char st = b.getChar(p + 128);
                int finish = b.getInt(va + 8);
                int n = 0;
                while (n < splits && b.getInt(va + (n + 2) * 8) != 0) n++;
                if (n > 0) e.lastTime = b.getInt(va + (n + 1) * 8);
                if (finish != 0) { e.lastPoint = 0; e.lastValue = finish; }
                else if (n > 0) { e.lastPoint = n; e.lastValue = e.lastTime; }
                if (e.lastPoint >= 0) timed.add(e);
                if (st == 'K' || st == 'H' || finish != 0) continue;
                e.next = n < splits ? n + 1 : 0;
                active.add(e);
            }
        } else {
            int legSize = (recl - 138) / LEGS;
            splits = (legSize - 148) / 6 - 1;
            for (int d = 1; d < numrec; d++) {
                int o = d * recl;
                if (b.getShort(o) != 0) continue;
                Entity e = new Entity();
                e.dk = d;
                e.bib = b.getShort(o + 2);
                int clock = START_CLOCK - T0 * TUNTI;     // mass start of leg 1
                boolean running = false;
                for (int l = 0; l < LEGS; l++) {
                    int lo = o + 138 + l * legSize, va = lo + 148;
                    byte st = b.get(lo + 137);
                    int finish = b.getInt(va);
                    int n = 0;
                    while (n < splits && b.getInt(va + (n + 1) * 6) != TMAALI0) n++;
                    if (n > 0) { e.lastPoint = n; e.lastLeg = l; e.lastValue = b.getInt(va + n * 6); }
                    if (finish != TMAALI0) { e.lastPoint = 0; e.lastLeg = l; e.lastValue = finish; }
                    if (st == 'K' || st == 'H') break;
                    if (finish != TMAALI0) { clock = finish; continue; }
                    e.leg = l;
                    e.next = n < splits ? n + 1 : 0;
                    e.lastTime = n > 0 ? b.getInt(va + n * 6) : clock;
                    running = true;
                    break;
                }
                if (e.lastPoint >= 0) timed.add(e);
                if (running) active.add(e);
            }
        }
    }

    // ------------------------------------------------------------ saves

    Save nextSave() {
        int r = rnd.nextInt(100);
        if (r < 5 && !active.isEmpty()) return status(active.remove(rnd.nextInt(active.size())));
        if ((r < 10 || active.isEmpty()) && !timed.isEmpty()) return correction(timed.get(rnd.nextInt(timed.size())));
        if (active.isEmpty()) return null;
        int i = rnd.nextInt(active.size());
        Entity e = active.get(i);
        int point = e.next;
        int t = e.lastTime + (60 + rnd.nextInt(240)) * SEK;
        e.lastTime = t;
        if (e.lastPoint < 0) timed.add(e);
        e.lastPoint = point; e.lastLeg = e.leg; e.lastValue = t;
        Save s = time("time", e, e.leg, point, t);
        if (point != 0) e.next = point < splits ? point + 1 : 0;
        else if (domain.equals("relay") && e.leg < LEGS - 1) { e.leg++; e.next = 1; }
        else active.remove(i);
        return s;
    }

    Save correction(Entity e) {
        int delta = (1 + rnd.nextInt(5)) * SEK * (rnd.nextBoolean() ? 1 : -1);
        e.lastValue += delta;
        if (e.lastLeg == e.leg && active.contains(e)) e.lastTime = Math.max(e.lastTime, e.lastValue);
        return time("correction", e, e.lastLeg, e.lastPoint, e.lastValue);
    }

    Save time(String kind, Entity e, int leg, int point, int t) {
        String pk = point == 0 ? "finish" : "split" + point;
        if (domain.equals("hk")) {
            ByteBuffer b = le(24);
            b.putShort(2, (short) e.dk).putShort(4, (short) e.bib).putShort(6, (short) 0)
                    .putShort(8, (short) point).putInt(10, t);
            return new Save(kind, VAIN_TULOST, b.array(), e.bib + ":" + pk);
        }
        ByteBuffer b = le(18);
        b.putShort(2, (short) e.dk).putShort(4, (short) e.bib).putShort(6, (short) (leg + 1))
                .putShort(8, (short) point).putInt(10, t);
        return new Save(kind, VAIN_TULOST, b.array(), e.bib + ":" + (leg + 1) + ":" + pk);
    }

    Save status(Entity e) {
        if (domain.equals("hk")) {
            ByteBuffer b = le(24);
            b.putShort(2, (short) e.dk).putShort(4, (short) e.bib).putShort(8, (short) (splits + 1))
                    .putChar(10, 'K');
            return new Save("status", VAIN_TULOST, b.array(), null);
        }
        ByteBuffer b = le(17);
        b.putShort(2, (short) e.dk).putShort(4, (short) e.bib).putShort(6, (short) (e.leg + 1))
                .put(16, (byte) 'K');
        return new Save("status", TARKT, b.array(), null);
    }

    static ByteBuffer le(int n) { return ByteBuffer.allocate(n).order(ByteOrder.LITTLE_ENDIAN); }

    // ------------------------------------------------------------ link

    DatagramSocket sock;
    InetAddress addr;
    int nextId = 1;
    long naks, timeouts, stalls, handshakes;
    final List<String> stallNotes = new ArrayList<>();

    static int checksum(byte[] d) {   // Tp/TpComY.cpp chksum: 16-bit word sum, odd byte signed
        int sum = 0;
        for (int i = 0; i + 1 < d.length; i += 2) sum += (d[i] & 0xFF) | (d[i + 1] & 0xFF) << 8;
        if (d.length % 2 != 0) sum += d[d.length - 1];
        return sum & 0xFFFF;
    }

    byte[] datagram(int id, int cls, byte[] d) {
        ByteBuffer b = le(5 + 8 + d.length);
        b.put(STX).putShort((short) sock.getLocalPort()).put(STATION);
        b.put(SOH).put((byte) id).put((byte) (255 - id)).put((byte) cls)
                .putShort((short) d.length).putShort((short) checksum(d)).put(d);
        return b.array();
    }

    void handshake() throws Exception {
        ByteBuffer a = le(10);
        a.put(0, (byte) 1).put(1, STATION[0]).put(2, STATION[1])
                .put(3, (byte) (domain.equals("hk") ? 1 : 0)).putShort(4, (short) numrec);
        handshakes++;
        for (int i = 0; i < 15; i++) {   // the program may still be opening its connection
            nextId = 1;
            if (exchange(ALKUT, a.array()) >= 0) return;
        }
        throw new IllegalStateException("no answer to ALKUT from " + host + ":" + port);
    }

    /** Sends one frame until it is acknowledged; returns ms or -1 after a stall. */
    long exchange(int cls, byte[] d) throws Exception {
        int id = nextId;
        byte[] dg = datagram(id, cls, d);
        long t0 = System.nanoTime();
        byte[] in = new byte[64];
        while (true) {
            sock.send(new DatagramPacket(dg, dg.length, addr, port));
            long waitUntil = System.nanoTime() + REPLY_TIMEOUT_MS * 1_000_000;
            boolean resend = false;
            while (!resend) {
                long left = (waitUntil - System.nanoTime()) / 1_000_000;
                if (left <= 0) { timeouts++; break; }
                sock.setSoTimeout((int) Math.max(1, left));
                DatagramPacket p = new DatagramPacket(in, in.length);
                try { sock.receive(p); } catch (SocketTimeoutException e) { timeouts++; break; }
                if (p.getLength() < 5) continue;
                byte c = in[4];
                if (c == ACK && p.getLength() >= 7 && (in[5] & 0xFF) == id) {
                    nextId = (id + 1) & 0xFF;
                    return (System.nanoTime() - t0) / 1_000_000;
                }
                if (c == NAK) { naks++; Thread.sleep(NAK_PAUSE_MS); resend = true; }
            }
            if ((System.nanoTime() - t0) / 1_000_000 > STALL_MS) return -1;
        }
    }

    /** Sends a save; on a stall notes it, reconnects with ALKUT and sends again. */
    long send(Save s) throws Exception {
        long ms = exchange(s.cls(), s.data());
        if (ms >= 0) return ms;
        stalls++;
        if (stallNotes.size() < 10)
            stallNotes.add("id " + nextId + " (" + s.kind() + ") at " + elapsed() + " s");
        handshake();
        ms = exchange(s.cls(), s.data());
        if (ms < 0) throw new IllegalStateException("no ACK after a new ALKUT");
        return STALL_MS + ms;
    }

    // ------------------------------------------------------------ visibility

    final Map<String, Long> pending = new ConcurrentHashMap<>();
    final AtomicBoolean polling = new AtomicBoolean(true);
    long pollErrors;
    static final Pattern LAST_SEQ = Pattern.compile("\"last_seq\":(\\d+)");
    static final Pattern MORE = Pattern.compile("\"more\":true");
    static final Pattern BIB = Pattern.compile("\"bib\":(\\d+)");
    static final Pattern LEG = Pattern.compile("\"leg\":(\\d+)");
    static final Pattern POINT = Pattern.compile("\"point\":\"(\\w+)\"(?:,\"index\":(\\d+))?");

    Thread poller(Phase[] phases) {
        HttpClient http = HttpClient.newBuilder().connectTimeout(Duration.ofSeconds(5)).build();
        return Thread.ofPlatform().daemon().start(() -> {
            long since = -1;
            while (polling.get()) {
                try {
                    String url = base + "/api/v1/controls/all/passings?limit=500" + (since >= 0 ? "&since=" + since : "");
                    HttpResponse<String> r = http.send(HttpRequest.newBuilder(URI.create(url)).GET().build(),
                            HttpResponse.BodyHandlers.ofString());
                    long now = System.nanoTime();
                    if (r.statusCode() != 200) { pollErrors++; Thread.sleep(50); continue; }
                    String body = r.body();
                    Matcher m = LAST_SEQ.matcher(body);
                    long last = m.find() ? Long.parseLong(m.group(1)) : since;
                    if (since >= 0) {
                        String[] parts = body.split("\\{\"seq\":");
                        for (int i = 1; i < parts.length; i++) {
                            String key = key(parts[i]);
                            Long sent = key == null ? null : pending.remove(key);
                            if (sent != null) phase(phases, sent).visible.add((now - sent) / 1e6);
                        }
                    }
                    since = Math.max(since, last);
                    if (!MORE.matcher(body).find()) Thread.sleep(50);
                } catch (InterruptedException e) {
                    return;
                } catch (Exception e) {
                    pollErrors++;
                }
            }
        });
    }

    String key(String passing) {
        Matcher b = BIB.matcher(passing), p = POINT.matcher(passing);
        if (!b.find() || !p.find()) return null;
        String pk = p.group(1).equals("split") && p.group(2) != null ? "split" + p.group(2) : p.group(1);
        if (domain.equals("hk")) return b.group(1) + ":" + pk;
        Matcher l = LEG.matcher(passing);
        return l.find() ? b.group(1) + ":" + l.group(1) + ":" + pk : null;
    }

    // ------------------------------------------------------------ WebSocket

    final Map<String, Long> pendingWs = new ConcurrentHashMap<>();
    volatile boolean wsSubscribed, wsClosing;
    volatile String wsFailure;
    WebSocket ws;

    /** Subscribes to every passing and correction; false if not possible. */
    boolean openWebSocket(Phase[] phases) {
        String url = base.replaceFirst("^http", "ws") + "/api/v1/ws";
        try {
            HttpClient http = HttpClient.newBuilder().connectTimeout(Duration.ofSeconds(5)).build();
            ws = http.newWebSocketBuilder().subprotocols("tulospalvelu.v1").buildAsync(URI.create(url),
                    new WebSocket.Listener() {
                        final StringBuilder part = new StringBuilder();

                        @Override public void onOpen(WebSocket w) {
                            w.sendText("{\"op\":\"subscribe\",\"types\":[\"passing\",\"correction\"]}", true);
                            w.request(1);
                        }

                        @Override public CompletionStage<?> onText(WebSocket w, CharSequence data, boolean last) {
                            long now = System.nanoTime();
                            part.append(data);
                            if (last) {
                                String m = part.toString();
                                part.setLength(0);
                                if (m.startsWith("{\"type\":\"subscribed\"")) wsSubscribed = true;
                                else if (m.startsWith("{\"seq\":")) {
                                    String key = key(m);
                                    Long sent = key == null ? null : pendingWs.remove(key);
                                    if (sent != null) phase(phases, sent).wsVisible.add((now - sent) / 1e6);
                                }
                            }
                            w.request(1);
                            return null;
                        }

                        @Override public CompletionStage<?> onClose(WebSocket w, int status, String reason) {
                            if (!wsClosing && wsFailure == null) wsFailure = "closed by the server: " + status + " " + reason;
                            return null;
                        }

                        @Override public void onError(WebSocket w, Throwable e) {
                            if (wsFailure == null) wsFailure = e.getClass().getSimpleName();
                        }
                    }).get(10, TimeUnit.SECONDS);
            for (int i = 0; i < 50 && !wsSubscribed; i++) Thread.sleep(100);
        } catch (Exception e) {
            wsFailure = "connect: " + e.getClass().getSimpleName();
        }
        return wsSubscribed;
    }

    // ------------------------------------------------------------ run

    static final class Phase {
        final String name;
        final double from, to, rate;
        long saves, times, corrections, statuses;
        double backlogEnd;
        final List<Double> ack = Collections.synchronizedList(new ArrayList<>());
        final List<Double> visible = Collections.synchronizedList(new ArrayList<>());
        final List<Double> wsVisible = Collections.synchronizedList(new ArrayList<>());
        Phase(String name, double from, double to, double rate) { this.name = name; this.from = from; this.to = to; this.rate = rate; }
    }

    long startNanos;

    long elapsed() { return (System.nanoTime() - startNanos) / 1_000_000_000L; }

    Phase phase(Phase[] ph, long nanos) {
        double s = (nanos - startNanos) / 1e9;
        for (Phase p : ph) if (s < p.to) return p;
        return ph[ph.length - 1];
    }

    public static void main(String[] args) throws Exception {
        ResultStream s = new ResultStream();
        for (int i = 0; i < args.length; i++) {
            String v = i + 1 < args.length ? args[i + 1] : "";
            switch (args[i]) {
                case "--domain" -> { s.domain = v; i++; }
                case "--data" -> { s.data = Path.of(v); i++; }
                case "--host" -> { s.host = v; i++; }
                case "--port" -> { s.port = Integer.parseInt(v); i++; }
                case "--base" -> { s.base = v; i++; }
                case "--rate" -> { s.rate = Double.parseDouble(v); i++; }
                case "--burst-rate" -> { s.burstRate = Double.parseDouble(v); i++; }
                case "--burst-start" -> { s.burstStart = Integer.parseInt(v); i++; }
                case "--burst-length" -> { s.burstLength = Integer.parseInt(v); i++; }
                case "--duration" -> { s.duration = Integer.parseInt(v); i++; }
                case "--report" -> { s.report = Path.of(v); i++; }
                case "--label" -> { s.label = v; i++; }
                case "--seed" -> { s.seed = Long.parseLong(v); i++; }
                case "--stop-when-finished" -> s.stopWhenFinished = true;
                default -> throw new IllegalArgumentException("unknown argument " + args[i]);
            }
        }
        if (s.data == null || !(s.domain.equals("hk") || s.domain.equals("relay")))
            throw new IllegalArgumentException("usage: --domain hk|relay --data <dir> [--report file.md]");
        System.exit(s.run());
    }

    int run() throws Exception {
        rnd = new Random(seed);
        readState();
        System.out.printf("result stream: %s, %d records, %d splits, %d on the course, %d with times%n",
                domain, numrec - 1, splits, active.size(), timed.size());
        int bEnd = Math.min(duration, burstStart + burstLength);
        Phase[] phases = burstLength > 0 && burstStart < duration
                ? new Phase[]{new Phase("steady", 0, burstStart, rate), new Phase("burst", burstStart, bEnd, burstRate),
                        new Phase("steady after", bEnd, duration, rate)}
                : new Phase[]{new Phase("steady", 0, duration, rate)};

        sock = new DatagramSocket();
        addr = InetAddress.getByName(host);
        startNanos = System.nanoTime();
        handshake();
        boolean visibility = !base.equals("none");   // none: baseline without the REST API
        Thread poll = visibility ? poller(phases) : null;
        boolean wsOn = visibility && openWebSocket(phases);
        if (visibility && !wsOn)
            System.out.println("WebSocket not measured: " + wsFailure);
        Thread.sleep(300);   // the poller takes its starting seq

        startNanos = System.nanoTime();
        double due = 0;      // seconds from start of the next scheduled save
        while (true) {
            double now = (System.nanoTime() - startNanos) / 1e9;
            if (due >= duration || now >= duration) break;   // a backlog left is reported
            if (due > now) { Thread.sleep(Math.max(0, (long) ((due - now) * 1000))); continue; }
            Phase p = phases[0];
            for (Phase q : phases) if (due < q.to) { p = q; break; }
            due += 1.0 / p.rate;
            if (stopWhenFinished && active.isEmpty()) {
                System.out.println("all competitors have finished: the stream ends");
                break;
            }
            Save sv = nextSave();
            if (sv == null) continue;
            long sent = System.nanoTime();
            if (visibility && sv.key() != null) pending.put(sv.key(), sent);
            if (wsOn && sv.key() != null) pendingWs.put(sv.key(), sent);
            long ms = send(sv);
            Phase sp = phase(phases, sent);
            sp.ack.add((double) ms);
            sp.saves++;
            switch (sv.kind()) {
                case "time" -> sp.times++;
                case "correction" -> sp.corrections++;
                default -> sp.statuses++;
            }
            for (Phase q : phases)   // backlog when a phase ends: how far behind the schedule
                if (q.backlogEnd == 0 && (System.nanoTime() - startNanos) / 1e9 >= q.to)
                    q.backlogEnd = Math.max(0.0001, (System.nanoTime() - startNanos) / 1e9 - due);
        }
        double total = (System.nanoTime() - startNanos) / 1e9;
        for (Phase q : phases)
            if (q.backlogEnd == 0) q.backlogEnd = Math.max(0, total - due);
        if (poll != null) {
            Thread.sleep(3000);   // last saves become visible
            polling.set(false);
            poll.interrupt();
            poll.join(2000);
        }
        if (ws != null) {
            wsClosing = true;   // the server's answering close frame is not a failure
            try { ws.sendClose(WebSocket.NORMAL_CLOSURE, "done").get(5, TimeUnit.SECONDS); } catch (Exception ignored) { }
        }
        sock.close();
        long unseen = pending.size();
        long unseenWs = wsOn ? pendingWs.size() : -1;
        String md = report(phases, total, unseen, unseenWs);
        System.out.print(md);
        if (report != null) {
            Files.createDirectories(report.toAbsolutePath().getParent());
            Files.writeString(report, md, StandardCharsets.UTF_8);
            System.out.println("report: " + report.toAbsolutePath());
        }
        boolean wsOk = !visibility || (wsOn && unseenWs == 0 && wsFailure == null);
        return unseen == 0 && pollErrors == 0 && wsOk ? 0 : 1;
    }

    // ------------------------------------------------------------ report

    static double pct(List<Double> v, double q) {
        if (v.isEmpty()) return Double.NaN;
        List<Double> s = new ArrayList<>(v);
        Collections.sort(s);
        return s.get(Math.min(s.size() - 1, (int) Math.ceil(q * s.size()) - 1 < 0 ? 0 : (int) Math.ceil(q * s.size()) - 1));
    }

    static String ms(double v) { return Double.isNaN(v) ? "-" : String.format(java.util.Locale.ROOT, "%.1f", v); }

    String report(Phase[] ph, double total, long unseen, long unseenWs) {
        StringBuilder b = new StringBuilder();
        b.append("# Result stream ").append(label.isEmpty() ? domain : label).append("\n\n");
        b.append("- Time: ").append(LocalDateTime.now().format(DateTimeFormatter.ISO_LOCAL_DATE_TIME).substring(0, 19)).append('\n');
        b.append("- Domain: ").append(domain).append(", ").append(numrec - 1).append(" records, ").append(splits).append(" splits\n");
        b.append("- Link: UDP ").append(host).append(':').append(port).append(", stop-and-wait (doc/arkkitehtuuri/tiedonsiirto.md)\n");
        b.append("- REST API: ").append(base.equals("none") ? "off (baseline, no visibility delay)" : "on, visibility from " + base).append('\n');
        b.append(String.format(java.util.Locale.ROOT, "- Schedule: %.0f/s, burst %.0f/s from %d s for %d s, %d s in all (ran %.1f s)%n",
                rate, burstRate, burstStart, burstLength, duration, total));
        b.append("- Mix: about 90 % new split or finish times, 5 % corrections, 5 % status changes (DNF)\n\n");
        b.append("| Phase | Scheduled | Saves | Achieved /s | Behind at end, s | ACK 50 % | ACK 95 % | ACK 99 % | ACK max | Visible 50 % | Visible 95 % | Visible 99 % | Visible max |\n");
        b.append("|---|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|--:|\n");
        for (Phase p : ph) {
            double len = p.to - p.from;
            b.append(String.format(java.util.Locale.ROOT, "| %s (%.0f/s) | %d | %d | %.1f | %.1f | %s | %s | %s | %s | %s | %s | %s | %s |%n",
                    p.name, p.rate, Math.round(p.rate * len), p.saves, p.saves / len, p.backlogEnd,
                    ms(pct(p.ack, .5)), ms(pct(p.ack, .95)), ms(pct(p.ack, .99)), ms(pct(p.ack, 1)),
                    ms(pct(p.visible, .5)), ms(pct(p.visible, .95)), ms(pct(p.visible, .99)), ms(pct(p.visible, 1))));
        }
        long saves = 0, times = 0, corr = 0, st = 0;
        for (Phase p : ph) { saves += p.saves; times += p.times; corr += p.corrections; st += p.statuses; }
        b.append("\nDelays in ms. ACK: first send to acknowledgement, NAK retries included. Visible: first send until\n");
        b.append("the passing is in `controls/all/passings` (polled every 50 ms; status changes are not passings).\n\n");
        b.append("| Saves | Times | Corrections | Status changes | NAK | Time-outs | Stalls (new ALKUT) | Not visible | Poll errors |\n");
        b.append("|--:|--:|--:|--:|--:|--:|--:|--:|--:|\n");
        b.append(String.format("| %d | %d | %d | %d | %d | %d | %d | %d | %d |%n", saves, times, corr, st, naks, timeouts, stalls, unseen, pollErrors));
        if (!stallNotes.isEmpty()) {
            b.append("\nStalls (no ACK for ").append(STALL_MS).append(" ms): ").append(String.join("; ", stallNotes)).append('\n');
        }
        if (unseenWs >= 0) {
            b.append("\nWebSocket (V-WS-5): first send until the passing arrives on a WebSocket subscribed to all\n");
            b.append("passings and corrections. The delay includes the UDP transfer and the save, so it is an upper\n");
            b.append("bound of the requirement's delay from the save to the message (limit 500 ms).\n\n");
            b.append("| Phase | Received | WS 50 % | WS 95 % | WS 99 % | WS max |\n|---|--:|--:|--:|--:|--:|\n");
            List<Double> all = new ArrayList<>();
            for (Phase p : ph) {
                all.addAll(p.wsVisible);
                b.append(String.format(java.util.Locale.ROOT, "| %s | %d | %s | %s | %s | %s |%n", p.name, p.wsVisible.size(),
                        ms(pct(p.wsVisible, .5)), ms(pct(p.wsVisible, .95)), ms(pct(p.wsVisible, .99)), ms(pct(p.wsVisible, 1))));
            }
            double p95 = pct(all, .95);
            b.append(String.format(java.util.Locale.ROOT, "%nNot received over the WebSocket: %d. 95 %% of all: %s ms (%s).%s%n",
                    unseenWs, ms(p95), !Double.isNaN(p95) && p95 < 500 ? "ok" : "FAIL",
                    wsFailure == null ? "" : " Connection: " + wsFailure + "."));
        } else if (!base.equals("none")) {
            b.append("\nWebSocket not measured: ").append(wsFailure).append('\n');
        }
        b.append("\nResult: ").append(base.equals("none") ? "every save was acknowledged (no API to check visibility)"
                : unseen == 0 && pollErrors == 0 && unseenWs == 0 && wsFailure == null
                        ? "every time save became visible, also over the WebSocket"
                : "FAILED: saves missing from passings or the WebSocket, or poll or connection errors").append('\n');
        return b.toString();
    }
}
