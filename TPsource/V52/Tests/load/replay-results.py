#!/usr/bin/env python3
# Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
# Copyright (C) 2015 Pekka Pirila
# Licensed under the GNU General Public License v3 or later; see TPsource/V52/Tp/RestApp.h.
"""Replays the results of a finished HK competition to HkKisaWin.

The program is started on a copy of the competition with the results
removed, and the original split times, finish times and status marks are
then sent to it over its own UDP workstation protocol, in the order they
happened in the race and compressed to a chosen wall time. A real race
can so be watched again through the REST API and the applications that
use it (CIS, mobile status). Only HK (individual competition) data are
supported. Emit card readings (EMIT.DAT) are replayed as EMITT packets at
their original read time (field kirjaus); other messages are not replayed.

  python replay-results.py prepare --src <competition> --out <folder>
      Writes the start state: KILP.DAT without results, the competition
      files (KilpSrj.xml, course files), laskenta.cfg with RESTAPI=1 and a
      receive-only connection YHTEYS1=UDPI:<udp-port>:AUTO, restapi.xml and
      Init.cfg (opens the competition when the program starts in <folder>).
      restapi.xml allows role public without a key and has two fixed test
      keys: CIS_KEY (role commentator) and SAFETY_KEY (role safety).

  python replay-results.py send --src <competition> --minutes 10
      Sends the results of <competition>/KILP.DAT to the running program.

  python replay-results.py check --src <competition> --out <folder>
      Compares the times and status marks of the two KILP.DAT files.

Start state: every split and finish time, place and stage place is cleared,
and the status marks T (accepted), K (did not finish) and H (disqualified)
become '-' (open). Other marks, e.g. E (did not start) and V, are kept,
because they are not race events. Sent as VAIN_TULOST packets, in race
order (start time + result):
  split and finish times as recorded,
  T 60 s, H 120 s and K 300 s of race time after the last time of the
  competitor (after the start when there is none).

Wire format: doc/arkkitehtuuri/tiedonsiirto.md and Tests/load/ResultStream.java
(datagram STX | reply port | station id | frame; frame SOH | id | 255-id |
class | len | checksum | data; ALKUT first; one unacknowledged frame at a
time). Record layout: doc/arkkitehtuuri/tiedostomuodot.md (HK record).
Needs Python 3.8 or newer, no packages.
"""

import argparse
import hashlib
import os
import re
import shutil
import socket
import struct
import sys
import time

SEK = 1000
BASE = 360            # kilprecsize0: fields before the stages
STAGE0 = 152          # kilppvtpsize0: stage fields before the split table
KESKHYL = 128         # stage offset of the status mark (wchar_t)
YSIJA = 150           # stage offset of the place over all stages
REPLAYED = "TKH"      # status marks that are cleared and sent again
DELAY = {"T": 60, "H": 120, "K": 300}   # s of race time after the last time
ALKUT, VAIN_TULOST, EMITT = 0, 3, 6
STATION = b"RP"
DAY = 24 * 3600 * SEK
# emittp (Hk/HkDef.h, 1-byte packing, MAXNLEIMA 50): one EMIT.DAT record is
# one EMITT packet. Offsets of the fields used here; times in 0.1 s (KSEK).
EM_SIZE = 188
EM_BADGE, EM_KILPNO, EM_OSUUS, EM_KIRJAUS = 4, 176, 178, 184


