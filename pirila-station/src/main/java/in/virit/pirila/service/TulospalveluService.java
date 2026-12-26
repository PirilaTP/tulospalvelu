package in.virit.pirila.service;

import fi.pirila.tulospalvelu.ConfigReader;
import fi.pirila.tulospalvelu.KilpReader;
import fi.pirila.tulospalvelu.KilpSrjReader;
import fi.pirila.tulospalvelu.MessageListener;
import fi.pirila.tulospalvelu.TulospalveluConnection;
import fi.pirila.tulospalvelu.TulospalveluProtocol;
import fi.pirila.tulospalvelu.TulospalveluTcpConnection;
import io.netty.bootstrap.Bootstrap;
import io.netty.channel.Channel;
import io.netty.channel.ChannelInitializer;
import io.netty.channel.EventLoopGroup;
import io.netty.channel.nio.NioEventLoopGroup;
import io.netty.channel.socket.nio.NioDatagramChannel;
import jakarta.annotation.PostConstruct;
import jakarta.annotation.PreDestroy;
import org.slf4j.Logger;
import org.slf4j.LoggerFactory;
import org.springframework.beans.factory.annotation.Value;
import org.springframework.stereotype.Service;

import java.io.IOException;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.List;
import java.util.concurrent.CompletableFuture;
import java.util.concurrent.CopyOnWriteArrayList;
import java.util.concurrent.TimeUnit;
import java.util.function.Consumer;

/**
 * Manages the pirila-udp connection lifecycle and competitor data.
 * Reads KILP.DAT for competitor data and establishes UDP connection
 * to the tulospalvelu server for real-time message exchange.
 */
@Service
public class TulospalveluService implements MessageListener {

    private static final Logger log = LoggerFactory.getLogger(TulospalveluService.class);

    @Value("${tulospalvelu.data-dir:}")
    private String defaultDataDir;

    @Value("${tulospalvelu.auto-start:false}")
    private boolean autoStart;

    private volatile boolean started = false;
    private volatile String password;
    private volatile List<fi.pirila.tulospalvelu.Competitor> competitors = List.of();
    private final List<Consumer<fi.pirila.tulospalvelu.Competitor>> updateListeners = new CopyOnWriteArrayList<>();
    private final List<CompetitionEventListener> eventListeners = new CopyOnWriteArrayList<>();
    private final List<Runnable> startedListeners = new CopyOnWriteArrayList<>();
    /** This machine's own competition stage/day (1-based). Webadmin is single-day for now. */
    private static final int LOCAL_VAIHE = 1;
    /** Our KILP.DAT record count, learned at connect; -1 until known. */
    private volatile int localNrec = -1;
    /** Latest connection warning (e.g. peer on a different day), or null. Polled by the UI. */
    private volatile String connectionWarning;
    private KilpSrjReader kilpSrjReader;
    /** Known-clubs catalogue indexed by full name. Built from seurat.csv +
     *  seuras already present on competitor records. */
    private volatile java.util.Map<String, fi.pirila.tulospalvelu.Seura> seurat = java.util.Map.of();
    private TulospalveluConnection udpConnection;
    private TulospalveluTcpConnection tcpConnection;
    private EventLoopGroup eventLoopGroup;
    private Channel channel;
    private Path kilpFile;
    /** The relay workstation, used instead of this one when the competition is a relay. */
    @org.springframework.beans.factory.annotation.Autowired(required = false)
    private RelayService relayService;
    private volatile boolean relay;

    @PostConstruct
    public void init() {
        if (autoStart && defaultDataDir != null && !defaultDataDir.isBlank()) {
            log.info("Auto-starting with data-dir: {}", defaultDataDir);
            try {
                start(defaultDataDir, null);
            } catch (Exception e) {
                log.error("Auto-start failed", e);
            }
        }
    }

