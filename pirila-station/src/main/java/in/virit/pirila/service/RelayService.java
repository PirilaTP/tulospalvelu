package in.virit.pirila.service;

import fi.pirila.tulospalvelu.ConfigReader;
import fi.pirila.tulospalvelu.TulospalveluConnection;
import fi.pirila.tulospalvelu.relay.RelayClass;
import fi.pirila.tulospalvelu.relay.RelayKilpReader;
import fi.pirila.tulospalvelu.relay.RelayLayout;
import fi.pirila.tulospalvelu.relay.RelayLeg;
import fi.pirila.tulospalvelu.relay.RelayListener;
import fi.pirila.tulospalvelu.relay.RelayProtocol;
import fi.pirila.tulospalvelu.relay.RelayTeam;
import io.netty.bootstrap.Bootstrap;
import io.netty.channel.Channel;
import io.netty.channel.ChannelInitializer;
import io.netty.channel.EventLoopGroup;
import io.netty.channel.nio.NioEventLoopGroup;
import io.netty.channel.socket.nio.NioDatagramChannel;
import jakarta.annotation.PreDestroy;
import org.slf4j.Logger;
import org.slf4j.LoggerFactory;
import org.springframework.stereotype.Service;

import java.io.IOException;
import java.nio.ByteBuffer;
import java.nio.ByteOrder;
import java.nio.file.Files;
import java.nio.file.Path;
import java.util.Comparator;
import java.util.List;
import java.util.Map;
import java.util.Optional;
import java.util.concurrent.ConcurrentHashMap;
import java.util.concurrent.CopyOnWriteArrayList;
import java.util.concurrent.TimeUnit;
import java.util.function.Consumer;

/**
 * The workstation of a relay competition (ViestiWin, ViestiMaali): the relay
 * connection to the result service, the local copy of the relay KILP.DAT kept up
 * to date from incoming messages, and the changes this station makes (runner
 * order, cards), sent as OSUUST messages. Started by {@link TulospalveluService}
 * when the competition in the data directory is a relay.
 */
@Service
public class RelayService implements RelayListener {

    private static final Logger log = LoggerFactory.getLogger(RelayService.class);

    /** A leg of a team: where a card or a runner is. */
    public record LegRef(RelayTeam team, int leg) {
    }

    private final List<Consumer<RelayTeam>> listeners = new CopyOnWriteArrayList<>();
    private final Map<Integer, RelayTeam> teams = new ConcurrentHashMap<>();   // by record index
    private volatile boolean started;
    private Path kilpFile;
    private RelayLayout layout;
    private List<RelayClass> classes = List.of();
    private RelayClass.EventData event = new RelayClass.EventData("", "", "");
    private TulospalveluConnection connection;
    private EventLoopGroup group;
    private Channel channel;

    /** True if the KilpSrj.xml is that of a relay (FileFormat has Legs, not Races). */
    public static boolean isRelay(Path kilpSrj) {
        try {
            return Files.exists(kilpSrj) && Files.readString(kilpSrj).contains("<Legs>")
                    && RelayLayout.fromKilpSrj(kilpSrj) != null;
        } catch (IOException e) {
            return false;
        }
    }

    public synchronized void start(Path dir) {
        if (started) {
            return;
        }
        kilpFile = dir.resolve("KILP.DAT");
        Path srj = dir.resolve("KilpSrj.xml");
        try {
            layout = RelayLayout.fromKilpSrj(srj);
            classes = RelayClass.read(srj);
            event = RelayClass.readEvent(srj);
            for (RelayTeam t : RelayKilpReader.read(kilpFile, layout)) {
                teams.put(t.recordIndex(), t);
            }
            log.info("Relay competition: {} classes, {} teams, {}", classes.size(), teams.size(), layout);
            Path cfg = dir.resolve("laskenta.cfg");
            if (Files.exists(cfg)) {
                ConfigReader config = new ConfigReader();
                config.read(cfg);
                fi.pirila.tulospalvelu.Connection conn = config.getEmitConnection();
                if (conn == null && !config.getConnections().isEmpty()) {
                    conn = config.getConnections().get(0);
                }
                if (conn != null && !conn.isTcp()) {
                    connect(conn.destAddr(), conn.destPort(), conn.srvPort(),
                            config.getMachineId() != null ? config.getMachineId() : "W1",
                            RelayKilpReader.readNumrec(kilpFile));
                } else {
                    log.warn("Relay: no UDP connection in laskenta.cfg ({}); TCP is not supported for relay yet",
                            config.getConnections());
                }
            }
        } catch (IOException e) {
            throw new RuntimeException("Viestikilpailun avaaminen epäonnistui: " + e.getMessage(), e);
        } catch (InterruptedException e) {
            Thread.currentThread().interrupt();
        }
        started = true;
    }

    private void connect(String host, int port, int srvPort, String machineId, int nrec) throws InterruptedException {
        log.info("Relay UDP connection: {}:{} from port {}, machine {}, nrec {}", host, port, srvPort, machineId, nrec);
        connection = TulospalveluConnection.relay(host, port, machineId, nrec);
        connection.setRelayListener(this);
        group = new NioEventLoopGroup();
        channel = new Bootstrap().group(group).channel(NioDatagramChannel.class)
                .handler(new ChannelInitializer<NioDatagramChannel>() {
                    @Override
                    protected void initChannel(NioDatagramChannel ch) {
                        ch.pipeline().addLast(connection);
                    }
                }).bind(srvPort).sync().channel();
        if (!connection.awaitConnected(5, TimeUnit.SECONDS)) {
            log.warn("Relay handshake with {}:{} not done in 5 s; it is retried", host, port);
        }
    }