class Competition:
    """KILP.DAT of an HK competition and the layout from KilpSrj.xml."""

    def __init__(self, folder, stage):
        self.folder = folder
        xml = os.path.join(folder, "KilpSrj.xml")
        if not os.path.exists(xml):
            sys.exit("%s not found" % xml)
        text = open(xml, "rb").read().decode("utf-8", "replace")
        if "<Legs>" in text or "<LegCount>" in text:
            sys.exit("%s is a relay; only HK competitions are supported" % folder)
        races = int(re.search(r"<Races>\s*(\d+)", text).group(1))
        self.splits = int(re.search(r"<Intermediaries>\s*(\d+)", text).group(1))
        self.data = bytearray(open(os.path.join(folder, "KILP.DAT"), "rb").read())
        self.numrec = struct.unpack_from("<H", self.data, 6)[0]
        self.recl = len(self.data) // self.numrec
        self.stage_size = STAGE0 + (self.splits + 2) * 8
        if self.recl != BASE + races * self.stage_size or len(self.data) % self.numrec:
            sys.exit("KILP.DAT record size %d does not match %d stage(s) with %d splits"
                     % (self.recl, races, self.splits))
        if not 1 <= stage <= races:
            sys.exit("--stage must be 1..%d" % races)
        self.stage = stage

    def records(self):
        """(record number, bib, stage offset) of the active records."""
        for d in range(1, self.numrec):
            o = d * self.recl
            if struct.unpack_from("<h", self.data, o)[0] != 0:
                continue
            yield d, struct.unpack_from("<H", self.data, o + 2)[0], \
                o + BASE + (self.stage - 1) * self.stage_size

    def start(self, p):
        return struct.unpack_from("<i", self.data, p + STAGE0)[0]        # va[0]

    def time(self, p, point):
        """Result at point: 0 = finish, 1..splits = split; 0 = none."""
        k = 1 if point == 0 else point + 1
        return struct.unpack_from("<i", self.data, p + STAGE0 + k * 8)[0]

    def status(self, p):
        return chr(struct.unpack_from("<H", self.data, p + KESKHYL)[0])

    def emit_file(self):
        """EMIT file of the stage (EMIT<n>.DAT, stage 1 also EMIT.DAT); None if missing."""
        names = ["EMIT%d.DAT" % self.stage] + (["EMIT.DAT"] if self.stage == 1 else [])
        for n in names:
            f = os.path.join(self.folder, n)
            if os.path.exists(f):
                return f
        return None

    def readings(self):
        """(read time in ms of race clock, bib, badge, record) of the card readings."""
        f = self.emit_file()
        if not f:
            return []
        data = open(f, "rb").read()
        if len(data) % EM_SIZE:
            sys.exit("%s size %d is not a multiple of %d" % (f, len(data), EM_SIZE))
        out = []
        for i in range(len(data) // EM_SIZE):
            r = data[i * EM_SIZE:(i + 1) * EM_SIZE]
            badge, = struct.unpack_from("<i", r, EM_BADGE)
            kno, = struct.unpack_from("<h", r, EM_KILPNO)
            kirjaus, = struct.unpack_from("<i", r, EM_KIRJAUS)
            if not badge or kno <= 0:
                continue
            t = kirjaus * 100 % DAY          # 0.1 s; times before t0 are stored negative
            out.append((t, kno, badge, r))
        return out


# ---------------------------------------------------------------- prepare

# Fixed API keys of the replay (local test data only, printed by prepare).
CIS_KEY = "replay-cis"
SAFETY_KEY = "replay-safety"


def sha256(text):
    return hashlib.sha256(text.encode("utf-8")).hexdigest()


def prepare(a):
    c = Competition(a.src, a.stage)
    if os.path.abspath(a.src) == os.path.abspath(a.out):
        sys.exit("--out must be another folder than --src")
    os.makedirs(a.out, exist_ok=True)
    for n in os.listdir(a.out):              # readings of an earlier run
        if re.match(r"(?i)^emit\d*\.dat$", n):
            os.remove(os.path.join(a.out, n))
    cleared = 0
    for d, bib, p in c.records():
        for k in range(1, c.splits + 2):          # va[1] finish, va[2..] splits
            struct.pack_into("<ih", c.data, p + STAGE0 + k * 8, 0, 0)
        struct.pack_into("<h", c.data, p + STAGE0 + 4, 0)
        struct.pack_into("<h", c.data, p + YSIJA, 0)
        if c.status(p) in REPLAYED:
            struct.pack_into("<H", c.data, p + KESKHYL, ord("-"))
            cleared += 1
    open(os.path.join(a.out, "KILP.DAT"), "wb").write(c.data)
    copied = []
    for n in sorted(os.listdir(a.src)):
        if n.lower().endswith(".xml") and n.lower() != "restapi.xml":
            shutil.copy2(os.path.join(a.src, n), os.path.join(a.out, n))
            copied.append(n)
    cfg = os.path.join(os.path.abspath(a.out), "laskenta.cfg")
    with open(cfg, "wb") as f:
        f.write(b"RESTAPI=1\r\nYHTEYS1=UDPI:%d:AUTO\r\n" % a.udp_port)
        if c.emit_file():
            # LAHEMIT1=I (cp1252 A-umlaut): take card readings from connection 1
            f.write(b"L\xc4HEMIT1=I\r\n")
    with open(os.path.join(a.out, "Init.cfg"), "wb") as f:
        f.write(("TULOSP\r\nAVAA\r\nCFG=%s\r\n" % cfg).encode("mbcs" if os.name == "nt" else "utf-8"))
    with open(os.path.join(a.out, "restapi.xml"), "w", encoding="utf-8", newline="\r\n") as f:
        f.write('<?xml version="1.0" encoding="UTF-8"?>\n'
                "<!-- Written by Tests/load/replay-results.py: local use only. -->\n"
                '<restapi version="1">\n'
                '  <server port="%d" bind_address="127.0.0.1" trusted_proxies="127.0.0.1"/>\n'
                '  <auth mode="on" anonymous_roles="public">\n'
                '    <key client_id="replay-cis" description="Replay: CIS" sha256="%s" roles="commentator"/>\n'
                '    <key client_id="replay-safety" description="Replay: dashboard" sha256="%s" roles="safety"/>\n'
                "  </auth>\n"
                "</restapi>\n" % (a.api_port, sha256(CIS_KEY), sha256(SAFETY_KEY)))
    if len(cfg) >= 120:
        print("warning: the cfg path is %d characters; the program may cut paths "
              "of 120 characters or more" % len(cfg))
    print("%s: %d competitors, results cleared, %d status marks reset; copied %s"
          % (a.out, c.numrec - 1, cleared, ", ".join(copied)))
    print("API keys: CIS (commentator) %s, dashboard (safety) %s" % (CIS_KEY, SAFETY_KEY))


# ------------------------------------------------------------------- send

def events(c, emit=True):
    """(race clock, order, text, packet class, packet) for every result and,
    with emit, every card reading, in race order."""
    ev = []
    if emit:
        for t, bib, badge, r in c.readings():
            ev.append((t, 4, "%d card %d read" % (bib, badge), EMITT, r))
    for d, bib, p in c.records():
        tl = c.start(p)
        last = tl
        for point in list(range(1, c.splits + 1)) + [0]:
            t = c.time(p, point)
            if t:
                name = "finish" if point == 0 else "split %d" % point
                ev.append((tl + t, 1 if point else 2, "%d %s %s" % (bib, name, result(t)),
                           VAIN_TULOST, struct.pack("<2xhHhhi10x", d, bib, c.stage - 1, point, t)))
                last = max(last, tl + t)
        st = c.status(p)
        if st in REPLAYED:
            ev.append((last + DELAY[st] * SEK, 3, "%d status %s" % (bib, st), VAIN_TULOST,
                       struct.pack("<2xhHhhH12x", d, bib, c.stage - 1, c.splits + 1, ord(st))))
    ev.sort(key=lambda e: (e[0], e[1]))
    return ev


def result(ms):
    s = ms // SEK
    return "%d:%02d:%02d" % (s // 3600, s // 60 % 60, s % 60)


def checksum(d):       # Tp/TpComY.cpp chksum: 16-bit word sum, odd last byte signed
    s = sum(d[i] | d[i + 1] << 8 for i in range(0, len(d) - 1, 2))
    if len(d) % 2:
        s += struct.unpack("b", d[-1:])[0]
    return s & 0xFFFF


class Link:
    def __init__(self, host, port, numrec, limit):
        self.addr = (host, port)
        self.numrec = numrec
        self.limit = limit
        self.sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.sock.bind(("0.0.0.0", 0))
        self.lport = self.sock.getsockname()[1]
        self.nid = 1

    def exchange(self, cls, data):
        """Sends one frame until it is acknowledged; False after self.limit s."""
        i = self.nid
        dg = struct.pack("<BH2sBBBBHH", 2, self.lport, STATION, 1, i, 255 - i, cls,
                         len(data), checksum(data)) + data
        t0 = time.time()
        while time.time() - t0 < self.limit:
            self.sock.sendto(dg, self.addr)
            self.sock.settimeout(0.1)
            try:
                r, _ = self.sock.recvfrom(64)
            except socket.timeout:
                continue
            except ConnectionResetError:     # Windows: nothing listens on the port
                time.sleep(0.5)
                continue
            if len(r) >= 7 and r[4] == 6 and r[5] == i:        # ACK id
                self.nid = (i + 1) & 0xFF
                return True
            if len(r) >= 5 and r[4] == 21:                     # NAK: inbound slot busy
                time.sleep(0.005)
        return False

    def handshake(self):
        alkut = struct.pack("<B2sBH4x", 1, STATION, 1, self.numrec)   # tunn, kone, vaihe, nrec
        for _ in range(3):
            self.nid = 1
            if self.exchange(ALKUT, alkut):
                return
        sys.exit("no answer to ALKUT from %s:%d: is the program running with "
                 "YHTEYS1=UDPI:%d:AUTO?" % (self.addr + (self.addr[1],)))


def send(a):
    c = Competition(a.src, a.stage)
    ev = events(c, not a.no_emit)
    if not ev:
        sys.exit("no results in %s" % a.src)
    first, last = ev[0][0], ev[-1][0]
    speed = max((last - first) / (a.minutes * 60 * SEK), 1e-9)
    t0 = a.t0 * 3600 * SEK

    def clock(ms):
        ms = (ms + t0) % (24 * 3600 * SEK)
        return "%02d:%02d:%02d" % (ms // 3600000, ms // 60000 % 60, ms // 1000 % 60)

    print("%d saves, race clock %s-%s, %.1fx speed, about %.1f min"
          % (len(ev), clock(first), clock(last), speed, a.minutes * (1 - a.skip / len(ev))))
    link = Link(a.host, a.port, c.numrec, a.limit)
    link.handshake()
    start = time.time()
    if a.skip:
        start -= (ev[min(a.skip, len(ev) - 1)][0] - first) / speed / SEK
    stalls = 0
    for n, (t, _, text, cls, data) in enumerate(ev, 1):
        if n <= a.skip:
            continue
        due = start + (t - first) / speed / SEK
        if due > time.time():
            time.sleep(due - time.time())
        if not link.exchange(cls, data):
            stalls += 1
            print("  no ACK in %.0f s for %d/%d; new ALKUT" % (a.limit, n, len(ev)))
            link.handshake()
            if not link.exchange(cls, data):
                sys.exit("no ACK for %d/%d (%s); continue with --skip %d" % (n, len(ev), text, n - 1))
        if not a.quiet:
            print("%4d/%d %6.1f s  %s  %s" % (n, len(ev), time.time() - start, clock(t), text))
    print("done: %d saves in %.0f s, %d stall(s)" % (len(ev) - a.skip, time.time() - start, stalls))


# ------------------------------------------------------------------ check

def check(a):
    src, out = Competition(a.src, a.stage), Competition(a.out, a.stage)
    if (src.numrec, src.recl) != (out.numrec, out.recl):
        sys.exit("the files have different sizes")
    o = dict((d, p) for d, _, p in out.records())
    diff = 0
    for d, bib, p in src.records():
        q = o.get(d)
        a_ = [src.time(p, k) for k in range(src.splits + 1)] + [src.status(p)]
        b_ = [out.time(q, k) for k in range(src.splits + 1)] + [out.status(q)] if q else None
        if a_ != b_:
            diff += 1
            if diff <= 20:
                print("bib %d: %s / %s" % (bib, a_, b_))
    print("%d competitors, %d differ" % (src.numrec - 1, diff))
    if src.emit_file() and not a.no_emit:
        # The program writes EMIT.DAT itself; compare the readings as a set.
        want = sorted((b, k) for _, k, b, _ in src.readings())
        got = sorted((b, k) for _, k, b, _ in out.readings())
        missing = [x for x in want if x not in got]
        print("%d card readings, %d in the program, %d missing" % (len(want), len(got), len(missing)))
        for b, k in missing[:20]:
            print("missing: bib %d card %d" % (k, b))
        if missing:
            diff += 1
    return 1 if diff else 0


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n\n")[0])
    sub = ap.add_subparsers(dest="cmd", required=True)
    p = sub.add_parser("prepare", help="write the start state without results")
    p.add_argument("--src", required=True, help="folder of the finished competition")
    p.add_argument("--out", required=True, help="new competition folder")
    p.add_argument("--udp-port", type=int, default=15901)
    p.add_argument("--api-port", type=int, default=8080)
    s = sub.add_parser("send", help="send the results to the running program")
    s.add_argument("--src", required=True, help="folder of the finished competition")
    s.add_argument("--minutes", type=float, default=10, help="wall time of the replay")
    s.add_argument("--host", default="127.0.0.1")
    s.add_argument("--port", type=int, default=15901)
    s.add_argument("--skip", type=int, default=0, help="continue after this many saves")
    s.add_argument("--limit", type=float, default=10, help="s to wait for an ACK")
    s.add_argument("--t0", type=int, default=12, help="hour of the program's t0 (clock in the log)")
    s.add_argument("--quiet", action="store_true", help="print only the summary")
    k = sub.add_parser("check", help="compare the replayed KILP.DAT with the original")
    k.add_argument("--src", required=True)
    k.add_argument("--out", required=True)
    for x in (s, k):
        x.add_argument("--no-emit", action="store_true", help="leave out the card readings (EMIT.DAT)")
    for x in (p, s, k):
        x.add_argument("--stage", type=int, default=1, help="stage (day) of a multi-stage competition")
    a = ap.parse_args()
    if hasattr(sys.stdout, "reconfigure"):
        sys.stdout.reconfigure(line_buffering=True)
    return {"prepare": prepare, "send": send, "check": check}[a.cmd](a) or 0


if __name__ == "__main__":
    sys.exit(main())