    /**
     * Starts the service by reading data from the given directory.
     * @param dataDir path to directory containing KILP.DAT and laskenta.cfg
     * @param password optional password required for card changes, null or blank to disable
     */
    public void start(String dataDir, String password) {
        if (started) {
            log.warn("Service already started, ignoring");
            return;
        }

        this.password = (password != null && !password.isBlank()) ? password : null;

        Path dir = Path.of(dataDir);
        if (!Files.isDirectory(dir)) {
            throw new IllegalArgumentException("Hakemistoa ei löydy: " + dir.toAbsolutePath());
        }
        log.info("Using data directory: {}", dir);

        // A relay competition has its own record and messages: RelayService
        // handles it, and this service opens no connection of its own.
        if (RelayService.isRelay(dir.resolve("KilpSrj.xml"))) {
            if (relayService == null) {
                relayService = new RelayService();
            }
            relayService.start(dir);
            relay = true;
            started = true;
            log.info("Relay competition: handled by RelayService");
            for (Runnable r : startedListeners) {
                try { r.run(); } catch (Exception e) { log.warn("Started listener failed", e); }
            }
            return;
        }

        kilpFile = dir.resolve("KILP.DAT");
        if (Files.exists(kilpFile)) {
            try {
                competitors = KilpReader.read(kilpFile);
                log.info("Loaded {} competitors from KILP.DAT", competitors.size());
            } catch (IOException e) {
                throw new RuntimeException("KILP.DAT lukeminen epäonnistui", e);
            }
        } else {
            throw new IllegalArgumentException("KILP.DAT ei löydy hakemistosta: " + dir.toAbsolutePath());
        }

        Path srjFile = dir.resolve("KilpSrj.xml");
        if (!Files.exists(srjFile)) {
            srjFile = dir.getParent() != null ? dir.getParent().resolve("KilpSrj.xml") : null;
        }
        if (srjFile != null && Files.exists(srjFile)) {
            try {
                kilpSrjReader = new KilpSrjReader();
                kilpSrjReader.read(srjFile);
                log.info("Loaded {} classes from KilpSrj.xml", kilpSrjReader.getClassNames().size());
            } catch (IOException e) {
                log.warn("Failed to read KilpSrj.xml: {}", e.getMessage());
            }
        }

        // Build the known-clubs catalogue: optional seurat.csv (kisat dir or
        // its parent) merged with whatever distinct seuras are already present
        // on competitor records. CSV wins for entries that match by name.
        loadSeurat(dir);

        Path cfgFile = dir.resolve("laskenta.cfg");
        if (Files.exists(cfgFile)) {
            try {
                ConfigReader config = new ConfigReader();
                config.read(cfgFile);
                log.info("Config loaded: machine={}, emit={}", config.getMachineId(), config.isEmitEnabled());

                log.info("laskenta.cfg connections: {}", config.getConnections());
                fi.pirila.tulospalvelu.Connection conn = config.getEmitConnection();
                if (conn != null) {
                    int nrec = KilpReader.readNumrec(kilpFile);
                    this.localNrec = nrec;
                    String machineId = config.getMachineId() != null ? config.getMachineId() : "W1";
                    log.info("Selected connection: protocol={}, dest={}:{}, srvPort={}, machineId={}, nrec={}",
                            conn.protocol(), conn.destAddr(), conn.destPort(), conn.srvPort(), machineId, nrec);
                    if (conn.isTcp()) {
                        setupTcpConnection(conn.destAddr(), conn.destPort(), machineId, nrec);
                    } else {
                        setupUdpConnection(conn.destAddr(), conn.destPort(), conn.srvPort(), machineId, nrec);
                    }
                } else {
                    log.warn("No suitable connection found in laskenta.cfg, available: {}", config.getConnections());
                }
            } catch (RuntimeException e) {
                throw e;
            } catch (Exception e) {
                throw new RuntimeException("Yhteyden muodostus epäonnistui", e);
            }
        }

        started = true;
        log.info("TulospalveluService started, competitors={}, password={}", competitors.size(), this.password != null ? "set" : "not set");
        for (Runnable r : startedListeners) {
            try { r.run(); } catch (Exception e) { log.warn("Started listener failed", e); }
        }
    }

    /**
     * Run once the competition data is loaded and the connection is set up.
     * Fires immediately if the service has already started, so a listener
     * registered late (lazy bean, restart) still initialises.
     */
    public void addStartedListener(Runnable listener) {
        startedListeners.add(listener);
        if (started) {
            try { listener.run(); } catch (Exception e) { log.warn("Started listener failed", e); }
        }
    }

    public boolean isStarted() {
        return started;
    }

    public boolean checkPassword(String input) {
        if (password == null) return true;
        return password.equals(input);
    }

    public boolean isPasswordRequired() {
        return password != null;
    }

    private void setupUdpConnection(String host, int port, int srvPort, String machineId, int nrec) throws Exception {
        boolean passive = host == null || host.isBlank() || "AUTO".equalsIgnoreCase(host);
        log.info("Setting up UDP connection: host={}, port={}, srvPort={}, machineId={}, nrec={}, passive={}",
                host, port, srvPort, machineId, nrec, passive);

        // Probe if srvPort is available; handler is not @Sharable so we can't
        // try/retry binding the same instance. Check with a plain DatagramSocket.
        int actualSrvPort = srvPort;
        try (java.net.DatagramSocket probe = new java.net.DatagramSocket(srvPort)) {
            // srvPort available
        } catch (java.net.BindException be) {
            if (passive) {
                throw new RuntimeException("Passiivi-yhteys vaatii kiinteän srvPortin " + srvPort
                        + ", mutta se on käytössä: " + be.getMessage(), be);
            }
            log.warn("srvPort {} not available ({}), will use ephemeral port", srvPort, be.getMessage());
            actualSrvPort = 0;
        }

        udpConnection = passive
                ? TulospalveluConnection.passive(machineId, nrec)
                : new TulospalveluConnection(host, port, machineId, nrec);
        udpConnection.setListener(this);
        eventLoopGroup = new NioEventLoopGroup();

        Bootstrap bootstrap = new Bootstrap();
        bootstrap.group(eventLoopGroup)
                .channel(NioDatagramChannel.class)
                .handler(new ChannelInitializer<NioDatagramChannel>() {
                    @Override
                    protected void initChannel(NioDatagramChannel ch) {
                        log.info("Netty channel initialized: local={}", ch.localAddress());
                        ch.pipeline().addLast(udpConnection);
                    }
                });
        channel = bootstrap.bind(actualSrvPort).sync().channel();
        log.info("UDP channel bound to {}, channel.isActive={}, channel.isOpen={}",
                channel.localAddress(), channel.isActive(), channel.isOpen());

        if (passive) {
            log.info("Passive UDP listener on port {} - waiting for peer to initiate", srvPort);
            return;
        }

        log.info("Waiting for ALKUT handshake (timeout 5s)...");
        boolean connected = udpConnection.awaitConnected(5, TimeUnit.SECONDS);
        if (connected) {
            log.info("ALKUT handshake OK - connected to tulospalvelu server at {}:{}", host, port);
        } else {
            log.warn("ALKUT handshake timed out after 5s - server at {}:{} did not respond", host, port);
            log.warn("Channel state after timeout: isActive={}, isOpen={}", channel.isActive(), channel.isOpen());
        }
    }