    @PreDestroy
    public void shutdown() {
        if (channel != null) {
            channel.close();
        }
        if (group != null) {
            group.shutdownGracefully();
        }
    }

    public boolean isStarted() {
        return started;
    }

    public boolean isConnected() {
        return connection != null && connection.isConnected();
    }

    /** Event code, name and date from KilpSrj.xml. */
    public RelayClass.EventData getEvent() {
        return event;
    }

    public RelayLayout getLayout() {
        return layout;
    }

    public List<RelayClass> getClasses() {
        return classes;
    }

    public Optional<RelayClass> getClass(int index) {
        return classes.stream().filter(c -> c.index() == index).findFirst();
    }

    public String getClassName(int index) {
        return getClass(index).map(RelayClass::id).orElse("?");
    }

    /** Legs of the team's class (the file may have more). */
    public int legCount(RelayTeam team) {
        return getClass(team.classIndex()).map(RelayClass::legs).orElse(team.legs().size());
    }

    public List<RelayTeam> getTeams() {
        return teams.values().stream().sorted(Comparator.comparingInt(RelayTeam::bib)).toList();
    }

    public Optional<RelayTeam> getTeam(int recordIndex) {
        return Optional.ofNullable(teams.get(recordIndex));
    }

    /** Where a card is in use, other than {@code except}. */
    public Optional<LegRef> findCard(int badge, RelayTeam exceptTeam, int exceptLeg) {
        if (badge <= 0) {
            return Optional.empty();
        }
        for (RelayTeam t : getTeams()) {
            for (int leg = 1; leg <= t.legs().size(); leg++) {
                boolean self = exceptTeam != null && t.recordIndex() == exceptTeam.recordIndex() && leg == exceptLeg;
                if (!self && (t.leg(leg).badge() == badge || t.leg(leg).badge2() == badge)) {
                    return Optional.of(new LegRef(t, leg));
                }
            }
        }
        return Optional.empty();
    }

    /**
     * Sets the runner and card of a leg: sent to the result service as OSUUST
     * (name and card), and stored here once it is acknowledged.
     *
     * @return true if the result service acknowledged the change
     */
    public boolean saveRunner(int recordIndex, int leg, String surname, String firstName, int badge) {
        RelayTeam team = teams.get(recordIndex);
        if (team == null || connection == null) {
            return false;
        }
        try {
            byte[] legData = RelayKilpReader.readLeg(kilpFile, layout, recordIndex, leg);
            RelayLeg.putName(legData, 0, surname.trim(), firstName.trim());
            ByteBuffer.wrap(legData).order(ByteOrder.LITTLE_ENDIAN).putInt(RelayLeg.OFF_BADGE, badge);
            int mask = RelayProtocol.LegField.NAME.flag | RelayProtocol.LegField.BADGE.flag;
            boolean ack = connection.sendRelayLeg(recordIndex, team.bib(), leg, mask, legData)
                    .get(10, TimeUnit.SECONDS);
            if (ack) {
                RelayKilpReader.applyLegUpdate(kilpFile, layout, recordIndex, leg, mask, legData);
                refresh(recordIndex);
            }
            return ack;
        } catch (Exception e) {
            log.warn("Relay runner change failed: team {} leg {}: {}", team.bib(), leg, e.toString());
            return false;
        }
    }

    public void addListener(Consumer<RelayTeam> listener) {
        listeners.add(listener);
    }

    public void removeListener(Consumer<RelayTeam> listener) {
        listeners.remove(listener);
    }

    // --- Incoming (RelayListener): applied to the local KILP.DAT as the C++ receiver does ---

    @Override
    public void onRelayLeg(RelayProtocol.LegMessage m) {
        apply(m.dk(), () -> RelayKilpReader.applyLegUpdate(kilpFile, layout, m.dk(), m.leg(), m.mask(), m.legData()));
    }

    @Override
    public void onRelayTime(RelayProtocol.TimeMessage m) {
        apply(m.dk(), () -> RelayKilpReader.writeTime(kilpFile, layout, m.dk(), m.leg(), m.point(), m.time()));
    }

    @Override
    public void onRelayStatus(RelayProtocol.StatusMessage m) {
        apply(m.dk(), () -> RelayKilpReader.writeStatus(kilpFile, layout, m.dk(), m.leg(), m.status(),
                m.penalties(), m.penalty()));
    }

    @Override
    public void onRelayTeam(RelayProtocol.TeamMessage m) {
        apply(m.dk(), () -> RelayKilpReader.writeBase(kilpFile, layout, m.dk(), m.base()));
    }

    private interface Write {
        void run() throws IOException;
    }

    private synchronized void apply(int dk, Write write) {
        try {
            write.run();
            refresh(dk);
        } catch (IOException e) {
            log.warn("Relay message for record {} not stored: {}", dk, e.toString());
        }
    }

    private void refresh(int dk) throws IOException {
        RelayTeam t = RelayKilpReader.readTeam(kilpFile, layout, dk);
        if (t.bib() > 0) {
            teams.put(dk, t);
        } else {
            teams.remove(dk);
        }
        for (Consumer<RelayTeam> l : listeners) {
            try {
                l.accept(t);
            } catch (Exception e) {
                log.warn("Relay listener failed", e);
            }
        }
    }
}