    private void setupTcpConnection(String host, int port, String machineId, int nrec) throws Exception {
        log.info("Setting up TCP connection: host={}, port={}, machineId={}, nrec={}",
                host, port, machineId, nrec);
        tcpConnection = new TulospalveluTcpConnection(host, port, machineId, nrec);
        tcpConnection.setListener(this);
        eventLoopGroup = new NioEventLoopGroup();

        tcpConnection.connect(eventLoopGroup);

        log.info("Waiting for TCP ALKUT handshake (timeout 5s)...");
        boolean connected = tcpConnection.awaitConnected(5, TimeUnit.SECONDS);
        if (connected) {
            log.info("TCP ALKUT handshake OK - connected to tulospalvelu server at {}:{}", host, port);
        } else {
            log.warn("TCP ALKUT handshake timed out after 5s - server at {}:{} did not respond", host, port);
        }
    }

    @PreDestroy
    public void shutdown() {
        log.info("Shutting down TulospalveluService, connected={}", isConnected());
        if (tcpConnection != null) tcpConnection.shutdown();
        if (channel != null) channel.close();
        if (eventLoopGroup != null) eventLoopGroup.shutdownGracefully();
    }

    // --- Public API ---

    public List<fi.pirila.tulospalvelu.Competitor> getCompetitors() {
        return competitors;
    }

    public String getClassName(int sarja) {
        return kilpSrjReader != null ? kilpSrjReader.getClassName(sarja) : String.valueOf(sarja);
    }

    public boolean isVacantClass(int sarja) {
        return kilpSrjReader != null && kilpSrjReader.isVacantClass(sarja);
    }

    /** sarja (0-based) → class name, in xml order. Empty if KilpSrj.xml wasn't loaded. */
    /**
     * Snapshot of the known-clubs catalogue. The combo box in the edit form
     * uses this both to populate the dropdown and to look up lyhenne/piiri
     * when the user selects an existing entry.
     */
    public java.util.Map<String, fi.pirila.tulospalvelu.Seura> getAllSeuras() {
        return seurat;
    }

    private void loadSeurat(Path dir) {
        java.util.Map<String, fi.pirila.tulospalvelu.Seura> built = new java.util.LinkedHashMap<>();

        // 1) seuras already on competitor records — these reflect actual data
        // entered for this competition and may include clubs not in any CSV.
        for (fi.pirila.tulospalvelu.Competitor c : competitors) {
            if (c.seura == null || c.seura.isBlank()) continue;
            built.putIfAbsent(c.seura,
                    new fi.pirila.tulospalvelu.Seura(c.piiri,
                            c.seuralyh == null ? "" : c.seuralyh, c.seura));
        }

        // 2) seurat.csv master list — wins on entries that have lyhenne/piiri
        // we haven't seen, but doesn't override a richer record value.
        Path csv = dir.resolve("seurat.csv");
        if (!Files.exists(csv) && dir.getParent() != null) {
            csv = dir.getParent().resolve("seurat.csv");
        }
        if (Files.exists(csv)) {
            try {
                for (fi.pirila.tulospalvelu.Seura s :
                        fi.pirila.tulospalvelu.SeuratReader.read(csv)) {
                    fi.pirila.tulospalvelu.Seura existing = built.get(s.nimi());
                    if (existing == null
                            || (existing.piiri() == 0 && existing.lyhenne().isEmpty())) {
                        built.put(s.nimi(), s);
                    }
                }
                log.info("Loaded seurat.csv from {} ({} total clubs in catalogue)",
                        csv, built.size());
            } catch (IOException e) {
                log.warn("Failed to read seurat.csv at {}: {}", csv, e.getMessage());
            }
        } else {
            log.info("No seurat.csv; clubs catalogue ({} entries) is from competitor records only",
                    built.size());
        }
        this.seurat = java.util.Collections.unmodifiableMap(built);
    }

    public java.util.Map<Integer, String> getAllClasses() {
        return kilpSrjReader != null ? kilpSrjReader.getAllClasses() : java.util.Map.of();
    }

    public fi.pirila.tulospalvelu.Competitor getCompetitorByRecordIndex(int recordIndex) {
        for (fi.pirila.tulospalvelu.Competitor c : competitors) {
            if (c.recordIndex == recordIndex) return c;
        }
        return null;
    }

    /**
     * Look up a competitor by competition number (kilpno), the natural key
     * external systems use. Returns null if no competitor has that number.
     */
    public fi.pirila.tulospalvelu.Competitor getCompetitorByKilpno(int kilpno) {
        for (fi.pirila.tulospalvelu.Competitor c : competitors) {
            if (c.kilpno == kilpno) return c;
        }
        return null;
    }

    /** True when the competition is a relay; see {@link #getRelayService()}. */
    public boolean isRelay() {
        return relay;
    }

    public RelayService getRelayService() {
        return relayService;
    }

    /** The competition's name from KilpSrj.xml, empty before start or if there is none. */
    public String getEventName() {
        if (relay) {
            return relayService.getEvent().name();
        }
        if (kilpFile == null) {
            return "";
        }
        try {
            return fi.pirila.tulospalvelu.relay.RelayClass.readEvent(kilpFile.resolveSibling("KilpSrj.xml")).name();
        } catch (java.io.IOException e) {
            return "";
        }
    }

    public boolean isConnected() {
        if (relay) return relayService.isConnected();
        if (tcpConnection != null) return tcpConnection.isConnected();
        return udpConnection != null && udpConnection.isConnected();
    }

    public boolean isActive() {
        if (relay) return relayService.isConnected();
        if (tcpConnection != null) return tcpConnection.isActive();
        return udpConnection != null && udpConnection.isActive();
    }

    private static final int MAX_RETRIES = 10;
    private static final long RETRY_DELAY_MS = 2000;

    public boolean sendCardChange(int recordIndex, int newBadge) {
        log.info("sendCardChange called: recordIndex={}, newBadge={}, connected={}",
                recordIndex, newBadge, isConnected());
        if (!isConnected()) {
            log.warn("Cannot send card change - not connected to server");
            return false;
        }
        if (kilpFile == null) {
            log.warn("Cannot send card change - KILP.DAT not available");
            return false;
        }

        try {
            int npv = Math.max(1, KilpReader.getNpv());
            int kilppvtpsize = KilpReader.getKilppvtpsize();

            // Mirror C++ HkConsole/HkKilp.cpp:970-973 forward-only propagation, with the
            // "current stage" auto-detected: change applies from the first stage that has
            // not yet been finalised (no result yet, no DNF/DSQ/DNS mark). If every stage
            // is already decided we still update the last one so the user's input isn't
            // silently dropped.
            int startStage = npv - 1;
            for (int i = 0; i < npv; i++) {
                KilpReader.StageStatus s = KilpReader.readStageStatus(kilpFile, recordIndex, i);
                if (!s.hasResult()) {
                    startStage = i;
                    break;
                }
            }
            log.info("Card change record={} newBadge={}: npv={}, startStage={}",
                    recordIndex, newBadge, npv, startStage);

            for (int stage = startStage; stage < npv; stage++) {
                if (!sendCardChangeStage(recordIndex, stage, newBadge, kilppvtpsize)) {
                    log.warn("Card change failed at stage {} (stages [{}..{}) updated, [{}..{}) not)",
                            stage, startStage, stage, stage, npv);
                    return false;
                }
            }
            return true;
        } catch (Exception e) {
            log.error("Card change failed for record={}", recordIndex, e);
            return false;
        }
    }

    private boolean sendCardChangeStage(int recordIndex, int pvIndex, int newBadge, int kilppvtpsize)
            throws Exception {
        byte[] pvData = KilpReader.readPvData(kilpFile, recordIndex, pvIndex);

        for (int attempt = 1; attempt <= MAX_RETRIES; attempt++) {
            CompletableFuture<Boolean> result;
            if (tcpConnection != null) {
                result = tcpConnection.sendKilppvt(recordIndex, pvIndex, pvData, kilppvtpsize, newBadge);
            } else {
                result = udpConnection.sendKilppvt(recordIndex, pvIndex, pvData, kilppvtpsize, newBadge);
            }

            Boolean success = result.get(10, TimeUnit.SECONDS);
            if (Boolean.TRUE.equals(success)) {
                KilpReader.writeBadge(kilpFile, recordIndex, pvIndex, newBadge);
                if (pvIndex == 0) {
                    fi.pirila.tulospalvelu.Competitor comp = getCompetitorByRecordIndex(recordIndex);
                    if (comp != null) comp.badge = newBadge;
                }
                fireEvent(l -> l.onCompetitorData(recordIndex));
                log.info("Card change OK: record={}, pv={}, newBadge={}, attempt={}",
                        recordIndex, pvIndex, newBadge, attempt);
                return true;
            }

            if (attempt < MAX_RETRIES) {
                log.info("Card change NAK'd (record={} pv={} attempt {}/{}), retrying in {}ms...",
                        recordIndex, pvIndex, attempt, MAX_RETRIES, RETRY_DELAY_MS);
                Thread.sleep(RETRY_DELAY_MS);
            } else {
                log.warn("Card change for stage {} rejected after {} attempts: record={}",
                        pvIndex, MAX_RETRIES, recordIndex);
            }
        }
        return false;
    }

    /**
     * Update an existing competitor's record-level fields (sukunimi, etunimi, seura, sarja).
     * Sends a single KILPT message and updates the local KILP.DAT on success.
     * Badge changes are not handled here — call sendCardChange separately.
     */
    public boolean sendCompetitorEdit(int recordIndex, String sukunimi, String etunimi,
                                       String seura, String seuralyh, int piiri, int sarja) {
        // Normalise nulls — Vaadin ComboBox.clear() and a blank @NotBlank-skipped
        // field both arrive as null but the wire format wants empty strings, and
        // downstream search filters then NPE on c.seura.toLowerCase().
        if (sukunimi == null) sukunimi = "";
        if (etunimi  == null) etunimi  = "";
        if (seura    == null) seura    = "";
        if (seuralyh == null) seuralyh = "";
        log.info("sendCompetitorEdit: record={} sukunimi={} etunimi={} seura={} seuralyh={} piiri={} sarja={}",
                recordIndex, sukunimi, etunimi, seura, seuralyh, piiri, sarja);
        if (!isConnected()) {
            log.warn("Cannot send competitor edit - not connected");
            return false;
        }
        if (kilpFile == null) {
            log.warn("Cannot send competitor edit - KILP.DAT not available");
            return false;
        }
        try {
            byte[] record = KilpReader.readFullRecord(kilpFile, recordIndex);
            int kilprecsize0 = record.length;

            // Field offsets (kilp_fields, default sizes from HkDat.cpp:94-119)
            int OFF_PIIRI = 34;
            int OFF_SUKUNIMI = 48, LEN_SUKUNIMI = 25;
            int OFF_ETUNIMI = 98, LEN_ETUNIMI = 25;
            int OFF_SEURA = 180, LEN_SEURA = 32;
            int OFF_SEURALYH = 244, LEN_SEURALYH = 16;
            int OFF_SARJA = 348;
            int OFF_KILPNO = 2;
            int kilpno = (record[OFF_KILPNO] & 0xFF) | ((record[OFF_KILPNO + 1] & 0xFF) << 8);

            TulospalveluProtocol.writeWideString(record, OFF_SUKUNIMI, LEN_SUKUNIMI, sukunimi);
            TulospalveluProtocol.writeWideString(record, OFF_ETUNIMI, LEN_ETUNIMI, etunimi);
            TulospalveluProtocol.writeWideString(record, OFF_SEURA, LEN_SEURA, seura);
            TulospalveluProtocol.writeWideString(record, OFF_SEURALYH, LEN_SEURALYH,
                    seuralyh == null ? "" : seuralyh);
            TulospalveluProtocol.writeInt16LE(record, OFF_PIIRI, (short) piiri);
            TulospalveluProtocol.writeInt16LE(record, OFF_SARJA, (short) sarja);

            for (int attempt = 1; attempt <= MAX_RETRIES; attempt++) {
                CompletableFuture<Boolean> result;
                if (tcpConnection != null) {
                    result = tcpConnection.sendKilpt(recordIndex, kilpno, record, kilprecsize0);
                } else {
                    result = udpConnection.sendKilpt(recordIndex, kilpno, record, kilprecsize0);
                }
                Boolean success = result.get(10, TimeUnit.SECONDS);
                if (Boolean.TRUE.equals(success)) {
                    KilpReader.writeFullRecord(kilpFile, recordIndex, record);
                    fi.pirila.tulospalvelu.Competitor comp = getCompetitorByRecordIndex(recordIndex);
                    if (comp != null) {
                        comp.sukunimi = sukunimi;
                        comp.etunimi = etunimi;
                        comp.seura = seura;
                        comp.seuralyh = seuralyh == null ? "" : seuralyh;
                        comp.piiri = piiri;
                        comp.sarja = sarja;
                        notifyUpdateListeners(comp);
                    }
                    fireEvent(l -> l.onCompetitorData(recordIndex));
                    log.info("Competitor edit OK: record={}, attempt={}", recordIndex, attempt);
                    return true;
                }
                if (attempt < MAX_RETRIES) {
                    log.info("KILPT NAK'd (attempt {}/{}), retrying in {}ms...",
                            attempt, MAX_RETRIES, RETRY_DELAY_MS);
                    Thread.sleep(RETRY_DELAY_MS);
                } else {
                    log.warn("KILPT rejected after {} attempts: record={}", MAX_RETRIES, recordIndex);
                }
            }
            return false;
        } catch (Exception e) {
            log.error("Competitor edit failed for record={}", recordIndex, e);
            return false;
        }
    }

    public boolean sendStatusChange(int recordIndex, char newStatus) {
        log.info("sendStatusChange called: recordIndex={}, newStatus='{}', connected={}",
                recordIndex, newStatus, isConnected());
        if (!isConnected()) {
            log.warn("Cannot send status change - not connected to server");
            return false;
        }
        if (kilpFile == null) {
            log.warn("Cannot send status change - KILP.DAT not available");
            return false;
        }

        try {
            byte[] pvData = KilpReader.readPvData(kilpFile, recordIndex);
            int kilppvtpsize = KilpReader.getKilppvtpsize();

            for (int attempt = 1; attempt <= MAX_RETRIES; attempt++) {
                CompletableFuture<Boolean> result;
                if (tcpConnection != null) {
                    result = tcpConnection.sendStatusChange(recordIndex, pvData, kilppvtpsize, newStatus);
                } else {
                    result = udpConnection.sendStatusChange(recordIndex, pvData, kilppvtpsize, newStatus);
                }

                Boolean success = result.get(10, TimeUnit.SECONDS);
                if (Boolean.TRUE.equals(success)) {
                    KilpReader.writeKeskhyl(kilpFile, recordIndex, newStatus);
                    fi.pirila.tulospalvelu.Competitor comp = getCompetitorByRecordIndex(recordIndex);
                    if (comp != null) {
                        comp.keskhyl = newStatus;
                        notifyUpdateListeners(comp);
                    }
                    fireEvent(l -> l.onStatus(recordIndex, newStatus));
                    log.info("Status change successful: record={}, newStatus='{}', attempt={}",
                            recordIndex, newStatus, attempt);
                    return true;
                }

                if (attempt < MAX_RETRIES) {
                    log.info("Status change NAK'd (attempt {}/{}), retrying in {}ms...", attempt, MAX_RETRIES, RETRY_DELAY_MS);
                    Thread.sleep(RETRY_DELAY_MS);
                } else {
                    log.warn("Status change rejected after {} attempts: record={}", MAX_RETRIES, recordIndex);
                }
            }
            return false;
        } catch (Exception e) {
            log.error("Status change failed for record={}", recordIndex, e);
            return false;
        }
    }

    /**
     * Update pv[0].tlahto by sending a KILPPVT with the modified pv block.
     * VAIN_TULOST splitIndex=-1 only updates va[0].vatulos on the C++ side
     * (HkTls.cpp:850), leaving pv.tlahto stale, so the change never appears
     * on screen. KILPPVT carries the whole pv block which tark_kilp(cn,2)
     * unpacks in full. timeMs == TLAHTO_NOT_SET clears the start time.
     */
    public boolean sendStartTimeChange(int recordIndex, int timeMs) {
        log.info("sendStartTimeChange called: recordIndex={}, timeMs={}, connected={}",
                recordIndex, timeMs, isConnected());
        if (!isConnected()) {
            log.warn("Cannot send start time change - not connected");
            return false;
        }
        if (kilpFile == null) {
            log.warn("Cannot send start time change - KILP.DAT not available");
            return false;
        }
        try {
            byte[] pvData = KilpReader.readPvData(kilpFile, recordIndex, 0);
            int kilppvtpsize = KilpReader.getKilppvtpsize();
            // Modify tlahto in the pv buffer; preserve the existing badge so
            // sendKilppvt's badge-overwrite is a no-op.
            TulospalveluProtocol.writeInt32LE(pvData, 124, timeMs);
            int currentBadge = TulospalveluProtocol.readInt32LE(pvData,
                    TulospalveluProtocol.PV_OFF_BADGE);

            for (int attempt = 1; attempt <= MAX_RETRIES; attempt++) {
                CompletableFuture<Boolean> result = (tcpConnection != null)
                        ? tcpConnection.sendKilppvt(recordIndex, 0, pvData, kilppvtpsize, currentBadge)
                        : udpConnection.sendKilppvt(recordIndex, 0, pvData, kilppvtpsize, currentBadge);
                Boolean success = result.get(10, TimeUnit.SECONDS);
                if (Boolean.TRUE.equals(success)) {
                    KilpReader.writePvData(kilpFile, recordIndex, 0, pvData);
                    fi.pirila.tulospalvelu.Competitor comp = getCompetitorByRecordIndex(recordIndex);
                    if (comp != null) {
                        comp.startTime = timeMs;
                        notifyUpdateListeners(comp);
                    }
                    fireEvent(l -> l.onStartTime(recordIndex, 0, timeMs));
                    log.info("Start time change OK: record={}, timeMs={}, attempt={}",
                            recordIndex, timeMs, attempt);
                    return true;
                }
                if (attempt < MAX_RETRIES) {
                    log.info("Start time change NAK'd (attempt {}/{}), retrying in {}ms...",
                            attempt, MAX_RETRIES, RETRY_DELAY_MS);
                    Thread.sleep(RETRY_DELAY_MS);
                } else {
                    log.warn("Start time change rejected after {} attempts: record={}",
                            MAX_RETRIES, recordIndex);
                }
            }
            return false;
        } catch (Exception e) {
            log.error("Start time change failed for record={}", recordIndex, e);
            return false;
        }
    }

    /**
     * Register a listener for competitor updates from the network.
     * Called on Netty thread — listener must handle UI.access() itself.
     */
    public void addUpdateListener(Consumer<fi.pirila.tulospalvelu.Competitor> listener) {
        updateListeners.add(listener);
    }

    public void removeUpdateListener(Consumer<fi.pirila.tulospalvelu.Competitor> listener) {
        updateListeners.remove(listener);
    }

    /**
     * Register a listener that gets told <em>what</em> changed, not just that
     * something did. Called on a Netty thread — see {@link CompetitionEventListener}.
     */
    public void addEventListener(CompetitionEventListener listener) {
        eventListeners.add(listener);
    }

    public void removeEventListener(CompetitionEventListener listener) {
        eventListeners.remove(listener);
    }

    private void fireEvent(Consumer<CompetitionEventListener> call) {
        for (CompetitionEventListener l : eventListeners) {
            try {
                call.accept(l);
            } catch (Exception e) {
                log.warn("Competition event listener failed", e);
            }
        }
    }

    /**
     * Number of intermediate timing points in this competition (C++
     * kilpparam.valuku). Needed to interpret VAIN_TULOST: split index valuku+1
     * carries a status change rather than a time (HkCom32.cpp:157-165).
     * -1 when KilpSrj.xml wasn't loaded and we cannot tell.
     */
    public int getValuku() {
        return kilpSrjReader != null ? kilpSrjReader.getIntermediaryCount() : -1;
    }

    /** Intermediate timing points of a class, in course order. */
    public List<fi.pirila.tulospalvelu.KilpSrjReader.Intermediary> getIntermediaries(int sarja, int stage) {
        return kilpSrjReader != null ? kilpSrjReader.getIntermediaries(sarja, stage) : List.of();
    }

    /** Short event code from KilpSrj.xml, empty when unknown. */
    public String getEventCode() {
        return kilpSrjReader != null ? kilpSrjReader.getEventCode() : "";
    }

    /** Human-readable event name from KilpSrj.xml, empty when unknown. */
    public String getEventTitle() {
        return kilpSrjReader != null ? kilpSrjReader.getEventTitle() : "";
    }

    /** Sport discipline from KilpSrj.xml, empty when unknown. */
    public String getDiscipline() {
        return kilpSrjReader != null ? kilpSrjReader.getDiscipline() : "";
    }

    /** The competition stage (0-based) this webadmin operates on. Single-day for now. */
    public int getStage() {
        return LOCAL_VAIHE - 1;
    }

    /** Path to the local KILP.DAT mirror, or null before {@link #start}. */
    public Path getKilpFile() {
        return kilpFile;
    }

    /**
     * Latest connection warning detected from the peer's handshake (e.g. the
     * other end is on a different competition day), or null if all is well.
     * The UI polls this and surfaces it as a notification.
     */
    public String getConnectionWarning() {
        return connectionWarning;
    }

    /**
     * The peer announced its identity and competition state in its ALKUT
     * handshake. Compare with ours and record a warning if they disagree — most
     * importantly when the other end is on a different competition day, which
     * makes the connection silently useless. Runs on a Netty thread.
     */
    @Override
    public void onPeerHandshake(String peerMachineId, int peerVaihe, int peerNrec) {
        if (peerVaihe != LOCAL_VAIHE) {
            connectionWarning = "Yhteyden toinen pää (" + peerMachineId
                    + ") on eri kilpailupäivässä: vaihe " + peerVaihe
                    + ", tämä kone vaihe " + LOCAL_VAIHE + ".";
            log.warn(connectionWarning);
        } else if (localNrec > 0 && peerNrec != localNrec) {
            connectionWarning = "Yhteyden toinen pää (" + peerMachineId
                    + ") käyttää eri KILP.DAT:ia: " + peerNrec
                    + " tietuetta, tässä " + localNrec + ".";
            log.warn(connectionWarning);
        } else {
            connectionWarning = null; // handshake matches — clear any stale warning
        }
    }

    // --- Server-initiated updates ---

    @Override
    public void onFullCompetitorRecord(int dk, int entno, byte[] recordData) {
        fi.pirila.tulospalvelu.Competitor comp = getCompetitorByRecordIndex(dk);
        if (comp == null) {
            log.warn("KILPT for unknown record dk={}, entno={}", dk, entno);
            return;
        }
        try {
            KilpReader.ParsedRecord r = KilpReader.parseRecord(recordData);
            comp.kilpno = r.kilpno();
            comp.sukunimi = r.sukunimi();
            comp.etunimi = r.etunimi();
            comp.seura = r.seura();
            comp.seuralyh = r.seuralyh();
            comp.piiri = r.piiri();
            comp.sarja = r.sarja();
            if (kilpFile != null) {
                KilpReader.writeFullRecord(kilpFile, dk, recordData);
            }
            log.info("Server updated full record: dk={}, {} {} ({})", dk, comp.sukunimi, comp.etunimi, comp.seura);
            notifyUpdateListeners(comp);
            fireEvent(l -> l.onCompetitorData(dk));
        } catch (Exception e) {
            log.warn("Failed to apply KILPT for dk={}: {}", dk, e.getMessage());
        }
    }

    @Override
    public void onTimeResult(int dk, int bib, int stage, int splitIndex, int time) {
        // VAIN_TULOST carries one field at a time. The Windows side fires it both
        // when a value lands and when an existing one is cleared (time=0).
        // splitIndex (C++ d.v.vali, see HkCom32.cpp:157-165):
        //   -1        start time (tlahto)
        //    0        finish        -> va[1]
        //    1..valuku  intermediate -> va[n+1]
        //    valuku+1 status (keskhyl); the "time" field is a wchar_t, not a time
        //    valuku+2, +3            penalty fields — not modelled here
        int valuku = getValuku();

        if (valuku >= 0 && splitIndex == valuku + 1) {
            onRemoteStatusChange(dk, (char) (time & 0xFFFF));
            return;
        }
        if (splitIndex < -1 || (valuku >= 0 && splitIndex > valuku)) {
            // Penalty/handicap fields. Writing them through writeTimeResult would
            // index past the va[] array and corrupt the next stage's block.
            log.debug("Ignoring VAIN_TULOST field: dk={} stage={} vali={} valuku={}",
                    dk, stage, splitIndex, valuku);
            return;
        }

        if (kilpFile != null) {
            try {
                KilpReader.writeTimeResult(kilpFile, dk, stage, splitIndex, time);
            } catch (Exception e) {
                log.warn("Failed to write VAIN_TULOST to local KILP.DAT: {}", e.getMessage());
            }
        }

        log.info("Server time result: dk={} bib={} stage={} split={} time={}{}",
                dk, bib, stage, splitIndex, time, time == 0 ? " (cleared)" : "");

        // Reflect finish and start time on the first stage in our Competitor
        // model — those are the columns the grid renders. Splits live only in
        // KILP.DAT and in the live results model.
        fi.pirila.tulospalvelu.Competitor comp = getCompetitorByRecordIndex(dk);
        if (comp != null && stage == 0 && (splitIndex == 0 || splitIndex == -1)) {
            if (splitIndex == 0) {
                comp.finishTime = time;
                if (time == 0) comp.ysija = 0;  // result cleared → drop placement too
            } else {
                comp.startTime = time;
            }
            notifyUpdateListeners(comp);
        }

        if (splitIndex == -1) {
            fireEvent(l -> l.onStartTime(dk, stage, time));
        } else if (splitIndex == 0) {
            fireEvent(l -> l.onFinish(dk, stage, time));
        } else {
            fireEvent(l -> l.onSplit(dk, stage, splitIndex, time));
        }
    }

    /**
     * A status (keskhyl) change made on another machine. Before this was
     * handled, a retirement or disqualification entered in HkMaali never
     * reached webadmin at all — it arrives as VAIN_TULOST with vali=valuku+1,
     * which the time-result path used to drop.
     */
    private void onRemoteStatusChange(int dk, char keskhyl) {
        if (kilpFile != null) {
            try {
                KilpReader.writeKeskhyl(kilpFile, dk, keskhyl);
            } catch (Exception e) {
                log.warn("Failed to write status to local KILP.DAT: {}", e.getMessage());
            }
        }
        fi.pirila.tulospalvelu.Competitor comp = getCompetitorByRecordIndex(dk);
        if (comp != null) {
            comp.keskhyl = keskhyl;
            log.info("Server status change: dk={} {} {} -> '{}'",
                    dk, comp.sukunimi, comp.etunimi, keskhyl);
            notifyUpdateListeners(comp);
        }
        fireEvent(l -> l.onStatus(dk, keskhyl));
    }

    private void notifyUpdateListeners(fi.pirila.tulospalvelu.Competitor comp) {
        for (var l : updateListeners) {
            try { l.accept(comp); } catch (Exception e) { log.warn("Update listener failed", e); }
        }
    }

    @Override
    public void onCompetitorUpdate(int dk, int pv, int valuku, byte[] cpvData) {
        // KILPPVT carries a whole pv block. C++ tark_kilp(cn,2) unpacks the
        // entire cpv via tkilp.pv[..].unpack(cpv) so we mirror that — extracting
        // single fields (only badge) silently drops other changes like tlahto
        // (start time, INT32 LE @ 124).
        //
        // valuku matters: a valuku=0 message is packed with pack0 into a
        // zero-filled buffer, so the trailing va[] time array is padding rather
        // than data. writePvData(.., valuku) mirrors the C++ unpack0/unpack
        // choice so those zeros don't erase locally known split/finish times.
        if (cpvData.length < 132) return;

        int badge  = TulospalveluProtocol.readInt32LE(cpvData, TulospalveluProtocol.PV_OFF_BADGE);
        int tlahto = TulospalveluProtocol.readInt32LE(cpvData, 124);
        char keskhyl = (char) (TulospalveluProtocol.readInt16LE(
                cpvData, TulospalveluProtocol.PV_OFF_KESKHYL) & 0xFFFF);

        fi.pirila.tulospalvelu.Competitor comp = getCompetitorByRecordIndex(dk);
        if (comp != null) {
            comp.badge = badge;
            if (pv == 0) {
                comp.startTime = tlahto;
                comp.keskhyl = keskhyl;
            }
            if (kilpFile != null) {
                try {
                    KilpReader.writePvData(kilpFile, dk, pv, cpvData, valuku);
                } catch (Exception e) {
                    log.warn("Failed to update local KILP.DAT: {}", e.getMessage());
                }
            }
            log.info("Server updated: {} {} pv={} valuku={} emit={} tlahto={} keskhyl='{}'",
                    comp.sukunimi, comp.etunimi, pv, valuku, badge, tlahto, keskhyl);
            notifyUpdateListeners(comp);
        }
        fireEvent(l -> l.onCompetitorData(dk));
    }
}
