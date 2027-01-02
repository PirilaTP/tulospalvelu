#!/usr/bin/env python3
# Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
# Copyright (C) 2015 Pekka Pirila
# Licensed under the GNU General Public License v3 or later.
"""End-to-end test of the proxy package through Caddy (requirement V-PRX-25).

Builds the package with paketoi.py, unpacks it into a temporary directory,
adds two test applications (one with an invalid app.json, one with HTML in
its title), starts a fake API on 127.0.0.1 (standard library; answers as
the program does, with the descriptions from doc/api/gen) and Caddy with the
package's Caddyfile, and checks:
  - / redirects to the portal; the portal lists every application, escapes
    app.json values and survives an invalid app.json;
  - /developer/ and /app/mobile-status/ are served, HTML with no-cache;
    /app/ has no directory listing;
  - the API is proxied and the key never appears in Caddy's access log;
  - with a headless Edge or Chrome (optional, skipped if not found): the
    developer guide lists the operations and roles of openapi.json, and
    mobile-status shows the competition, asks for a key when the status
    needs one, and shows the class table when anonymous users may read it;
  - CIS (requirement V-PRX-18): standings, passings, search and competitor
    views show the test data, the key form appears on 401, and every path
    and query parameter the application requested is in openapi.json;
  - CIS over WebSocket (phase 3): the passings view subscribes through
    Caddy and shows a passing that arrives as an event;
  - the Competition Status Dashboard (V-PRX-16..18): summary, in-forest,
    last-seen and, in a relay, changeover views, the key form for the safety
    role, the live indicator after its WebSocket subscription; the optional
    IP restriction of the Caddyfile is valid when switched on;
  - every WebSocket message the applications sent is a client message of
    asyncapi.json with documented fields only (V-PRX-18);
  - application files are revalidated (no-cache) and hashed names are
    cached for a year (V-PRX-15);
  - the result pages of the automatic output file under /results/ (V-PRX-6 b):
    HTML and XML only, no-cache, no directory listing;
  - awards (prize ceremony): a result link per class and whether the top 3 /
    top 10 are known (all finished, running times past the n-th result,
    not started, missing from the start list, hidden results);
  - penalties (shooting range, role entry): a driver page in the unpacked
    package taps buttons and presses keys in the application; one shooting
    is written per request without If-Match, refusals keep the value, relay
    legs are listed and the leg in progress is opened;
  - penalty-laps (penalty loop, role entry): one lap per bib at once, several
    laps at once for one competitor, a confirmation beyond the misses, undo
    from the recent list, refusals; relay leg chosen by its open laps; the
    list of shootings and laps by competitor with its filters;
  - dns (start, role entry): the competitor is shown from the public data
    read without the entry key, marked and returned to open, undone from the
    recent list, a refusal offers force, a list is checked before it is
    sent and every entry gets its own result; relay legs;
  - badge (card change, role entry): the card is set without If-Match, a
    card in use names its holder and opens it, a read card offers force,
    the second card and a relay leg;
  - stream-overlay (1920x1080 graphics of an online control, role
    commentator): the setup page builds the address; the overlay shows the
    competition time before the first passing, then the latest passings with
    the gap to the first (passing clock times or running times) and the
    running time from the first; delay, after, count, race clock, position
    and background from the query string; a key from the fragment; a driver
    page changes the delay with the keys and the address keeps it.

Usage: python -I proxy/tools/e2e.py [--caddy <caddy.exe>] [--browser <exe>]
                                    [--screenshots <dir>]   (phone-sized PNGs)
"""

import argparse
import base64
import hashlib
import html
import http.server
import json
import os
import re
import select
import shutil
import socket
import struct
import subprocess
import sys
import tempfile
import threading
import time
import urllib.error
import urllib.parse
import urllib.request
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
GEN = os.path.join(ROOT, 'doc', 'api', 'gen')
KEY = 'test-commentator-key'
SAFETY_KEY = 'test-safety-key'

COMPETITION = {"name": "E2E-kisa Äänekoski", "date": "2026-11-29", "sport": "orienteering",
               "sub_sport": None, "kind": "individual", "stages": 1, "active_stage": 1,
               "server_time": "2026-11-29T12:00:00+02:00", "active_heat": None}


def counts(registered, results, dnf, dsq, dns):
    return {"registered": registered, "results": results, "dnf": dnf, "dsq": dsq, "dns": dns,
            "open": registered - results - dnf - dsq - dns, "cards_presented": None, "cards_read": None}


STATUS = {"card_system": "emit", "totals": counts(30, 12, 2, 1, 3),
          "by_class": [dict(counts(20, 10, 1, 1, 2), **{"class": "H21"}),
                       dict(counts(10, 2, 1, 0, 1), **{"class": "D21"})]}


# CIS test data (individual competition), shaped as the program answers.
CLASSES = {"classes": [{"id": 1, "name": "H21", "entries": 3, "hidden_results": False},
                       {"id": 2, "name": "D21", "entries": 1, "hidden_results": False}],
           "combinations": []}
CONTROLS = {"controls": [{"code": "31", "x": None, "y": None,
                          "used_in": [{"class": "H21", "index": 1, "occurrence": 1, "distance_m": 2100}]}]}
SPLITS = {"class": "H21", "splits": [
    {"index": 1, "code": "31", "occurrence": 1, "point": "31", "name": "2.1 km", "distance_m": 2100,
     "distance_min_m": 2100, "distance_max_m": 2100, "distance_source": "text", "visibility": 10},
    {"index": 2, "code": "finish", "occurrence": 1, "point": "finish", "name": None, "distance_m": None,
     "distance_min_m": None, "distance_max_m": None, "distance_source": "none", "visibility": 10}]}


def runner(rank, bib, last, t, behind, status="Finished", last_passed=None, age=30):
    def fmt(ms):
        return "%d:%02d" % (ms // 60000, ms // 1000 % 60) if ms is not None else None
    return {"rank": rank, "bib": bib, "first_name": "Anna", "last_name": last, "name": last + " Anna",
            "club": "OK Testi", "club_short": None, "country": "FIN",
            "start_time": "2026-11-29T10:0%d:00+02:00" % bib, "time_ms": t, "time": fmt(t),
            "behind_ms": behind, "behind": ("+" + fmt(behind)) if behind is not None else None,
            "status": status, "status_code": "-", "result_age_s": age if t is not None else None,
            "last_passed": last_passed}


STANDINGS = {
    "finish": [runner(1, 1, "Aalto", 2400000, 0), runner(2, 2, "Berg", 2500000, 100000, age=5000)],
    "31": [runner(1, 2, "Berg", 590000, 0), runner(2, 1, "Aalto", 600000, 10000),
           runner(3, 3, "Kivi", 610000, 20000, "Active",
                  {"point": "31", "index": 1, "time_ms": 610000, "time": "10:10", "rank": 3})],
}


# Awards test data (served when FakeApi.awards is set): the server time is
# 12:00, so a runner who started at 11:00 has run 60 min.
def awards_row(bib, rank, t_min, start, code='-'):
    t = t_min * 60000 if t_min is not None else None
    return {"rank": rank, "bib": bib, "first_name": None, "last_name": None, "name": "Kilpailija %d" % bib,
            "club": None, "club_short": None, "country": None,
            "start_time": "2026-11-29T%s:00+02:00" % start if start else None,
            "time_ms": t, "time": None, "behind_ms": None, "behind": None,
            "status": "Finished" if t is not None else "Active", "status_code": code,
            "result_age_s": None, "last_passed": None}


AWARDS_CLASSES = {"classes": [
    {"id": 1, "name": "H21", "entries": 4, "hidden_results": False, "start_type": "interval"},
    {"id": 2, "name": "D21", "entries": 4, "hidden_results": False, "start_type": "interval"},
    {"id": 3, "name": "H35", "entries": 2, "hidden_results": False, "start_type": "interval"},
    {"id": 4, "name": "D35", "entries": 1, "hidden_results": False, "start_type": "interval"},
    {"id": 5, "name": "H40", "entries": 3, "hidden_results": False, "start_type": "interval"},
    {"id": 6, "name": "Piilo", "entries": 2, "hidden_results": True, "start_type": "interval"},
    {"id": 7, "name": "H45", "entries": 4, "hidden_results": False, "start_type": "interval"}],
    "combinations": []}
_TOP3 = [awards_row(1, 1, 30, "10:01"), awards_row(2, 2, 32, "10:02"), awards_row(3, 3, 34, "10:03")]
AWARDS_STANDINGS = {
    # Three results; the fourth has run 60 min > 34 min: top 3 known, top 10 not.
    "H21": {"finish": _TOP3, "start": _TOP3 + [awards_row(4, None, None, "11:00")]},
    # The fourth has run 10 min < 34 min: top 3 not known yet.
    "D21": {"finish": _TOP3, "start": _TOP3 + [awards_row(4, None, None, "11:50")]},
    # One result and one dnf: everybody has finished, with fewer than three results.
    "H35": {"finish": [awards_row(1, 1, 40, "10:01"), awards_row(2, None, None, "10:02", "K")],
            "start": [awards_row(1, 1, 40, "10:01"), awards_row(2, None, None, "10:02", "K")]},
    # Starts at 12:30: not started yet.
    "D35": {"finish": [], "start": [awards_row(1, None, None, "12:30")]},
    # Three registered, two on the start list.
    "H40": {"finish": [], "start": [awards_row(1, None, None, "11:00"), awards_row(2, None, None, "11:10")]},
    # Start times of the day before (wrong competition date): no running time rule.
    "H45": {"finish": _TOP3, "start": _TOP3 + [dict(awards_row(4, None, None, "11:00"),
                                                    start_time="2026-11-28T11:00:00+02:00")]},
}


def passing(seq, bib, last, t, rank):
    return {"seq": seq, "type": "passing", "recorded_at": "2026-11-29T10:1%d:00+02:00" % seq, "class": "H21",
            "bib": bib, "name": last + " Anna", "club": "OK Testi", "country": None, "point": "split",
            "index": 1, "control_code": 31, "time_ms": t, "time": "%d:%02d" % (t // 60000, t // 1000 % 60),
            "clock_time": "2026-11-29T10:1%d:10+02:00" % seq, "rank": rank, "behind_ms": None,
            "status": "Active", "status_code": "-", "cleared": False}


PASSINGS = [passing(2, 3, "Kivi", 610000, 3), passing(1, 2, "Berg", 590000, 1)]


# Safety picture (phase 3), shaped as the program answers.
def safety_counts(**k):
    c = {"registered": 0, "start_passed": 0, "dns": 0, "in_forest": 0, "finished": 0, "dnf": 0, "dsq": 0,
         "uncertain": 0, "overdue": 0}
    c.update(k)
    return c


LIMITS = {"max_time_min": 240, "leader_factor": 2.0, "start_grace_min": 10}
SAFETY_SUMMARY = {"stale": False, "limits": LIMITS,
                  "totals": safety_counts(registered=30, start_passed=27, dns=3, in_forest=3, finished=21,
                                          dnf=2, dsq=1, uncertain=1, overdue=1),
                  "by_class": [dict(safety_counts(registered=20, in_forest=2, overdue=1, finished=15), **{"class": "H21"}),
                               dict(safety_counts(registered=10, in_forest=1, uncertain=1, finished=6), **{"class": "D21"})],
                  "by_course": [dict(safety_counts(registered=30, in_forest=3), course="A")],
                  "by_start": [dict(safety_counts(registered=30, in_forest=3), start="1")],
                  "by_last_seen": [{"code": "31", "count": 2}, {"code": "start", "count": 1}]}


def in_forest(bib, name, cls, overdue=False, uncertain=None, seen=True):
    return {"bib": bib, "name": name, "club": "OK Testi", "class": cls, "course": "A", "start_place": "1",
            "start_time": "2026-11-29T10:00:00+02:00", "running_ms": 7200000 if overdue else 3000000,
            "running_time": "2:00:00" if overdue else "50:00",
            "last_seen": {"control_code": 31, "index": 1, "time": "2026-11-29T10:20:00+02:00", "distance_m": 2100}
            if seen else None,
            "expected_finish": "2026-11-29T10:45:00+02:00", "card": 123456, "overdue": overdue,
            "limit_ms": 5400000, "limit_source": "leader", "uncertain": uncertain is not None,
            "uncertain_reason": uncertain, "status_code": "-"}


IN_FOREST = [in_forest(11, "Metsä Matti", "H21", overdue=True), in_forest(12, "Polku Pia", "H21"),
             in_forest(21, "Suo Sanna", "D21", uncertain="no_observation", seen=False)]
CHANGEOVER = {"stale": False, "limits": LIMITS,
              "total": {"waiting_before_start": 0, "waiting_for_handover": 7, "finished_unchecked": 2, "total": 9},
              "by_class": [{"class": "H21", "phase": "after_start", "waiting_before_start": 0,
                            "waiting_for_handover": 7, "finished_unchecked": 2, "total": 9}],
              "by_leg": [{"class": "H21", "leg": 2, "waiting_before_start": 0, "waiting_for_handover": 4, "finished_unchecked": 2},
                         {"class": "H21", "leg": 3, "waiting_before_start": 0, "waiting_for_handover": 3, "finished_unchecked": 0}]}
WS_PASSING = dict(passing(3, 1, "Aalto", 600000, 2), recorded_at="2026-11-29T10:13:00+02:00")
IDENTITY = {"class": {"id": 1, "name": "H21"}, "bib": 1, "first_name": "Anna", "last_name": "Aalto",
            "name": "Aalto Anna", "club": "OK Testi", "club_short": None, "country": "FIN",
            "ids": {"iof": 12345, "national": 777}, "status": "Finished", "status_code": "-"}
DETAIL = dict(IDENTITY, start_time="2026-11-29T10:01:00+02:00", splits=[
    {"point": "31", "index": 1, "name": "2.1 km", "time_ms": 600000, "time": "10:00", "rank": 2,
     "behind_ms": 10000, "behind": "+0:10", "clock_time": "2026-11-29T10:11:00+02:00"},
    {"point": "finish", "index": 2, "name": None, "time_ms": 2400000, "time": "40:00", "rank": 1,
     "behind_ms": 0, "behind": "+0:00", "clock_time": "2026-11-29T10:41:00+02:00"}],
    result={"time_ms": 2400000, "time": "40:00", "rank": 1, "behind_ms": 0, "behind": "+0:00"}, running=None)


# Penalties (shooting range) test data: entry key, misses per shooting.
# Individual: 12 open, 99 answers 503 stale_replica to a write, 13 has no
# shootings. Relay team 31: leg 1 done, leg 2 empty, leg 3 parallel runners.
ENTRY_KEY = 'test-entry-key'
ENTRY_MAX = 5


def entry_data():
    return {12: {"name": "Kivi Kalle", "status": "-", "shootings": [None] * 4},
            99: {"name": "Linja Liisa", "status": "-", "shootings": [None] * 4},
            (31, 1): {"name": "Aalto Anna", "status": "-", "shootings": [0, 1]},
            (31, 2): {"name": "Berg Bea", "status": "-", "shootings": [None, None]}}


def penalties_body(bib, leg, rec):
    body = {"bib": bib, "name": rec["name"], "status": rec["status"], "shootings": list(rec["shootings"]),
            "total": sum(s for s in rec["shootings"] if s is not None), "max_misses": ENTRY_MAX}
    if leg:
        body["leg"] = leg
    return body


# Penalty laps: shootings and laps skied. Individual: 12 has 3 misses, 14
# none (a lap asks for confirmation), 99 answers 503 stale_replica to a
# write, 13 has no shootings. Relay team 31: leg 1 done, leg 2 open, leg 3
# parallel runners.
def laps_data():
    return {12: {"name": "Kivi Kalle", "status": "-", "shootings": [2, 1, None, None], "skied": 0},
            14: {"name": "Polku Pekka", "status": "-", "shootings": [0, 0, None, None], "skied": 0},
            99: {"name": "Linja Liisa", "status": "-", "shootings": [1, None, None, None], "skied": 0},
            (31, 1): {"name": "Aalto Anna", "status": "-", "shootings": [0, 1], "skied": 1},
            (31, 2): {"name": "Berg Bea", "status": "-", "shootings": [2, None], "skied": 0}}


def laps_body(bib, leg, rec):
    total = sum(s for s in rec["shootings"] if s is not None)
    body = {"bib": bib, "name": rec["name"], "status": rec["status"], "shootings": list(rec["shootings"]),
            "total": total, "laps_skied": rec["skied"], "laps_open": total - rec["skied"],
            "lap_store": "record" if leg else "local_log"}
    if leg:
        body = dict(list(body.items())[:1] + [("leg", leg)] + list(body.items())[1:])
    return body


# dns and badge: competitor state of the fake API. 'time' = the competitor
# has a time or a read card (POST .../dns answers 409 state_conflict),
# 'readout' = a card has been read (PUT .../badge answers 409 readout_exists).
def entry_ops_data():
    return {12: {"name": "Kivi Kalle", "status": "-", "card": None},
            13: {"name": "Mäki Maija", "status": "-", "card": 4321},
            14: {"name": "Polku Pekka", "status": "-", "card": 555, "time": True},
            15: {"name": "Rasti Riitta", "status": "-", "card": 600, "readout": True},
            99: {"name": "Linja Liisa", "status": "-", "card": None},
            (31, 1): {"name": "Aalto Anna", "status": "T", "card": 7001},
            (31, 2): {"name": "Berg Bea", "status": "-", "card": None}}


def public_detail(bib, rec):
    return {"class": {"id": 1, "name": "H21"}, "bib": bib, "first_name": None, "last_name": None,
            "name": rec["name"], "club": "OK Testi", "status": "Open" if rec["status"] == "-" else "Status",
            "status_code": rec["status"], "start_time": "2026-11-29T10:%02d:00-03:00" % (bib % 60),
            "splits": [], "result": {"time_ms": None, "time": None, "rank": None, "behind_ms": None, "behind": None},
            "running": None}


class FakeApi(http.server.BaseHTTPRequestHandler):
    anonymous_status = False
    competition_forbidden = False  # an operations-only key (403)
    version_requires_key = False   # docs.public = "no"
    seen_keys = []
    forwarded = None
    anonymous_commentator = True   # a setup with auth.anonymous_roles=public,commentator (not the default since K33)
    anonymous_safety = False       # the test lets anonymous users read the safety picture
    relay = False                  # domain relay (changeover)
    awards = False                 # serve the awards test classes and standings
    entry = entry_data()           # penalties records, changed by PUT
    entry_writes = []              # (path, body, If-Match, Authorization) of every PUT
    ops = entry_ops_data()         # dns and badge records
    ops_writes = []                # (method, path, body, If-Match, Authorization) of dns and badge
    laps = laps_data()             # penalty-laps records, changed by POST
    laps_writes = []               # (path, body, If-Match, Authorization) of every POST .../penalty-laps
    requests = []                  # every /api request target, for V-PRX-18
    ws_messages = []               # every WebSocket text message from a client
    ws_upgrades = 0

    def log_message(self, *a):
        pass

    def send_json(self, status, body, extra=None):
        data = json.dumps(body).encode('utf-8')
        self.send_response(status)
        self.send_header('Content-Type', 'application/json; charset=utf-8')
        self.send_header('X-Api-Version', '1.0.0')
        for k, v in (extra or {}).items():
            self.send_header(k, v)
        self.send_header('Content-Length', str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def envelope(self, payload):
        e = {"generated": "2026-11-29T12:00:00+02:00", "stage": 1, "data_version": 0,
             "source": {"mode": "local", "last_update": "2026-11-29T12:00:00+02:00", "last_update_age_s": 0}}
        e.update(payload)
        return e

    # Minimal WebSocket server (RFC 6455) for the applications: hello, then
    # subscribed and one event for each subscribe; the connection stays open
    # until the client closes it or for 8 s.
    def websocket(self):
        key = self.headers.get('Sec-WebSocket-Key', '')
        protos = [p.strip() for p in self.headers.get('Sec-WebSocket-Protocol', '').split(',') if p.strip()]
        if protos and 'tulospalvelu.v1' not in protos:
            return self.send_json(403, {"error": "unsupported_protocol", "message": "Unsupported subprotocol."})
        FakeApi.ws_upgrades += 1
        self.protocol_version = 'HTTP/1.1'   # 101 needs HTTP/1.1
        accept = base64.b64encode(hashlib.sha1((key + '258EAFA5-E914-47DA-95CA-C5AB0DC85B11').encode()).digest()).decode()
        self.send_response(101)
        self.send_header('Upgrade', 'websocket')
        self.send_header('Connection', 'Upgrade')
        self.send_header('Sec-WebSocket-Accept', accept)
        if protos:
            self.send_header('Sec-WebSocket-Protocol', 'tulospalvelu.v1')
        self.end_headers()
        self.close_connection = True

        def frame(obj):
            data = json.dumps(obj).encode('utf-8')
            head = bytes([0x81]) + (bytes([len(data)]) if len(data) < 126 else bytes([126]) + struct.pack('>H', len(data)))
            return head + data

        def send(*objs):
            # Several messages in one write: the headless browser dumps the
            # DOM once it is idle, and does not wait for a later WebSocket
            # frame (the CI runner was slow enough to miss the event).
            self.wfile.write(b''.join(frame(o) for o in objs))
            self.wfile.flush()

        send({"type": "hello", "api_version": "1.0.0", "protocol": "tulospalvelu.v1", "service": "tulospalvelu-rest",
              "application": "HkKisaWin", "domain": "relay" if FakeApi.relay else "individual", "app_version": "5.21",
              "app_build": "test", "stage": 1, "last_seq": 2, "server_time": "2026-11-29T12:00:00+02:00"})
        sock = self.connection
        end = time.time() + 8
        buf = b''
        while time.time() < end:
            r, _, _ = select.select([sock], [], [], 0.2)
            if not r:
                continue
            chunk = sock.recv(4096)
            if not chunk:
                return
            buf += chunk
            while len(buf) >= 6:
                n = buf[1] & 0x7F
                h = 2
                if n == 126:
                    n = struct.unpack('>H', buf[2:4])[0]
                    h = 4
                if len(buf) < h + 4 + n:
                    break
                mask = buf[h:h + 4]
                payload = bytes(b ^ mask[i % 4] for i, b in enumerate(buf[h + 4:h + 4 + n]))
                op = buf[0] & 0x0F
                buf = buf[h + 4 + n:]
                if op == 8:
                    self.wfile.write(bytes([0x88, 2, 3, 0xE8]))
                    return
                if op != 1:
                    continue
                m = json.loads(payload.decode('utf-8'))
                FakeApi.ws_messages.append(m)
                if m.get('op') == 'subscribe':
                    send({"type": "subscribed", "id": m.get('id'), "controls": m.get('controls', []),
                          "classes": m.get('classes', []), "types": m.get('types', []), "active": True, "last_seq": 2},
                         WS_PASSING)

    def safety(self, path):
        auth = self.headers.get('Authorization', '')
        if auth != 'Bearer ' + SAFETY_KEY and not FakeApi.anonymous_safety:
            if auth:
                return self.send_json(403, {"error": "forbidden", "message": "The key's roles do not allow this operation."})
            return self.send_json(401, {"error": "key_required", "message": "An API key is required for this operation."},
                                  {'WWW-Authenticate': 'Bearer'})
        if path == '/api/v1/safety/summary':
            body = dict(SAFETY_SUMMARY)
            if FakeApi.relay:
                body["totals"] = dict(body["totals"], teams_in_forest=2)
            return self.send_json(200, self.envelope(body))
        if path == '/api/v1/safety/in-forest':
            return self.send_json(200, self.envelope({"stale": False, "limits": LIMITS, "competitors": IN_FOREST,
                                                      "count": len(IN_FOREST)}))
        if path == '/api/v1/safety/last-seen':
            return self.send_json(200, self.envelope({"stale": False, "limits": LIMITS, "in_forest": 3,
                                                      "by_last_seen": SAFETY_SUMMARY["by_last_seen"]}))
        if path == '/api/v1/safety/changeover' and FakeApi.relay:
            return self.send_json(200, self.envelope(CHANGEOVER))
        return self.send_json(404, {"error": "not_found", "message": "Unknown path."})

    # Penalties routes as the program answers them (Tp/RestService.cpp):
    # role entry, wrong competition type 400, unknown bib or leg 404, no
    # shootings or parallel runners 422, one shooting written by PUT .../{n}.
    def penalties(self, method, path, auth):
        m = re.fullmatch(r'/api/v1/(?:competitors/(\d+)|teams/(\d+)/legs/(\d+))/penalties(?:/(\d+))?', path)
        if not m:
            return False
        if not auth:
            self.send_json(401, {"error": "key_required", "message": "An API key is required."},
                           {'WWW-Authenticate': 'Bearer'})
            return True
        if auth != 'Bearer ' + ENTRY_KEY:
            self.send_json(403, {"error": "forbidden", "message": "The key's roles do not allow this operation."})
            return True
        leg = int(m.group(3)) if m.group(3) else None
        if (leg is None) == FakeApi.relay:
            code = 'individual_only' if leg is None else 'leg_not_applicable'
            self.send_json(400, {"error": code, "message": "Not in this competition type."})
            return True
        bib = int(m.group(1) or m.group(2))
        rec = FakeApi.entry.get((bib, leg) if leg else bib)
        if rec is None:
            if bib == 13 or (bib, leg) == (31, 3):
                code = 'penalties_not_used' if bib == 13 else 'parallel_leg'
                self.send_json(422, {"error": code, "message": "Cannot enter penalties."})
            elif leg and bib == 31:
                self.send_json(404, {"error": "leg_not_found", "message": "Unknown leg."})
            else:
                code = 'team_not_found' if leg else 'competitor_not_found'
                self.send_json(404, {"error": code, "message": "Unknown bib."})
            return True
        tag = {'ETag': '"r-%d-%d"' % (bib, len(FakeApi.entry_writes))}
        if method == 'GET' and not m.group(4):
            self.send_json(200, penalties_body(bib, leg, rec), dict(tag, **{'Cache-Control': 'no-store'}))
            return True
        if method != 'PUT' or not m.group(4):
            self.send_json(405, {"error": "method_not_allowed", "message": "Method not allowed."})
            return True
        raw = self.rfile.read(int(self.headers.get('Content-Length') or 0))
        try:
            body = json.loads(raw.decode('utf-8'))
        except ValueError:
            body = None
        FakeApi.entry_writes.append((path, body, self.headers.get('If-Match'), auth))
        n = int(m.group(4))
        if not isinstance(body, dict) or set(body) - {'misses', 'reason', 'force'} or 'misses' not in body:
            self.send_json(400, {"error": "invalid_body", "message": "Invalid body."})
        elif bib == 99:
            self.send_json(503, {"error": "stale_replica", "message": "No live link to the main computer."},
                           {'Retry-After': '5'})
        elif not 1 <= n <= len(rec["shootings"]) or (body['misses'] is not None and not 0 <= body['misses'] <= ENTRY_MAX):
            self.send_json(422, {"error": "invalid_penalty", "message": "No such shooting or too many misses."})
        else:
            prev = list(rec["shootings"])
            rec["shootings"][n - 1] = body['misses']
            res = penalties_body(bib, leg, rec)
            res.update(changed=prev != rec["shootings"], previous_shootings=prev)
            self.send_json(200, res, tag)
        return True

    # Penalty laps and the list as the program answers them
    # (Tp/RestService.cpp handlePenaltyLaps, handlePenaltyList).
    def penalty_laps(self, method, path, auth, query=None):
        m = re.fullmatch(r'/api/v1/(?:competitors/(\d+)|teams/(\d+)/legs/(\d+))/penalty-laps', path)
        if not m and path != '/api/v1/penalties':
            return False
        if not auth:
            self.send_json(401, {"error": "key_required", "message": "An API key is required."},
                           {'WWW-Authenticate': 'Bearer'})
            return True
        if auth != 'Bearer ' + ENTRY_KEY:
            self.send_json(403, {"error": "forbidden", "message": "The key's roles do not allow this operation."})
            return True
        if not m:
            filt = (query or {}).get('filter', ['recorded'])[0]
            if method != 'GET' or filt not in ('recorded', 'open', 'all'):
                self.send_json(400, {"error": "invalid_parameter", "message": "filter must be recorded, open or all."})
                return True
            rows = []
            for k in sorted(FakeApi.laps, key=lambda k: k if isinstance(k, tuple) else (k, 0)):
                if isinstance(k, tuple) != FakeApi.relay:
                    continue
                b = laps_body(k[0], k[1], FakeApi.laps[k]) if isinstance(k, tuple) else laps_body(k, None, FakeApi.laps[k])
                row = {x: b[x] for x in ('bib', 'leg', 'name') if x in b}
                row.update({"class": "H21", "status": b["status"], "shootings": b["shootings"], "total": b["total"],
                            "laps_skied": b["laps_skied"], "laps_open": b["laps_open"]})
                recorded = row["laps_skied"] or any(x is not None for x in row["shootings"])
                if filt == 'all' or (filt == 'open' and row["laps_open"] > 0) or (filt == 'recorded' and recorded):
                    rows.append(row)
            self.send_json(200, {"generated": "2026-11-29T12:00:00+02:00", "filter": filt,
                                 "lap_store": "record" if FakeApi.relay else "local_log", "rows": rows,
                                 "count": len(rows)}, {'Cache-Control': 'no-store'})
            return True
        leg = int(m.group(3)) if m.group(3) else None
        if (leg is None) == FakeApi.relay:
            code = 'individual_only' if leg is None else 'leg_not_applicable'
            self.send_json(400, {"error": code, "message": "Not in this competition type."})
            return True
        bib = int(m.group(1) or m.group(2))
        rec = FakeApi.laps.get((bib, leg) if leg else bib)
        if rec is None:
            if bib == 13 or (bib, leg) == (31, 3):
                code = 'penalties_not_used' if bib == 13 else 'parallel_leg'
                self.send_json(422, {"error": code, "message": "Cannot enter penalty laps."})
            elif leg and bib == 31:
                self.send_json(404, {"error": "leg_not_found", "message": "Unknown leg."})
            else:
                code = 'team_not_found' if leg else 'competitor_not_found'
                self.send_json(404, {"error": code, "message": "Unknown bib."})
            return True
        if method == 'GET':
            self.send_json(200, laps_body(bib, leg, rec), {'Cache-Control': 'no-store'})
            return True
        if method != 'POST':
            self.send_json(405, {"error": "method_not_allowed", "message": "Method not allowed."})
            return True
        body = self.read_body()
        FakeApi.laps_writes.append((path, body, self.headers.get('If-Match'), auth))
        n = body.get('laps') if isinstance(body, dict) else None
        if (not isinstance(body, dict) or set(body) - {'laps', 'reason', 'force'} or not isinstance(n, int)
                or isinstance(n, bool) or n == 0 or not -20 <= n <= 20):
            self.send_json(400, {"error": "invalid_body", "message": "Invalid body."})
        elif bib == 99:
            self.send_json(503, {"error": "stale_replica", "message": "No live link to the main computer."},
                           {'Retry-After': '5'})
        elif not 0 <= rec["skied"] + n <= 99:
            self.send_json(422, {"error": "invalid_laps", "message": "Only %d laps have been recorded." % rec["skied"]})
        else:
            prev = rec["skied"]
            rec["skied"] += n
            res = laps_body(bib, leg, rec)
            res.update(changed=True, added=n, previous_laps_skied=prev)
            self.send_json(200, res, {'Cache-Control': 'no-store'})
        return True

    def read_body(self):
        raw = self.rfile.read(int(self.headers.get('Content-Length') or 0))
        if not raw:
            return None
        try:
            return json.loads(raw.decode('utf-8'))
        except ValueError:
            return 'invalid'

    def dns_result(self, bib, leg, rec, changed, message, error=None):
        r = {"kilpno": bib, "bib": bib, "name": rec["name"], "status": rec["status"], "changed": changed,
             "message": message}
        if leg:
            r["leg"] = leg
        if error:
            r["error"] = error
        return r

    # One dns decision, as markCompetitorDns / clearCompetitorDns: returns
    # (http status, body).
    def dns_one(self, method, bib, leg, force):
        rec = FakeApi.ops.get((bib, leg) if leg else bib)
        if rec is None:
            code = ('leg_not_found' if bib == 31 else 'team_not_found') if leg else 'competitor_not_found'
            return 404, {"error": code, "message": "Unknown competitor."}
        if bib == 99:
            return 503, {"error": "stale_replica", "message": "No live link to the main computer."}
        if force:
            return 403, {"error": "force_not_allowed", "message": "force is switched off (entry.allow_force)."}
        if method == 'POST':
            if rec["status"] == 'E':
                return 200, self.dns_result(bib, leg, rec, False, "Oli jo merkitty ei lähteneeksi (DNS)")
            if rec["status"] != '-' or rec.get("time"):
                return 409, self.dns_result(bib, leg, rec, False, "Kilpailijalla on jo aika tai luettu kortti, ei merkitty",
                                            "state_conflict")
            rec["status"] = 'E'
            return 200, self.dns_result(bib, leg, rec, True, "Merkitty ei lähteneeksi (DNS)")
        if rec["status"] == '-':
            return 200, self.dns_result(bib, leg, rec, False, "Oli jo avoin")
        if rec["status"] != 'E':
            return 409, self.dns_result(bib, leg, rec, False, "Tila ei ole ei lähtenyt", "state_conflict")
        rec["status"] = '-'
        return 200, self.dns_result(bib, leg, rec, True, "Palautettu avoimeksi")

    def entry_ops(self, method, path, auth):
        m_dns = re.fullmatch(r'/api/v1/(?:competitors/(\d+)|teams/(\d+)/legs/(\d+))/dns', path)
        m_badge = re.fullmatch(r'/api/v1/(?:competitors/(\d+)|teams/(\d+)/legs/(\d+))/badge', path)
        batch = path == '/api/v1/dns'
        if not (m_dns or m_badge or batch):
            return False
        if not auth:
            self.send_json(401, {"error": "key_required", "message": "An API key is required."},
                           {'WWW-Authenticate': 'Bearer'})
            return True
        if auth != 'Bearer ' + ENTRY_KEY:
            self.send_json(403, {"error": "forbidden", "message": "The key's roles do not allow this operation."})
            return True
        body = self.read_body()
        FakeApi.ops_writes.append((method, path, body, self.headers.get('If-Match'), auth))
        if body == 'invalid':
            self.send_json(400, {"error": "invalid_body", "message": "Invalid body."})
            return True
        body = body or {}
        force = bool(body.get('force'))
        if batch:
            if method != 'POST' or not isinstance(body.get('entries'), list):
                self.send_json(400, {"error": "invalid_body", "message": "Invalid body."})
                return True
            results = []
            for e in body['entries']:
                bib, leg = (e, None) if isinstance(e, int) else (e.get('bib'), e.get('leg'))
                if (leg is None) == FakeApi.relay:
                    self.send_json(400, {"error": "invalid_body", "message": "Leg in a relay only."})
                    return True
                st, r = self.dns_one('POST', bib, leg, force)
                row = {"bib": bib, "http_status": st, "changed": bool(r.get("changed")), "name": r.get("name"),
                       "status": r.get("status"), "error": r.get("error"), "message": r["message"]}
                if leg:
                    row["leg"] = leg
                results.append(row)
            self.send_json(200, {"generated": "2026-11-29T12:00:00+02:00", "total": len(results), "results": results,
                                 "changed": sum(r["changed"] for r in results),
                                 "failed": sum(1 for r in results if r["error"])})
            return True
        m = m_dns or m_badge
        leg = int(m.group(3)) if m.group(3) else None
        if (leg is None) == FakeApi.relay:
            code = 'individual_only' if leg is None else 'leg_not_applicable'
            self.send_json(400, {"error": code, "message": "Not in this competition type."})
            return True
        bib = int(m.group(1) or m.group(2))
        if m_dns:
            if method not in ('POST', 'DELETE'):
                self.send_json(405, {"error": "method_not_allowed", "message": "Method not allowed."})
                return True
            st, r = self.dns_one(method, bib, leg, force)
            self.send_json(st, r)
            return True
        if method != 'PUT':
            self.send_json(405, {"error": "method_not_allowed", "message": "Method not allowed."})
            return True
        rec = FakeApi.ops.get((bib, leg) if leg else bib)
        card = body.get('card')
        if rec is None:
            self.send_json(404, {"error": "competitor_not_found", "message": "Unknown competitor."})
        elif not isinstance(card, int) or set(body) - {'card', 'slot', 'rental', 'reason', 'force'}:
            self.send_json(400, {"error": "invalid_body", "message": "Invalid body."})
        elif bib == 99:
            self.send_json(503, {"error": "stale_replica", "message": "No live link to the main computer."})
        elif body.get('slot') == 1:
            self.send_json(422, {"error": "second_card_not_used", "message": "The competition does not use a second card."})
        else:
            holder = next((k for k, v in FakeApi.ops.items() if v["card"] == card and k != ((bib, leg) if leg else bib)), None)
            if holder is not None:
                h = {"error": "card_in_use", "message": "The card is in use.",
                     "holder": holder[0] if isinstance(holder, tuple) else holder}
                if isinstance(holder, tuple):
                    h["holder_leg"] = holder[1]
                self.send_json(409, h)
            elif rec.get("readout") and not force:
                self.send_json(409, {"error": "readout_exists", "message": "A card has been read."})
            elif force:
                self.send_json(403, {"error": "force_not_allowed", "message": "force is switched off (entry.allow_force)."})
            else:
                prev = rec["card"]
                rec["card"] = card
                r = {"bib": bib, "name": rec["name"], "slot": 0, "card": card, "rental": bool(body.get('rental')),
                     "previous_card": prev, "changed": prev != card, "readout_kept": False}
                if leg:
                    r["leg"] = leg
                else:
                    r["stages"] = [1] if prev != card else []
                self.send_json(200, r)
        return True

    def do_PUT(self):
        path = self.path.split('?')[0]
        FakeApi.requests.append(self.path)
        auth = self.headers.get('Authorization', '')
        if not self.penalties('PUT', path, auth) and not self.entry_ops('PUT', path, auth):
            self.send_json(404, {"error": "not_found", "message": "Unknown path."})

    def do_POST(self):
        path = self.path.split('?')[0]
        FakeApi.requests.append(self.path)
        auth = self.headers.get('Authorization', '')
        if not self.penalty_laps('POST', path, auth) and not self.entry_ops('POST', path, auth):
            self.send_json(404, {"error": "not_found", "message": "Unknown path."})

    def do_DELETE(self):
        path = self.path.split('?')[0]
        FakeApi.requests.append(self.path)
        if not self.entry_ops('DELETE', path, self.headers.get('Authorization', '')):
            self.send_json(404, {"error": "not_found", "message": "Unknown path."})

    def do_GET(self):
        path = self.path.split('?')[0]
        query = urllib.parse.parse_qs(self.path.split('?', 1)[1]) if '?' in self.path else {}
        auth = self.headers.get('Authorization', '')
        if path.startswith('/api'):
            FakeApi.requests.append(self.path)
        if auth:
            FakeApi.seen_keys.append(auth)
        FakeApi.forwarded = self.headers.get('Forwarded')
        if path == '/api/health':
            return self.send_json(200, {"status": "ok"})
        if path == '/api/version' and FakeApi.version_requires_key and not auth:
            return self.send_json(401, {"error": "key_required", "message": "An API key is required."},
                                  {'WWW-Authenticate': 'Bearer'})
        if path == '/api/version':
            return self.send_json(200, {"service": "tulospalvelu-rest", "application": "HkKisaWin",
                                        "domain": "relay" if FakeApi.relay else "individual", "app_version": "5.21",
                                        "api_version": "1.0.0",
                                        "features": {"websocket": True, "safety": True, "entry": True}})
        if path == '/api/v1/ping':
            if auth == 'Bearer ' + ENTRY_KEY or auth == 'Bearer ' + KEY:
                return self.send_json(200, {"ok": True, "connected": True})
            return self.send_json(401, {"error": "key_required", "message": "An API key is required."},
                                  {'WWW-Authenticate': 'Bearer'})
        if self.penalties('GET', path, auth):
            return None
        if self.penalty_laps('GET', path, auth, query):
            return None
        if path == '/api/v1/competition' and auth == 'Bearer ' + ENTRY_KEY:
            # An entry key has no public role (Tp/RestAuth.cpp expandRoles).
            return self.send_json(403, {"error": "forbidden", "message": "The key's roles do not allow this operation."})
        if path == '/api/v1/ws' and self.headers.get('Upgrade', '').lower() == 'websocket':
            return self.websocket()
        if path.startswith('/api/v1/safety/'):
            return self.safety(path)
        if path in ('/api/v1/openapi.json', '/api/v1/asyncapi.json'):
            with open(os.path.join(GEN, path.rsplit('/', 1)[1]), 'rb') as f:
                return self.send_json(200, json.loads(f.read()))
        if path == '/api/v1/competition' and FakeApi.competition_forbidden:
            return self.send_json(403, {"error": "forbidden", "message": "The key's roles do not allow this operation."})
        if path == '/api/v1/competition':
            return self.send_json(200, self.envelope(COMPETITION))
        if path == '/api/v1/status':
            if auth != 'Bearer ' + KEY and not FakeApi.anonymous_status:
                return self.send_json(401, {"error": "key_required", "message": "An API key is required."},
                                      {'WWW-Authenticate': 'Bearer'})
            return self.send_json(200, self.envelope(STATUS))
        if FakeApi.awards and path == '/api/v1/classes':
            return self.send_json(200, self.envelope(AWARDS_CLASSES))
        m = re.fullmatch(r'/api/v1/classes/([^/]+)/standings', path)
        if FakeApi.awards and m:
            name = urllib.parse.unquote(m.group(1))
            point = query.get('point', ['finish'])[0]
            if name not in AWARDS_STANDINGS:
                return self.send_json(404, {"error": "not_found", "message": "Unknown class."})
            rows = AWARDS_STANDINGS[name].get(point, [])
            if point == 'finish' and 'dnf' not in query.get('include', [''])[0]:
                rows = [r for r in rows if r["rank"] is not None]
            return self.send_json(200, self.envelope({"class": {"id": 1, "name": name},
                                                      "point": {"point": point, "index": None, "name": None},
                                                      "count": len(rows), "rows": rows}))
        if path == '/api/v1/classes':
            return self.send_json(200, self.envelope(CLASSES))
        if path == '/api/v1/controls':
            return self.send_json(200, self.envelope(CONTROLS))
        if path == '/api/v1/classes/H21/splits':
            return self.send_json(200, self.envelope(SPLITS))
        if path == '/api/v1/classes/H21/standings':
            point = query.get('point', ['finish'])[0]
            rows = STANDINGS.get(point, [])
            return self.send_json(200, self.envelope({"class": {"id": 1, "name": "H21"},
                                                      "point": {"point": point, "index": 2 if point == 'finish' else 1, "name": None},
                                                      "count": len(rows), "rows": rows}),
                                  {'ETag': '"v1-0000000000000000-1"', 'Cache-Control': 'no-cache'})
        commentator = auth == 'Bearer ' + KEY or FakeApi.anonymous_commentator
        if path.startswith('/api/v1/controls/') and path.endswith('/passings') or path == '/api/v1/competitors':
            if not commentator:
                return self.send_json(401, {"error": "key_required", "message": "An API key is required."},
                                      {'WWW-Authenticate': 'Bearer'})
        if path == '/api/v1/controls/31/passings':
            since = int(query.get('since', ['0'])[0])
            items = [x for x in PASSINGS if x["seq"] > since]
            return self.send_json(200, self.envelope({"control": "31", "last_seq": 2, "gap": False,
                                                      "more": False, "passings": items}))
        if path == '/api/v1/competitors':
            name = query.get('name', [''])[0].lower()
            hits = [IDENTITY] if name and name in 'aalto anna' else []
            return self.send_json(200, self.envelope({"count": len(hits), "more": False, "competitors": hits}))
        if path == '/api/v1/competitors/1':
            return self.send_json(200, self.envelope(DETAIL))
        m = re.fullmatch(r'/api/v1/(competitors|teams)/(\d+)', path)
        if m:
            # An entry key has no public role (Tp/RestAuth.cpp expandRoles).
            if auth == 'Bearer ' + ENTRY_KEY:
                return self.send_json(403, {"error": "forbidden", "message": "The key's roles do not allow this operation."})
            bib = int(m.group(2))
            if m.group(1) == 'competitors' and not FakeApi.relay and bib in FakeApi.ops:
                return self.send_json(200, self.envelope(public_detail(bib, FakeApi.ops[bib])))
            if m.group(1) == 'teams' and FakeApi.relay and bib == 31:
                legs = []
                for (b, leg), rec in sorted((k, v) for k, v in FakeApi.ops.items() if isinstance(k, tuple)):
                    legs.append({"leg": leg, "runner": {"first_name": None, "last_name": None, "name": rec["name"]},
                                 "status": "Status", "status_code": rec["status"], "time_ms": None, "time": None,
                                 "rank": None, "behind_ms": None, "behind": None})
                return self.send_json(200, self.envelope({"class": {"id": 2, "name": "H21 viesti"}, "bib": 31,
                                                          "team": {"name": "Testiseura 1"}, "club": "Testiseura",
                                                          "country": None, "legs": legs}))
            code = 'team_not_found' if m.group(1) == 'teams' else 'competitor_not_found'
            return self.send_json(404, {"error": code, "message": "Unknown bib."})
        return self.send_json(404, {"error": "not_found", "message": "Unknown path."})


def spec_violations(requests):
    """Requests whose path is not in openapi.json, or that use a query
    parameter the operation does not document (V-PRX-18)."""
    with open(os.path.join(GEN, 'openapi.json'), encoding='utf-8') as f:
        spec = json.load(f)
    params = spec.get('components', {}).get('parameters', {})
    ops = []
    for template, item in spec['paths'].items():
        rx = re.compile('^' + re.sub(r'[{][^}]+[}]', '[^/]+', template.replace('.', '[.]')) + '$')
        names = set()
        for prm in item.get('get', {}).get('parameters', []):
            if '$ref' in prm:
                prm = params.get(prm['$ref'].rsplit('/', 1)[1], {})
            if prm.get('in') == 'query':
                names.add(prm.get('name'))
        ops.append((rx, names))
    bad = []
    for target in requests:
        path, _, q = target.partition('?')
        found = [names for rx, names in ops if rx.match(path)]
        if not found:
            bad.append(target)
            continue
        unknown = set(urllib.parse.parse_qs(q)) - found[0]
        if unknown:
            bad.append('%s (undocumented: %s)' % (target, ', '.join(sorted(unknown))))
    return bad


def ws_violations(messages):
    """Client WebSocket messages that are not client messages of
    asyncapi.json, or use fields or event types it does not document
    (V-PRX-18)."""
    with open(os.path.join(GEN, 'asyncapi.json'), encoding='utf-8') as f:
        spec = json.load(f)
    by_op = {}
    for name, msg in spec['components']['messages'].items():
        props = msg.get('payload', {}).get('properties', {})
        op = props.get('op', {}).get('const')
        if op:
            by_op[op] = props
    bad = []
    for m in messages:
        props = by_op.get(m.get('op'))
        if props is None:
            bad.append('unknown op %r' % m.get('op'))
            continue
        extra = set(m) - set(props)
        if extra:
            bad.append('%s: undocumented %s' % (m.get('op'), ', '.join(sorted(extra))))
        enum = props.get('types', {}).get('items', {}).get('enum')
        if enum and any(t not in enum for t in m.get('types', [])):
            bad.append('%s: undocumented type in %s' % (m.get('op'), m.get('types')))
    return bad


# Test driver for the penalties application, written into the unpacked
# package only: loads the application in a same-origin iframe, taps buttons
# and presses keys as the operator would, and writes what it saw as JSON into
# #out for dump_dom. ?mode=individual or ?mode=relay.
PENALTIES_DRIVER = r'''<!doctype html>
<meta charset="utf-8">
<pre id="out">pending</pre>
<script>
'use strict';
const out = {};
const sleep = ms => new Promise(r => setTimeout(r, ms));
async function waitFor(fn, ms) {
  const end = Date.now() + (ms || 5000);
  while (Date.now() < end) {
    try { const v = fn(); if (v) return v; } catch (e) { /* not yet */ }
    await sleep(50);
  }
  return null;
}
function frame(hash) {
  document.querySelectorAll('iframe').forEach(f => f.remove());
  return new Promise(res => {
    const f = document.createElement('iframe');
    f.onload = () => res(f.contentDocument);
    f.src = '/app/penalties/' + hash;
    document.body.append(f);
  });
}
const btn = (d, n, m) => d.querySelector('.shot[data-n="' + n + '"] button[data-m="' + m + '"]');
const pressed = (d, n) => { const b = d.querySelector('.shot[data-n="' + n + '"] button[aria-pressed="true"]');
  return b ? b.dataset.m : 'none'; };
const text = (d, id) => d.getElementById(id).textContent;
const focusRow = d => { const r = d.activeElement && d.activeElement.closest && d.activeElement.closest('.shot');
  return r ? r.dataset.n : ''; };

async function individual(d) {
  d = await frame('#bib=12');
  await waitFor(() => d.querySelectorAll('.shot').length === 4);
  out.rows = d.querySelectorAll('.shot').length;
  out.name = text(d, 'c-name');
  out.buttons = [...d.querySelectorAll('.shot[data-n="1"] .misses button')].map(b => b.textContent);
  out.focusStart = focusRow(d);
  await waitFor(() => /kisa/.test(text(d, 'title')), 2000);
  out.title = text(d, 'title');
  out.details = text(d, 'details');
  out.link = text(d, 'link');
  btn(d, 1, '2').click();
  await waitFor(() => /tallennettu/.test(text(d, 'c-saved')));
  out.saved1 = text(d, 'c-saved');
  out.pressed1 = pressed(d, 1);
  const b = btn(d, 2, '0');
  b.focus();
  b.dispatchEvent(new KeyboardEvent('keydown', { key: '1', bubbles: true }));
  await waitFor(() => pressed(d, 2) === '1' && focusRow(d) === '3');
  out.pressed2 = pressed(d, 2);
  out.focusAfterKey = focusRow(d);
  out.total = text(d, 'c-total');
  btn(d, 1, '').click();
  await waitFor(() => pressed(d, 1) === '');
  out.cleared1 = pressed(d, 1);
  out.totalAfterClear = text(d, 'c-total');

  d = await frame('#bib=99');
  await waitFor(() => d.querySelectorAll('.shot').length === 4);
  btn(d, 1, '1').click();
  await waitFor(() => /pääkoneeseen/.test(text(d, 'c-saved')));
  out.stale = text(d, 'c-saved');
  out.staleLink = d.getElementById('link').className;
  out.stalePressed = pressed(d, 1);
  out.staleRow = d.querySelector('.shot[data-n="1"]').className;

  d = await frame('#bib=13');
  await waitFor(() => !d.getElementById('c-note').hidden);
  out.noShootings = text(d, 'c-note');
  d = await frame('#bib=404');
  await waitFor(() => !d.getElementById('c-note').hidden);
  out.notFound = text(d, 'c-note');
  out.recent = [...d.querySelectorAll('#recent-list li')].map(li => li.textContent);
}

async function relay(d) {
  d = await frame('#bib=31');
  await waitFor(() => d.querySelectorAll('#legs button').length === 3 && d.querySelectorAll('.shot').length === 2);
  out.legs = [...d.querySelectorAll('#legs button')].map(b => b.textContent);
  out.selected = [...d.querySelectorAll('#legs button')].findIndex(b => b.getAttribute('aria-pressed') === 'true') + 1;
  out.name = text(d, 'c-name');
  out.details = text(d, 'details');
  btn(d, 1, '0').click();
  await waitFor(() => /tallennettu/.test(text(d, 'c-saved')));
  out.saved = text(d, 'c-saved');
  out.pressed1 = pressed(d, 1);
  out.hash = d.defaultView.location.hash;
  d.querySelectorAll('#legs button')[2].click();
  await waitFor(() => !d.getElementById('c-note').hidden);
  out.parallel = text(d, 'c-note');
  out.parallelRows = d.querySelectorAll('.shot').length;
}

(async () => {
  sessionStorage.setItem('tulospalvelu.key', '%KEY%');
  if (location.search.indexOf('show') >= 0) {   // screenshots: the application with the key
    location.replace('/app/penalties/#bib=12');
    return;
  }
  sessionStorage.removeItem('tulospalvelu.penalties.recent');
  try {
    if (location.search.indexOf('relay') >= 0) await relay(); else await individual();
  } catch (e) { out.error = String(e); }
  out.done = true;
  document.getElementById('out').textContent = JSON.stringify(out);
})();
</script>
'''


# Test drivers of the dns and badge applications, as PENALTIES_DRIVER.
ENTRY_DRIVER_HEAD = r'''<!doctype html>
<meta charset="utf-8">
<pre id="out">pending</pre>
<script>
'use strict';
const out = {};
const sleep = ms => new Promise(r => setTimeout(r, ms));
async function waitFor(fn, ms) {
  const end = Date.now() + (ms || 5000);
  while (Date.now() < end) {
    try { const v = fn(); if (v) return v; } catch (e) { /* not yet */ }
    await sleep(50);
  }
  return null;
}
function frame(hash) {
  document.querySelectorAll('iframe').forEach(f => f.remove());
  return new Promise(res => {
    const f = document.createElement('iframe');
    f.onload = () => res(f.contentDocument);
    f.src = '/app/%APP%/' + hash;
    document.body.append(f);
  });
}
const text = (d, id) => d.getElementById(id).textContent;
const shown = (d, id) => !d.getElementById(id).hidden;
const recent = d => [...d.querySelectorAll('#recent-list li')].map(li => li.textContent);
'''

ENTRY_DRIVER_TAIL = r'''
(async () => {
  sessionStorage.setItem('tulospalvelu.key', '%KEY%');
  if (location.search.indexOf('show') >= 0) {
    location.replace('/app/%APP%/#bib=12');
    return;
  }
  sessionStorage.removeItem('tulospalvelu.%APP%.recent');
  try {
    if (location.search.indexOf('relay') >= 0) await relay(); else await individual();
  } catch (e) { out.error = String(e); }
  out.done = true;
  document.getElementById('out').textContent = JSON.stringify(out);
})();
</script>
'''

DNS_DRIVER = ENTRY_DRIVER_HEAD + r'''
async function individual() {
  let d = await frame('#bib=12');
  await waitFor(() => text(d, 'c-name') === 'Kivi Kalle');
  out.name = text(d, 'c-name');
  out.facts = text(d, 'c-facts');
  out.status = text(d, 'c-status');
  out.markShown = shown(d, 'mark');
  out.reopenShown = shown(d, 'reopen');
  out.focusMark = d.activeElement === d.getElementById('mark');
  await waitFor(() => /kisa/.test(text(d, 'title')), 2000);
  out.title = text(d, 'title');
  out.link = text(d, 'link');
  d.getElementById('mark').click();
  await waitFor(() => /Merkitty/.test(text(d, 'c-result')));
  out.marked = text(d, 'c-result');
  out.statusAfter = text(d, 'c-status');
  out.reopenAfter = shown(d, 'reopen') && !shown(d, 'mark');
  out.bibReady = d.activeElement === d.getElementById('bib') && d.getElementById('bib').value === '';
  d.getElementById('reopen').click();
  await waitFor(() => /Palautettu/.test(text(d, 'c-result')));
  out.reopened = text(d, 'c-result');
  out.statusReopened = text(d, 'c-status');
  d.getElementById('mark').click();
  await waitFor(() => /Merkitty/.test(text(d, 'c-result')));
  const undo = d.querySelector('#recent-list li button');
  out.undoButtons = d.querySelectorAll('#recent-list li button').length;
  undo.click();
  await waitFor(() => /palautettu avoimeksi/.test(recent(d)[0] || ''));
  out.recentAfterUndo = recent(d);

  d = await frame('#bib=14');
  await waitFor(() => text(d, 'c-name') === 'Polku Pekka');
  d.getElementById('mark').click();
  await waitFor(() => d.querySelector('#c-result button'));
  out.conflict = text(d, 'c-result');
  d.querySelector('#c-result button').click();
  await waitFor(() => /ohittaa/.test(text(d, 'c-result')));
  out.forceRefused = text(d, 'c-result');

  d = await frame('#bib=99');
  await waitFor(() => text(d, 'c-name') === 'Linja Liisa');
  d.getElementById('mark').click();
  await waitFor(() => /pääkoneeseen/.test(text(d, 'c-result')));
  out.stale = text(d, 'c-result');
  out.staleLink = d.getElementById('link').className;

  d = await frame('#bib=404');
  await waitFor(() => shown(d, 'c-note'));
  out.notFound = text(d, 'c-note');
  out.notFoundMark = shown(d, 'mark');

  d.getElementById('list').open = true;
  d.getElementById('list-text').value = '12 13, 12 x7';
  d.getElementById('list-check').click();
  out.listBad = text(d, 'list-note');
  out.listBadSend = shown(d, 'list-send');
  d.getElementById('list-text').value = '12\n13 404';
  d.getElementById('list-check').click();
  out.listSendText = text(d, 'list-send');
  d.getElementById('list-send').click();
  await waitFor(() => d.querySelectorAll('#list-results li').length === 3);
  out.listNote = text(d, 'list-note');
  out.listResults = [...d.querySelectorAll('#list-results li')].map(li => li.className + ':' + li.textContent);
}

async function relay() {
  const d = await frame('#bib=31');
  await waitFor(() => d.querySelectorAll('#legs button').length === 2);
  out.legs = [...d.querySelectorAll('#legs button')].map(b => b.textContent);
  out.selected = [...d.querySelectorAll('#legs button')].findIndex(b => b.getAttribute('aria-pressed') === 'true') + 1;
  out.name = text(d, 'c-name');
  d.getElementById('mark').click();
  await waitFor(() => /Merkitty/.test(text(d, 'c-result')));
  out.marked = text(d, 'c-result');
  out.hash = d.defaultView.location.hash;
  out.legsAfter = [...d.querySelectorAll('#legs button')].map(b => b.textContent);
  d.getElementById('list').open = true;
  d.getElementById('list-text').value = '31-2 31';
  d.getElementById('list-check').click();
  out.listBad = text(d, 'list-note');
}
''' + ENTRY_DRIVER_TAIL

BADGE_DRIVER = ENTRY_DRIVER_HEAD + r'''
function enter(d, card) {
  d.getElementById('newcard').value = card;
  d.getElementById('cardform').requestSubmit();
}

async function individual() {
  let d = await frame('#bib=12');
  await waitFor(() => text(d, 'c-name') === 'Kivi Kalle');
  out.name = text(d, 'c-name');
  out.focusCard = d.activeElement === d.getElementById('newcard');
  enter(d, '777');
  await waitFor(() => /tallennettu/.test(text(d, 'c-result')));
  out.saved = text(d, 'c-result');
  out.bibReady = d.activeElement === d.getElementById('bib') && d.getElementById('newcard').value === '';
  d = await frame('#bib=13');
  await waitFor(() => text(d, 'c-name') === 'Mäki Maija');
  d.getElementById('rental').value = 'yes';
  enter(d, '778');
  await waitFor(() => /tallennettu/.test(text(d, 'c-result')));
  out.replaced = text(d, 'c-result');
  enter(d, '555');
  await waitFor(() => d.querySelector('#c-result button'));
  out.inUse = text(d, 'c-result');
  d.querySelector('#c-result button').click();
  await waitFor(() => text(d, 'c-bib') === '14' && text(d, 'c-name') === 'Polku Pekka');
  out.openedHolder = text(d, 'c-bib') + ' ' + text(d, 'c-name');
  out.hash = d.defaultView.location.hash;

  d = await frame('#bib=15');
  await waitFor(() => text(d, 'c-name') === 'Rasti Riitta');
  enter(d, '888');
  await waitFor(() => d.querySelector('#c-result button'));
  out.readout = text(d, 'c-result');
  d.querySelector('#c-result button').click();
  await waitFor(() => /ohittaa/.test(text(d, 'c-result')));
  out.forceRefused = text(d, 'c-result');

  d = await frame('#bib=12');
  await waitFor(() => text(d, 'c-name') === 'Kivi Kalle');
  d.getElementById('second').checked = true;
  enter(d, '999');
  await waitFor(() => /yksi kortti/.test(text(d, 'c-result')));
  out.second = text(d, 'c-result');
  d.getElementById('second').checked = false;
  enter(d, 'abc');
  out.invalid = text(d, 'c-result');

  d = await frame('#bib=99');
  await waitFor(() => text(d, 'c-name') === 'Linja Liisa');
  enter(d, '1234');
  await waitFor(() => /pääkoneeseen/.test(text(d, 'c-result')));
  out.stale = text(d, 'c-result');
  out.recent = recent(d);
}

async function relay() {
  const d = await frame('#bib=31&leg=2');
  await waitFor(() => d.querySelectorAll('#legs button').length === 2 && text(d, 'c-name') === 'Berg Bea');
  out.selected = [...d.querySelectorAll('#legs button')].findIndex(b => b.getAttribute('aria-pressed') === 'true') + 1;
  enter(d, '7001');
  await waitFor(() => d.querySelector('#c-result button'));
  out.inUse = text(d, 'c-result');
  enter(d, '7002');
  await waitFor(() => /tallennettu/.test(text(d, 'c-result')));
  out.saved = text(d, 'c-result');
}
''' + ENTRY_DRIVER_TAIL


# stream-overlay: the delay keys. The overlay starts 6500 s behind the
# fake server's 12:00:00, at 10:11:40: Berg (10:11:10) is shown, Kivi
# (10:12:10) not yet; 13 x PageDown (65 s) brings Kivi in.
OVERLAY_DRIVER = ENTRY_DRIVER_HEAD.replace('%APP%', 'stream-overlay') + r'''
(async () => {
  try {
    const d = await frame('?control=31&errors=0&delay=6500');
    const rows = () => d.querySelectorAll('#o-rows li').length;
    await waitFor(() => rows() >= 1);
    await sleep(300);
    out.rowsBefore = rows();
    const w = d.defaultView;
    const press = k => d.dispatchEvent(new w.KeyboardEvent('keydown', { key: k, bubbles: true }));
    for (let i = 0; i < 13; i++) press('PageDown');
    await sleep(300);
    out.rowsAfter = rows();
    out.search = w.location.search;
    out.hud = text(d, 'o-hud');
    out.hudShown = shown(d, 'o-hud');
    press('ArrowUp'); press('+');
    out.search2 = w.location.search;
    press('h');
    out.help = text(d, 'o-hud');
    press('0');
    out.search3 = w.location.search;
  } catch (e) { out.error = String(e); }
  out.done = true;
  document.getElementById('out').textContent = JSON.stringify(out);
})();
</script>
'''

LAPS_DRIVER = ENTRY_DRIVER_HEAD + r'''
const MODE_KEY = 'tulospalvelu.penalty-laps.mode';
function submitBib(d, value) {
  d.getElementById('bib').value = value;
  d.getElementById('bibform').requestSubmit();
}
const result = d => text(d, 'result');

async function individual() {
  sessionStorage.setItem(MODE_KEY, 'single');
  let d = await frame('');
  await waitFor(() => shown(d, 'entry') && shown(d, 'bibform'));
  out.go = text(d, 'bib-go');
  out.legColHidden = d.defaultView.getComputedStyle(d.querySelector('th.leg-col')).display === 'none';
  submitBib(d, '12');
  await waitFor(() => /kirjattu/.test(result(d)));
  out.single = result(d);
  out.bibReady = d.activeElement === d.getElementById('bib') && d.getElementById('bib').value === '';
  submitBib(d, '12');
  await waitFor(() => /Kierretty 2/.test(result(d)));
  out.single2 = result(d);
  out.store = text(d, 'store-note');
  submitBib(d, '14');
  await waitFor(() => shown(d, 'confirm'));
  out.confirm = text(d, 'confirm-text');
  d.getElementById('confirm-no').click();
  await waitFor(() => /Ei kirjattu/.test(result(d)));
  out.notRecorded = result(d);
  submitBib(d, '13');
  await waitFor(() => /ammuntoja/.test(result(d)));
  out.noShootings = result(d);
  submitBib(d, '404');
  await waitFor(() => /ei löydy/.test(result(d)));
  out.notFound = result(d);
  submitBib(d, '99');
  await waitFor(() => /pääkoneeseen/.test(result(d)));
  out.stale = result(d);
  out.staleLink = d.getElementById('link').className;

  d.getElementById('mode-count').click();
  out.goCount = text(d, 'bib-go');
  submitBib(d, '12');
  await waitFor(() => shown(d, 'c-actions') && text(d, 'c-bib') === '12' && text(d, 'c-open') === '1');
  out.cardOpen = text(d, 'c-open');
  out.shootings = text(d, 'c-shootings');
  out.countValue = d.getElementById('count').value;
  out.focusCount = d.activeElement === d.getElementById('count');
  d.getElementById('count').value = '3';
  d.getElementById('add').click();
  await waitFor(() => shown(d, 'confirm'));
  out.confirm2 = text(d, 'confirm-text');
  d.getElementById('confirm-yes').click();
  await waitFor(() => /3 kierrosta kirjattu/.test(result(d)));
  out.count = result(d);
  out.countClass = d.getElementById('result').className;
  out.recent = recent(d);
  const undo = d.querySelector('#recent-list li button');
  out.undoButtons = d.querySelectorAll('#recent-list li button').length;
  undo.click();
  await waitFor(() => /3 kierrosta peruttu/.test(result(d)));
  out.undone = result(d);
  out.recentAfterUndo = recent(d);
  d.getElementById('take-one').click();
  await waitFor(() => /1 kierros peruttu/.test(result(d)));
  out.takeOne = result(d);

  d.getElementById('tab-list').click();
  await waitFor(() => d.querySelectorAll('#list-body tr').length === 3);
  out.hashList = d.defaultView.location.hash;
  out.listRows = [...d.querySelectorAll('#list-body tr')].map(tr => [...tr.cells].map(c => c.textContent).join('|'));
  out.listSummary = text(d, 'list-summary');
  const f = d.getElementById('filter');
  f.value = 'open';
  f.dispatchEvent(new Event('change'));
  await waitFor(() => d.querySelectorAll('#list-body tr').length === 2);
  out.openRows = [...d.querySelectorAll('#list-body tr')].map(tr => tr.cells[0].textContent);
  d.querySelector('#list-body tr').click();
  await waitFor(() => shown(d, 'entry') && text(d, 'c-bib') === '12' && shown(d, 'c-actions'));
  out.fromList = text(d, 'c-bib') + ' ' + text(d, 'c-name');
  out.modeAfterList = d.getElementById('mode-count').getAttribute('aria-pressed');
}

async function relay() {
  sessionStorage.setItem(MODE_KEY, 'single');
  const d = await frame('');
  await waitFor(() => shown(d, 'entry') && shown(d, 'bibform'));
  out.label = text(d, 'bib-label');
  submitBib(d, '31');
  await waitFor(() => /kirjattu/.test(result(d)));
  out.single = result(d);
  out.hash = d.defaultView.location.hash;
  out.legs = [...d.querySelectorAll('#legs button')].map(b => b.textContent);
  submitBib(d, '31-1');
  await waitFor(() => shown(d, 'confirm'));
  out.confirm = text(d, 'confirm-text');
  d.getElementById('confirm-no').click();
  d.getElementById('tab-list').click();
  await waitFor(() => d.querySelectorAll('#list-body tr').length === 2);
  out.listRows = [...d.querySelectorAll('#list-body tr')].map(tr => [...tr.cells].map(c => c.textContent).join('|'));
  out.legColShown = d.defaultView.getComputedStyle(d.querySelector('th.leg-col')).display !== 'none';
  out.store = text(d, 'store-note');
}
''' + ENTRY_DRIVER_TAIL


# A clock in the browser's 12-hour format: the apps must not show one.
AMPM = re.compile(r'\d\d?[:.]\d\d(?:[:.]\d\d)?\s?[AaPp]\.?[Mm]')


def driver_result(dom):
    m = re.search(r'<pre id="out">(.*?)</pre>', dom, re.S)
    try:
        return json.loads(html.unescape(m.group(1))) if m else {}
    except ValueError:
        return {}


def free_port():
    s = socket.socket()
    s.bind(('127.0.0.1', 0))
    p = s.getsockname()[1]
    s.close()
    return p


class NoRedirect(urllib.request.HTTPRedirectHandler):
    def redirect_request(self, *a, **k):
        return None


def get(url, headers=None, follow=True):
    opener = urllib.request.build_opener() if follow else urllib.request.build_opener(NoRedirect)
    req = urllib.request.Request(url, headers=headers or {})
    try:
        with opener.open(req, timeout=10) as r:
            return r.status, dict(r.headers), r.read().decode('utf-8', 'replace')
    except urllib.error.HTTPError as e:
        return e.code, dict(e.headers), e.read().decode('utf-8', 'replace')


def find_browser(arg):
    if arg:
        return arg
    for p in (r'C:\Program Files (x86)\Microsoft\Edge\Application\msedge.exe',
              r'C:\Program Files\Microsoft\Edge\Application\msedge.exe',
              r'C:\Program Files\Google\Chrome\Application\chrome.exe'):
        if os.path.isfile(p):
            return p
    for n in ('google-chrome', 'google-chrome-stable', 'chromium', 'chromium-browser', 'msedge'):
        p = shutil.which(n)
        if p:
            return p
    return None


def browser_args(browser, profile):
    args = [browser, '--headless=new', '--disable-gpu', '--no-first-run', '--hide-scrollbars',
            '--user-data-dir=' + profile, '--virtual-time-budget=8000']
    if sys.platform.startswith('linux'):
        args.append('--no-sandbox')   # CI containers often lack the user namespaces it needs
    return args


def dump_dom(browser, url, profile):
    out = subprocess.run(browser_args(browser, profile) + ['--dump-dom', url], capture_output=True, timeout=90)
    return out.stdout.decode('utf-8', 'replace')


def screenshot(browser, url, profile, path, size='504,900'):  # 504 = smallest headless window
    subprocess.run(browser_args(browser, profile) + ['--window-size=' + size, '--screenshot=' + path, url],
                   capture_output=True, timeout=90)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--caddy', default=os.environ.get('CADDY') or shutil.which('caddy'))
    ap.add_argument('--browser')
    ap.add_argument('--screenshots', help='directory for phone-sized screenshots (needs a browser)')
    a = ap.parse_args()
    if not a.caddy:
        sys.exit('caddy not found: install Caddy 2 or give --caddy')

    work = tempfile.mkdtemp(prefix='tp-proxy-e2e-')
    results = []

    def check(name, ok, detail=''):
        ok = bool(ok)    # a failed re.search is None; sum() needs booleans
        results.append(ok)
        print('%s %s%s' % ('ok  ' if ok else 'FAIL', name, (' - ' + detail) if detail and not ok else ''))

    caddy = None
    try:
        subprocess.run([sys.executable, '-I', os.path.join(HERE, 'paketoi.py'), 'paketoi', '--version', 'e2e',
                        '--out', work], check=True, stdout=subprocess.DEVNULL)
        with zipfile.ZipFile(os.path.join(work, 'tulospalvelu-proxy-e2e.zip')) as z:
            z.extractall(work)
        pkg = os.path.join(work, 'tulospalvelu-proxy')
        os.makedirs(os.path.join(pkg, 'app', 'broken'))
        with open(os.path.join(pkg, 'app', 'broken', 'app.json'), 'w') as f:
            f.write('{ this is not json')
        with open(os.path.join(pkg, 'app', 'broken', 'index.html'), 'w') as f:
            f.write('<p>broken</p>')
        os.makedirs(os.path.join(pkg, 'app', 'escape-test'))
        with open(os.path.join(pkg, 'app', 'escape-test', 'app.json'), 'w') as f:
            json.dump({"name": "escape-test", "title": "<script>alert(1)</script>", "description": "a & b",
                       "version": "0.1", "roles": [], "api": "v1"}, f)
        with open(os.path.join(pkg, 'app', 'escape-test', 'index.html'), 'w') as f:
            f.write('<p>escape</p>')

        api_port, web_port = free_port(), free_port()
        srv = http.server.ThreadingHTTPServer(('127.0.0.1', api_port), FakeApi)
        threading.Thread(target=srv.serve_forever, daemon=True).start()

        with open(os.path.join(pkg, 'Caddyfile'), encoding='utf-8') as f:
            cf = f.read()
        cf = cf.replace('http://USER_NETWORK_ADDRESS:80', 'http://127.0.0.1:%d' % web_port)
        cf = cf.replace('bind USER_NETWORK_ADDRESS', 'bind 127.0.0.1')
        cf = cf.replace('127.0.0.1:8080', '127.0.0.1:%d' % api_port)
        cf = cf.replace('auto_https off', 'auto_https off\n\tadmin off')
        with open(os.path.join(pkg, 'Caddyfile.e2e'), 'w', encoding='utf-8') as f:
            f.write(cf)
        # Result pages of the automatic output file (V-PRX-6 b): a folder of
        # its own with HTML, XML and a file that must not be served.
        results_dir = os.path.join(work, 'results')
        os.makedirs(results_dir)
        for name, text in (('index.html', '<p>Tulokset</p>'), ('H21.html', '<p>H21 tulokset</p>'),
                           ('tulos.xml', '<?xml version="1.0"?><ResultList/>'), ('KILP.DAT', 'data'),
                           ('notes.txt', 'private')):
            with open(os.path.join(results_dir, name), 'w', encoding='utf-8') as f:
                f.write(text)
        env = dict(os.environ, TULOSPALVELU_PROXY_ROOT=pkg, TULOSPALVELU_RESULTS_DIR=results_dir)
        caddy = subprocess.Popen([a.caddy, 'run', '--config', 'Caddyfile.e2e', '--adapter', 'caddyfile'],
                                 cwd=pkg, env=env, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
        base = 'http://127.0.0.1:%d' % web_port

        # The optional IP restriction of the dashboard (V-PRX-16), switched on,
        # is a valid configuration.
        on = re.sub(r'(?m)^(\t\t)# ?(@dashboard_outside \{|\tpath /app/dashboard/\*|\tnot remote_ip [^\n]+|\}|respond @dashboard_outside[^\n]+)$',
                    r'\1\2', cf)
        switched = on.count('@dashboard_outside') == 2 and '# respond @dashboard_outside' not in on
        with open(os.path.join(pkg, 'Caddyfile.ip'), 'w', encoding='utf-8') as f:
            f.write(on)
        ad = subprocess.run([a.caddy, 'adapt', '--config', 'Caddyfile.ip', '--adapter', 'caddyfile'], cwd=pkg,
                            capture_output=True, env=env)
        check('Caddyfile: the dashboard IP restriction is valid when switched on (V-PRX-16)',
              switched and ad.returncode == 0 and b'remote_ip' in ad.stdout, ad.stderr.decode('utf-8', 'replace')[-300:])
        for _ in range(50):
            try:
                if get(base + '/api/health')[0] == 200:
                    break
            except OSError:
                pass
            time.sleep(0.2)

        st, hd, _ = get(base + '/', follow=False)
        check('/ redirects to /portal/', st in (301, 302, 308) and hd.get('Location') == '/portal/', '%s %s' % (st, hd.get('Location')))
        st, hd, portal = get(base + '/portal/')
        check('portal 200, no-cache', st == 200 and hd.get('Cache-Control') == 'no-cache', str(st))
        check('portal lists mobile-status from app.json',
              'Competition status' in portal and '/app/mobile-status/' in portal and 'commentator or operations' in portal)
        check('portal survives invalid app.json', '/app/broken/' in portal and 'app.json is missing or invalid' in portal)
        check('portal escapes app.json values', '&lt;script&gt;' in portal and '<script>alert' not in portal and 'a &amp; b' in portal)
        check('portal links to the developer guide', '/developer/' in portal)
        st, hd, dev = get(base + '/developer/')
        check('developer guide 200', st == 200 and 'Adding an application' in dev and 'Access and roles' in dev, str(st))
        st, hd, page = get(base + '/app/mobile-status/')
        check('mobile-status 200, HTML no-cache', st == 200 and hd.get('Cache-Control') == 'no-cache' and 'app.js' in page, str(st))
        st, hd, _ = get(base + '/app/mobile-status/app.json')
        check('app.json served', st == 200)
        st, hd, _ = get(base + '/app/mobile-status/app.js')
        check('app.js revalidated on every load (no-cache, V-PRX-15)', st == 200 and hd.get('Cache-Control') == 'no-cache',
              '%s %s' % (st, hd.get('Cache-Control')))
        with open(os.path.join(pkg, 'app', 'escape-test', 'app.0123abcd.js'), 'w') as f:
            f.write('// hashed\n')
        st, hd, _ = get(base + '/app/escape-test/app.0123abcd.js')
        check('hashed file cached for a year (V-PRX-15)', st == 200 and 'immutable' in (hd.get('Cache-Control') or ''),
              '%s %s' % (st, hd.get('Cache-Control')))
        st, hd, page = get(base + '/app/cis/')
        check('cis 200, HTML no-cache', st == 200 and hd.get('Cache-Control') == 'no-cache' and 'app.js' in page, str(st))
        check('portal lists cis', 'Commentator (CIS)' in portal and '/app/cis/' in portal)
        st, _, _ = get(base + '/app/')
        check('no directory listing at /app/', st == 404, str(st))
        st, _, _ = get(base + '/api/v1/status')
        check('API proxied: status without key 401', st == 401, str(st))
        st, _, body = get(base + '/api/v1/status', {'Authorization': 'Bearer ' + KEY})
        check('API proxied: status with key 200', st == 200 and '"by_class"' in body, str(st))
        get(base + '/api/v1/status', {'Forwarded': 'for=6.6.6.6;proto=https'})
        check('Forwarded: Caddy appends the client address to a faked header',
              FakeApi.forwarded == 'for=6.6.6.6;proto=https, for=127.0.0.1', str(FakeApi.forwarded))
        get(base + '/api/v1/status')
        check('Forwarded: Caddy writes the client address', FakeApi.forwarded == 'for=127.0.0.1', str(FakeApi.forwarded))
        st, _, _ = get(base + '/nothing')
        check('unknown path 404', st == 404, str(st))
        st, hd, _ = get(base + '/results', follow=False)
        check('/results redirects to /results/ (V-PRX-6 b)', st in (301, 302, 308) and hd.get('Location') == '/results/',
              '%s %s' % (st, hd.get('Location')))
        st, hd, page = get(base + '/results/')
        check('results: index.html, no-cache (V-PRX-6 b)',
              st == 200 and 'Tulokset' in page and hd.get('Cache-Control') == 'no-cache', '%s %s' % (st, hd.get('Cache-Control')))
        st, hd, page = get(base + '/results/H21.html')
        check('results: class page served', st == 200 and 'H21 tulokset' in page, str(st))
        st, hd, page = get(base + '/results/tulos.xml')
        check('results: XML served as XML', st == 200 and 'xml' in (hd.get('Content-Type') or ''),
              '%s %s' % (st, hd.get('Content-Type')))
        for name in ('KILP.DAT', 'notes.txt', 'missing.html'):
            st, _, _ = get(base + '/results/' + name)
            check('results: %s not served' % name, st == 404, str(st))
        os.remove(os.path.join(results_dir, 'index.html'))
        st, _, page = get(base + '/results/')
        check('results: no directory listing without index.html', st == 404 and 'KILP.DAT' not in page, str(st))

        browser = find_browser(a.browser)
        if not browser:
            print('skip browser checks: no Edge or Chrome found')
        else:
            prof = os.path.join(work, 'profile')
            dom = dump_dom(browser, base + '/developer/', prof)
            check('browser: developer guide lists operations from openapi.json',
                  '/api/v1/status' in dom and 'commentator, operations' in dom and 'getStatus' not in dom.split('<table')[0])
            check('browser: developer guide lists WebSocket messages', 'server to client' in dom and 'subscribe' in dom)
            dom = dump_dom(browser, base + '/app/mobile-status/', prof)
            check('browser: mobile-status shows the competition', 'E2E-kisa Äänekoski' in dom)
            check('browser: mobile-status shows the server time from the API string',
                  'server time 12:00:00' in dom and not AMPM.search(dom), str(re.findall(r'server time [^<]*', dom)[:1]))
            check('browser: mobile-status asks for a key on 401',
                  re.search(r'<form id="keyform"[^>]*>', dom) is not None and 'hidden' not in re.search(r'<form id="keyform"[^>]*>', dom).group(0))
            FakeApi.anonymous_status = True
            dom = dump_dom(browser, base + '/app/mobile-status/', prof)
            check('browser: key form hidden when the status is readable',
                  re.search(r'<form id="keyform"[^>]*hidden', dom) is not None)
            rows = re.findall(r'<tr[^>]*><td>([^<]*)</td><td class="num">(\d+)</td><td class="num">(\d+)</td></tr>', dom)
            check('browser: mobile-status class table (open / finished)',
                  rows == [('H21', '6', '12'), ('D21', '6', '3')], str(rows))
            check('browser: mobile-status totals',
                  'id="total-open">12<' in dom and 'id="total-finished">15<' in dom)
            FakeApi.competition_forbidden = True
            dom = dump_dom(browser, base + '/app/mobile-status/', prof)
            rows = re.findall(r'<tr[^>]*><td>([^<]*)</td><td class="num">(\d+)</td><td class="num">(\d+)</td></tr>', dom)
            check('browser: mobile-status shows the counts when competition is 403 (operations key)',
                  rows == [('H21', '6', '12'), ('D21', '6', '3')] and 'E2E-kisa' not in dom, str(rows))
            FakeApi.competition_forbidden = False
            FakeApi.anonymous_status = False
            FakeApi.version_requires_key = True
            dom = dump_dom(browser, base + '/app/mobile-status/', prof)
            form = re.search(r'<form id="keyform"[^>]*>', dom)
            check('browser: mobile-status asks for a key when /api/version is 401 (docs.public = no)',
                  form is not None and 'hidden' not in form.group(0) and 'Enter an API key' in dom)
            FakeApi.version_requires_key = False

            # Awards (prize ceremony): no key needed (role public).
            FakeApi.awards = True
            FakeApi.requests = []
            check('portal lists awards without a key', 'Palkintojenjako' in portal and '/app/awards/' in portal)
            dom = dump_dom(browser, base + '/app/awards/', prof)
            arows = {}
            for tr in re.findall(r'<tr data-class="[^"]*".*?</tr>', dom, re.S):
                name = re.search(r'data-class="([^"]*)"', tr).group(1)
                arows[name] = (re.sub(r'\s+', ' ', re.sub(r'<[^>]+>', ' ', tr)).strip(), tr)
            check('browser: awards lists every class',
                  list(arows) == ['H21', 'D21', 'H35', 'D35', 'H40', 'Piilo', 'H45'], str(list(arows)))
            check('browser: awards links the class result list',
                  'href="/api/v1/results/classes/H21.html"' in dom and 'href="/api/v1/results.html"' in dom)

            def has(name, *texts):
                return name in arows and all(t in arows[name][0] for t in texts)
            check('browser: awards top 3 known when the runners on the course are past the 3rd time',
                  has('H21', 'Selvillä 1 radalla, ei voi enää yltää', 'Ei vielä tuloksia 3 / 10')
                  and 'class="top3"' in arows['H21'][1], arows.get('H21', ('',))[0])
            check('browser: awards top 3 open while a runner can still reach it',
                  has('D21', 'Ei vielä 1 radalla voi vielä yltää'), arows.get('D21', ('',))[0])
            check('browser: awards known when everybody finished (fewer results than places)',
                  has('H35', 'Selvillä kaikki maalissa, tuloksia 1'), arows.get('H35', ('',))[0])
            check('browser: awards open while somebody has not started',
                  has('D35', 'Ei vielä tuloksia 0 / 3'), arows.get('D35', ('',))[0])
            check('browser: awards open while a registered competitor is not on the start list',
                  has('H40', '1 ilmoittautunutta ei ole lähtölistalla'), arows.get('H40', ('',))[0])
            check('browser: awards uses no running time when the start times are not from today',
                  has('H45', 'Ei vielä 1 vielä radalla (lähtöajat eivät ole tältä päivältä)'), arows.get('H45', ('',))[0])
            check('browser: awards hidden results: no link, no standings',
                  has('Piilo', 'Tulokset piilotettu') and 'results/classes/Piilo' not in dom
                  and not any('/Piilo/' in r for r in FakeApi.requests))
            awards_requests = list(FakeApi.requests)
            FakeApi.awards = False

            # Penalties (shooting range, role entry): taps and keys through a
            # driver page in the unpacked package.
            FakeApi.requests = []
            check('portal lists penalties with its role', 'Ammunnan sakot' in portal and '/app/penalties/' in portal
                  and 'entry' in portal)
            dom = dump_dom(browser, base + '/app/penalties/', prof)
            form = re.search(r'<form id="keyform"[^>]*>', dom)
            check('browser: penalties asks for an entry key', form is not None and 'hidden' not in form.group(0)
                  and 'rooli entry' in dom)
            with open(os.path.join(pkg, 'app', 'penalties', 'e2e-drive.html'), 'w', encoding='utf-8') as f:
                f.write(PENALTIES_DRIVER.replace('%KEY%', ENTRY_KEY))
            FakeApi.entry = entry_data()
            FakeApi.entry_writes = []
            r = driver_result(dump_dom(browser, base + '/app/penalties/e2e-drive.html?mode=individual', prof))
            check('browser: penalties driver finished (individual)', r.get('done') and 'error' not in r, str(r)[:300])
            check('browser: penalties shows the competitor and a row per shooting',
                  r.get('rows') == 4 and r.get('name') == 'Kivi Kalle', str(r.get('rows')))
            check('browser: penalties buttons 0..max_misses and clear',
                  r.get('buttons') == ['0', '1', '2', '3', '4', '5', '–'], str(r.get('buttons')))
            check('browser: penalties focuses the first empty shooting', r.get('focusStart') == '1', str(r.get('focusStart')))
            check('browser: penalties header: competition read without the entry key, link up',
                  'E2E-kisa' in r.get('title', '') and 'henkilökilpailu' in r.get('details', '')
                  and r.get('link') == 'Yhteys pääkoneeseen kunnossa', '%s | %s' % (r.get('title'), r.get('link')))
            check('browser: penalties tap saves one shooting',
                  r.get('pressed1') == '2' and 'Ammunta 1' in r.get('saved1', '') and 'Yhteensä 2' in r.get('saved1', ''),
                  str(r.get('saved1')))
            check('browser: penalties digit key saves the focused shooting and moves on',
                  r.get('pressed2') == '1' and r.get('focusAfterKey') == '3' and r.get('total') == '3',
                  '%s %s %s' % (r.get('pressed2'), r.get('focusAfterKey'), r.get('total')))
            check('browser: penalties clear button empties a shooting',
                  r.get('cleared1') == '' and r.get('totalAfterClear') == '1')
            check('browser: penalties write refused (stale_replica): value kept, row and link marked',
                  'Kirjausta ei tehty' in r.get('stale', '') and r.get('stalePressed') == '' and 'down' in r.get('staleLink', '')
                  and 'err' in r.get('staleRow', ''), str(r.get('stale')))
            check('browser: penalties class without shootings (422)', 'Sarjassa ei ole ammuntoja' in r.get('noShootings', ''))
            check('browser: penalties unknown bib (404)', 'Kilpailunumeroa 404 ei löydy' in r.get('notFound', ''))
            check('browser: penalties recent list, newest first, refusal shown',
                  len(r.get('recent', [])) == 4 and 'nro 99' in r['recent'][0] and 'Kirjausta ei tehty' in r['recent'][0]
                  and 'nro 12' in r['recent'][3] and '– → 2' in r['recent'][3], str(r.get('recent')))
            writes = list(FakeApi.entry_writes)
            check('penalties writes one shooting per request, without If-Match, with the entry key',
                  [(p, b) for p, b, _, _ in writes] == [('/api/v1/competitors/12/penalties/1', {"misses": 2}),
                                                       ('/api/v1/competitors/12/penalties/2', {"misses": 1}),
                                                       ('/api/v1/competitors/12/penalties/1', {"misses": None}),
                                                       ('/api/v1/competitors/99/penalties/1', {"misses": 1})]
                  and all(im is None and au == 'Bearer ' + ENTRY_KEY for _, _, im, au in writes), str(writes))
            FakeApi.relay = True
            FakeApi.entry_writes = []
            r = driver_result(dump_dom(browser, base + '/app/penalties/e2e-drive.html?mode=relay', prof))
            check('browser: penalties driver finished (relay)', r.get('done') and 'error' not in r, str(r)[:300])
            check('browser: penalties relay lists the legs of the team',
                  len(r.get('legs', [])) == 3 and 'Aalto Anna' in r['legs'][0] and 'ei ammuntoja' in r['legs'][2]
                  and 'viesti' in r.get('details', ''), str(r.get('legs')))
            check('browser: penalties relay opens the leg in progress', r.get('selected') == 2 and r.get('name') == 'Berg Bea',
                  '%s %s' % (r.get('selected'), r.get('name')))
            check('browser: penalties relay tap saves the shooting of the leg',
                  r.get('pressed1') == '0' and r.get('hash') == '#bib=31&leg=2'
                  and [(p, b) for p, b, _, _ in FakeApi.entry_writes] == [('/api/v1/teams/31/legs/2/penalties/1', {"misses": 0})],
                  str(FakeApi.entry_writes))
            check('browser: penalties relay leg with several runners (422)',
                  'useita juoksijoita' in r.get('parallel', '') and r.get('parallelRows') == 0, str(r.get('parallel')))
            FakeApi.relay = False
            penalties_requests = list(FakeApi.requests)

            # penalty-laps (penalty loop, role entry).
            FakeApi.requests = []
            check('portal lists penalty-laps with its role', 'Sakkokierrokset' in portal and '/app/penalty-laps/' in portal)
            dom = dump_dom(browser, base + '/app/penalty-laps/', prof)
            form = re.search(r'<form id="keyform"[^>]*>', dom)
            check('browser: penalty-laps asks for an entry key', form is not None and 'hidden' not in form.group(0)
                  and 'rooli entry' in dom)
            with open(os.path.join(pkg, 'app', 'penalty-laps', 'e2e-drive.html'), 'w', encoding='utf-8') as f:
                f.write(LAPS_DRIVER.replace('%KEY%', ENTRY_KEY).replace('%APP%', 'penalty-laps'))
            FakeApi.laps = laps_data()
            FakeApi.laps_writes = []
            r = driver_result(dump_dom(browser, base + '/app/penalty-laps/e2e-drive.html?mode=individual', prof))
            check('browser: penalty-laps driver finished (individual)', r.get('done') and 'error' not in r, str(r)[:300])
            check('browser: penalty-laps one lap per bib: recorded at once, ready for the next bib',
                  r.get('go') == '+1 kierros' and 'Nro 12 Kivi Kalle: 1 kierros kirjattu. Kierretty 1 / 3, avoinna 2.' in r.get('single', '')
                  and r.get('bibReady') and 'Kierretty 2 / 3, avoinna 1' in r.get('single2', ''), str(r)[:300])
            check('browser: penalty-laps tells that the laps stay on the API computer (individual)',
                  'rajapintakoneen sakkokierroslokiin' in r.get('store', ''), str(r.get('store')))
            check('browser: penalty-laps asks before a lap beyond the misses; refusal records nothing',
                  'ei ole avoimia sakkokierroksia' in r.get('confirm', '') and 'Ei kirjattu' in r.get('notRecorded', ''),
                  str(r.get('confirm')))
            check('browser: penalty-laps refusals: no shootings (422), unknown bib (404), stale replica (503)',
                  'Sarjassa ei ole ammuntoja' in r.get('noShootings', '') and 'Kilpailunumeroa 404 ei löydy' in r.get('notFound', '')
                  and 'pääkoneeseen' in r.get('stale', '') and 'down' in r.get('staleLink', ''), str(r)[:300])
            check('browser: penalty-laps several at once: card, count field with the open laps, confirmation',
                  r.get('goCount') == 'Hae' and r.get('cardOpen') == '1' and r.get('shootings') == '2 1 – –'
                  and r.get('countValue') == '1' and r.get('focusCount') and 'vain 1' in r.get('confirm2', '')
                  and '3 kierrosta kirjattu. Kierretty 5 / 3, avoinna -2.' in r.get('count', '')
                  and 'warn' in r.get('countClass', ''), str(r)[:400])
            check('browser: penalty-laps undo from the recent list, then one lap off',
                  r.get('undoButtons') == 3 and '3 kierrosta peruttu' in r.get('undone', '')
                  and 'Kierretty 1 / 3' in r.get('takeOne', '') and 'nro 12 Kivi Kalle' in (r.get('recent') or [''])[0],
                  str(r.get('recentAfterUndo')))
            lr = r.get('listRows') or []
            check('browser: penalty-laps list by competitor: shootings, misses, laps skied and open',
                  r.get('hashList') == '#list' and len(lr) == 3 and lr[0] == '12||Kivi Kalle|H21|2 1 – –|3|1|2'
                  and lr[1] == '14||Polku Pekka|H21|0 0 – –|0|0|0' and lr[2].startswith('99|')
                  and r.get('legColHidden') and 'Kilpailijoita 3' in r.get('listSummary', '')
                  and 'avoimia kierroksia 3' in r.get('listSummary', ''), str(lr) + ' ' + str(r.get('listSummary')))
            check('browser: penalty-laps list filter open, a row opens the competitor for several laps',
                  r.get('openRows') == ['12', '99'] and r.get('fromList') == '12 Kivi Kalle'
                  and r.get('modeAfterList') == 'true', str(r.get('openRows')) + ' ' + str(r.get('fromList')))
            lw = [(p, b) for p, b, _, _ in FakeApi.laps_writes]
            check('penalty-laps writes: POST .../penalty-laps with laps, no If-Match, entry key, nothing on a refusal',
                  lw == [('/api/v1/competitors/12/penalty-laps', {"laps": 1}),
                         ('/api/v1/competitors/12/penalty-laps', {"laps": 1}),
                         ('/api/v1/competitors/99/penalty-laps', {"laps": 1}),
                         ('/api/v1/competitors/12/penalty-laps', {"laps": 3}),
                         ('/api/v1/competitors/12/penalty-laps', {"laps": -3}),
                         ('/api/v1/competitors/12/penalty-laps', {"laps": -1})]
                  and all(im is None and au == 'Bearer ' + ENTRY_KEY for _, _, im, au in FakeApi.laps_writes), str(lw))
            FakeApi.relay = True
            FakeApi.laps = laps_data()
            FakeApi.laps_writes = []
            r = driver_result(dump_dom(browser, base + '/app/penalty-laps/e2e-drive.html?mode=relay', prof))
            check('browser: penalty-laps driver finished (relay)', r.get('done') and 'error' not in r, str(r)[:300])
            check('browser: penalty-laps relay: the bib alone records on the only leg with open laps',
                  'Nro 31, 2. osuus Berg Bea: 1 kierros kirjattu' in r.get('single', '') and r.get('hash') == '#bib=31&leg=2'
                  and len(r.get('legs') or []) == 3 and '31-2' in r.get('label', ''), str(r)[:300])
            check('browser: penalty-laps relay: bib-leg picks the leg (no open laps asks first)',
                  'ei ole avoimia sakkokierroksia' in r.get('confirm', ''), str(r.get('confirm')))
            lr = r.get('listRows') or []
            check('browser: penalty-laps relay list has the leg; laps are in the team record',
                  lr == ['31|1|Aalto Anna|H21|0 1|1|1|0', '31|2|Berg Bea|H21|2 –|2|1|1'] and r.get('legColShown')
                  and 'joukkueen tietoihin' in r.get('store', ''), str(lr))
            check('penalty-laps relay writes the leg', [(p, b) for p, b, _, _ in FakeApi.laps_writes]
                  == [('/api/v1/teams/31/legs/2/penalty-laps', {"laps": 1})], str(FakeApi.laps_writes))
            FakeApi.relay = False
            laps_requests = list(FakeApi.requests)

            # dns (start, role entry) and badge (card change, role entry).
            FakeApi.requests = []
            for app, title in (('dns', 'Ei lähteneet'), ('badge', 'Kortin vaihto')):
                check('portal lists %s with its role' % app, title in portal and '/app/%s/' % app in portal)
                dom = dump_dom(browser, base + '/app/%s/' % app, prof)
                form = re.search(r'<form id="keyform"[^>]*>', dom)
                check('browser: %s asks for an entry key' % app, form is not None and 'hidden' not in form.group(0)
                      and 'rooli entry' in dom)
                drv = DNS_DRIVER if app == 'dns' else BADGE_DRIVER
                with open(os.path.join(pkg, 'app', app, 'e2e-drive.html'), 'w', encoding='utf-8') as f:
                    f.write(drv.replace('%KEY%', ENTRY_KEY).replace('%APP%', app))
            FakeApi.ops = entry_ops_data()
            FakeApi.ops_writes = []
            r = driver_result(dump_dom(browser, base + '/app/dns/e2e-drive.html?mode=individual', prof))
            check('browser: dns driver finished (individual)', r.get('done') and 'error' not in r, str(r)[:300])
            check('browser: dns shows the competitor read without the entry key',
                  r.get('name') == 'Kivi Kalle' and 'H21' in r.get('facts', '') and 'lähtö 10.12.00' in r.get('facts', '') and not AMPM.search(r.get('facts', ''))
                  and 'avoin' in r.get('status', '') and r.get('markShown') and not r.get('reopenShown')
                  and r.get('focusMark'), str(r)[:300])
            check('browser: dns header: competition and link',
                  'E2E-kisa' in r.get('title', '') and 'kunnossa' in r.get('link', ''), str(r.get('title')))
            check('browser: dns mark saves, shows the answer and is ready for the next bib',
                  'Merkitty ei lähteneeksi' in r.get('marked', '') and 'ei lähtenyt (E)' in r.get('statusAfter', '')
                  and r.get('reopenAfter') and r.get('bibReady'), str(r)[:300])
            check('browser: dns returns to open', 'Palautettu avoimeksi' in r.get('reopened', '')
                  and 'avoin' in r.get('statusReopened', ''))
            check('browser: dns undo from the recent list (one undo button per marked competitor)',
                  r.get('undoButtons') == 1 and 'palautettu avoimeksi' in (r.get('recentAfterUndo') or [''])[0]
                  , str(r.get('recentAfterUndo')))
            check('browser: dns state conflict (409) shows the reason and offers force; force refused (403)',
                  'aika tai luettu kortti' in r.get('conflict', '') and 'ohittaa' in r.get('forceRefused', ''),
                  '%s / %s' % (r.get('conflict'), r.get('forceRefused')))
            check('browser: dns write refused (stale_replica): link marked',
                  'pääkoneeseen' in r.get('stale', '') and 'down' in r.get('staleLink', ''), str(r.get('stale')))
            check('browser: dns unknown bib (404): no mark button',
                  'ei löydy' in r.get('notFound', '') and not r.get('notFoundMark'), str(r.get('notFound')))
            check('browser: dns list is checked before sending',
                  'x7' in r.get('listBad', '') and 'toistoa' in r.get('listBad', '') and not r.get('listBadSend')
                  and r.get('listSendText', '').startswith('Merkitse 3 ei lähteneeksi: 12 13 404'), str(r)[:300])
            lr = r.get('listResults') or []
            check('browser: dns list: one result per entry, errors in Finnish',
                  len(lr) == 3 and lr[0].startswith('ok:') and 'Kivi Kalle' in lr[0] and lr[1].startswith('ok:')
                  and lr[2].startswith('err:') and 'ei löydy' in lr[2] and 'Merkitty 2, virheitä 1' in r.get('listNote', ''),
                  str(lr))
            dw = [(m, pth, b) for m, pth, b, _, _ in FakeApi.ops_writes]
            check('dns writes: POST and DELETE .../dns, force in the body, the list as entries, no If-Match, entry key',
                  dw == [('POST', '/api/v1/competitors/12/dns', None), ('DELETE', '/api/v1/competitors/12/dns', None),
                         ('POST', '/api/v1/competitors/12/dns', None), ('DELETE', '/api/v1/competitors/12/dns', None),
                         ('POST', '/api/v1/competitors/14/dns', None),
                         ('POST', '/api/v1/competitors/14/dns', {"force": True}),
                         ('POST', '/api/v1/competitors/99/dns', None),
                         ('POST', '/api/v1/dns', {"entries": [12, 13, 404]})]
                  and all(im is None and au == 'Bearer ' + ENTRY_KEY for _, _, _, im, au in FakeApi.ops_writes), str(dw))
            FakeApi.relay = True
            FakeApi.ops = entry_ops_data()
            FakeApi.ops_writes = []
            r = driver_result(dump_dom(browser, base + '/app/dns/e2e-drive.html?mode=relay', prof))
            check('browser: dns driver finished (relay)', r.get('done') and 'error' not in r, str(r)[:300])
            check('browser: dns relay lists the legs and selects the first open one',
                  len(r.get('legs', [])) == 2 and 'Aalto Anna' in r['legs'][0] and r.get('selected') == 2
                  and r.get('name') == 'Berg Bea', str(r)[:300])
            check('browser: dns relay marks the leg',
                  'Merkitty' in r.get('marked', '') and r.get('hash') == '#bib=31&leg=2'
                  and 'ei lähtenyt' in (r.get('legsAfter') or ['', ''])[1]
                  and [(m, pth) for m, pth, _, _, _ in FakeApi.ops_writes] == [('POST', '/api/v1/teams/31/legs/2/dns')],
                  str(FakeApi.ops_writes))
            check('browser: dns relay list needs the leg', '31' in r.get('listBad', '') and '31-2' in r.get('listBad', ''),
                  str(r.get('listBad')))
            FakeApi.relay = False

            FakeApi.ops = entry_ops_data()
            FakeApi.ops_writes = []
            r = driver_result(dump_dom(browser, base + '/app/badge/e2e-drive.html?mode=individual', prof))
            check('browser: badge driver finished (individual)', r.get('done') and 'error' not in r, str(r)[:300])
            check('browser: badge shows the competitor and focuses the card field',
                  r.get('name') == 'Kivi Kalle' and r.get('focusCard'), str(r)[:200])
            check('browser: badge saves a card and is ready for the next bib',
                  'Kortti 777 (ei aiempaa korttia) tallennettu' in r.get('saved', '') and r.get('bibReady'), str(r.get('saved')))
            check('browser: badge shows the old card from the answer',
                  'Kortti 4321 → 778 tallennettu' in r.get('replaced', ''), str(r.get('replaced')))
            check('browser: badge card in use names the holder and opens it',
                  'kilpailijalla nro 14' in r.get('inUse', '') and r.get('openedHolder') == '14 Polku Pekka'
                  and r.get('hash') == '#bib=14', '%s / %s' % (r.get('inUse'), r.get('openedHolder')))
            check('browser: badge read card (409 readout_exists) offers force; force refused (403)',
                  'luettu kortti' in r.get('readout', '') and 'ohittaa' in r.get('forceRefused', ''),
                  '%s / %s' % (r.get('readout'), r.get('forceRefused')))
            check('browser: badge second card not used (422), invalid number not sent',
                  'yksi kortti' in r.get('second', '') and 'Anna kortin numero' in r.get('invalid', ''), str(r)[:300])
            check('browser: badge write refused (stale_replica), recent list newest first',
                  'pääkoneeseen' in r.get('stale', '') and len(r.get('recent') or []) == 7
                  and 'nro 99' in r['recent'][0] and 'kortti 777 (ei aiempaa korttia)' in r['recent'][-1], str(r.get('recent')))
            bw = [(m, pth, b) for m, pth, b, _, _ in FakeApi.ops_writes]
            check('badge writes: PUT .../badge with card, rental, slot and force; no If-Match; entry key',
                  bw == [('PUT', '/api/v1/competitors/12/badge', {"card": 777}),
                         ('PUT', '/api/v1/competitors/13/badge', {"card": 778, "rental": True}),
                         ('PUT', '/api/v1/competitors/13/badge', {"card": 555}),
                         ('PUT', '/api/v1/competitors/15/badge', {"card": 888}),
                         ('PUT', '/api/v1/competitors/15/badge', {"card": 888, "force": True}),
                         ('PUT', '/api/v1/competitors/12/badge', {"card": 999, "slot": 1}),
                         ('PUT', '/api/v1/competitors/99/badge', {"card": 1234})]
                  and all(im is None and au == 'Bearer ' + ENTRY_KEY for _, _, _, im, au in FakeApi.ops_writes), str(bw))
            FakeApi.relay = True
            FakeApi.ops = entry_ops_data()
            FakeApi.ops_writes = []
            r = driver_result(dump_dom(browser, base + '/app/badge/e2e-drive.html?mode=relay', prof))
            check('browser: badge driver finished (relay)', r.get('done') and 'error' not in r, str(r)[:300])
            check('browser: badge relay: leg from the address, card on another leg named, saved for the leg',
                  r.get('selected') == 2 and 'nro 31, 1. osuus' in r.get('inUse', '')
                  and 'Kortti 7002 (ei aiempaa korttia) tallennettu' in r.get('saved', '')
                  and [pth for _, pth, _, _, _ in FakeApi.ops_writes] == ['/api/v1/teams/31/legs/2/badge'] * 2,
                  '%s / %s' % (r.get('inUse'), r.get('saved')))
            FakeApi.relay = False
            entry_ops_requests = list(FakeApi.requests)

            # CIS (V-PRX-18). Anonymous users have the commentator role by
            # default, so the views work without a key.
            FakeApi.requests = []
            cis = base + '/app/cis/'
            dom = dump_dom(browser, cis + '#view=standings&class=H21', prof)
            rows = re.findall(r'<tr data-bib="(\d+)"[^>]*><td class="num">(\d+)\.</td>', dom)
            check('browser: cis standings at the finish', rows == [('1', '1'), ('2', '2')], str(rows))
            check('browser: cis shows the competition and the time', 'E2E-kisa Äänekoski' in dom and '40:00' in dom and '+1:40' in dom)
            check('browser: cis highlights a fresh result', re.search(r'<tr data-bib="1" class="lead fresh-row"', dom) is not None)
            dom = dump_dom(browser, cis + '#view=standings&class=H21&point=31', prof)
            check('browser: cis standings at control 31, running competitor',
                  re.search(r'<tr data-bib="3"', dom) is not None and '<option value="31" selected' not in dom.split('<select id="s-point">')[0]
                  and '2.1 km (31)' in dom)
            dom = dump_dom(browser, cis + '#view=passings&control=31', prof)
            names = re.findall(r'<td>(\w+ Anna)</td>', dom)
            # REST list newest first; a live event (Aalto) may come on top of it.
            check('browser: cis passings newest first', names[-2:] == ['Kivi Anna', 'Berg Anna'], str(names))
            dom = dump_dom(browser, cis + '#view=search&q=aal', prof)
            check('browser: cis search hit with ids', 'Aalto Anna' in dom and 'IOF 12345' in dom and 'lisenssi 777' in dom)
            dom = dump_dom(browser, cis + '#view=competitor&bib=1', prof)
            check('browser: cis competitor splits and result',
                  '1 Aalto Anna' in dom and '2.1 km (31)' in dom and '40:00, 1.' in dom and 'IOF 12345' in dom)
            check('browser: cis clock times from the API string (start, split)',
                  'lähtö 10.01.00' in dom and '10.11.00' in dom and not AMPM.search(dom),
                  str(re.findall(r'lähtö [^<]*', dom)[:1]))
            FakeApi.anonymous_commentator = False
            dom = dump_dom(browser, cis + '#view=passings&control=31', prof)
            form = re.search(r'<form id="keyform"[^>]*>', dom)
            check('browser: cis asks for a key when passings need one',
                  form is not None and 'hidden' not in form.group(0) and 'API-avain' in dom)
            FakeApi.anonymous_commentator = True

            # CIS over WebSocket: the passings view subscribes and shows the
            # passing that arrives as an event (Aalto at control 31).
            # --virtual-time-budget does not wait for WebSocket traffic, so the
            # DOM can be dumped before the event arrives (seen on a slow CI
            # runner): load the view again, at most three times.
            for _ in range(3):
                FakeApi.ws_messages = []
                dom = dump_dom(browser, cis + '#view=passings&control=31', prof)
                names = re.findall(r'<td>(\w+ Anna)</td>', dom)
                if names[:1] == ['Aalto Anna']:
                    break
            check('browser: cis passings get a live event over WebSocket through Caddy',
                  names[:1] == ['Aalto Anna'] and 'Kivi Anna' in names and FakeApi.ws_upgrades > 0, str(names))
            check('browser: cis shows the live indicator', 'reaaliaikainen' in dom)
            subs = [m for m in FakeApi.ws_messages if m.get('op') == 'subscribe']
            check('browser: cis subscribes with since and the passing types',
                  subs and subs[0].get('since') == 2 and subs[0].get('types') == ['passing', 'correction'], str(subs))

            # stream-overlay (1920x1080 graphics of an online control).
            ov = base + '/app/stream-overlay/'
            check('portal lists stream-overlay with its role', 'Stream-grafiikka' in portal and '/app/stream-overlay/' in portal)
            dom = dump_dom(browser, ov, prof)
            url = re.search(r'<textarea id="url"[^>]*>([^<]*)</textarea>', dom)
            check('browser: stream-overlay setup lists the control and builds the address',
                  '<option value="31">Rasti 31 (H21)</option>' in dom and '<option value="finish">Maali</option>' in dom
                  and url is not None and html.unescape(url.group(1)).endswith('/app/stream-overlay/?control=31'),
                  url.group(1) if url else dom[:300])

            def overlay(q):
                d = dump_dom(browser, ov + q, prof)
                rows = re.findall(r'<li data-bib="(\d+)"( class="[^"]*")?><span class="pos">(\d+)\.</span>'
                                  r'<span class="who"><span class="name">([^<]*)</span>(?:<span class="club">[^<]*</span>)?</span>'
                                  r'<span class="gap">([^<]*)</span></li>', d)
                clock = re.search(r'<span id="o-label" class="label">([^<]*)</span>\s*<span id="o-clock" class="time">([^<]*)</span>', d)
                return d, [(r[3], r[2], r[4], 'first' in r[1]) for r in rows], clock.groups() if clock else None

            d, rows, clock = overlay('?control=31&errors=0')
            names = [r[0] for r in rows]
            kivi = [r for r in rows if r[0] == 'Kivi Anna']
            check('browser: stream-overlay title and distance of the control',
                  'id="o-title" class="title">Rasti 31<' in d and 'id="o-sub" class="sub">2,1 km<' in d)
            check('browser: stream-overlay newest first, arrival numbers, gap to the first passing',
                  names[-2:] == ['Kivi Anna', 'Berg Anna'] and kivi == [('Kivi Anna', '2', '+1:00', False)]
                  and rows[-1] == ('Berg Anna', '1', '9:50', True), str(rows))
            check('browser: stream-overlay running time from the first passing',
                  clock is not None and clock[0] == 'Ensimmäisestä' and re.fullmatch(r'1:(48:5\d|49:\d\d)', clock[1]) is not None,
                  str(clock))
            check('browser: stream-overlay is a 1920x1080 stage, transparent, bottom left',
                  'class="overlay-page"' in d and 'class="card pos-bl has-rows"' in d)
            d, rows, clock = overlay('?control=31&errors=0&delay=7200')
            check('browser: stream-overlay before the first passing: competition clock, no rows (delay 2 h)',
                  rows == [] and clock is not None and clock[0] == 'Kilpailuaika' and clock[1].startswith('10.00.0')
                  and 'class="card pos-bl"' in d, str((rows, clock)))
            d, rows, clock = overlay('?control=31&errors=0&delay=7200&clock=race&zero=09:30')
            check('browser: stream-overlay race clock from zero=', clock is not None and clock[1].startswith('30:0'), str(clock))
            d, rows, clock = overlay('?control=31&errors=0&gap=time&count=2')
            check('browser: stream-overlay gap=time uses running times, count=2',
                  len(rows) == 2 and ('Kivi Anna', '2', '+0:20', False) in rows, str(rows))
            d, rows, clock = overlay('?control=31&errors=0&after=10:12')
            check('browser: stream-overlay after= drops earlier passings (Kivi first)',
                  ('Kivi Anna', '1', '10:10', True) in rows and 'Berg Anna' not in [r[0] for r in rows], str(rows))
            d, rows, clock = overlay('?control=31&errors=0&pos=tr&bg=green&scale=0.8')
            check('browser: stream-overlay position, scale and background from the query',
                  'class="overlay-page bg-green"' in d and 'pos-tr' in d and '--scale: 0.8' in d)
            FakeApi.anonymous_commentator = False
            d, rows, clock = overlay('?control=31')
            check('browser: stream-overlay tells on the stage that a key is needed',
                  re.search(r'<div id="o-notice" class="notice">API-avain puuttuu', d) is not None and rows == [])
            FakeApi.seen_keys = []
            d, rows, clock = overlay('?control=31&errors=0#key=' + KEY)
            check('browser: stream-overlay takes the key from the fragment',
                  'Berg Anna' in [r[0] for r in rows] and 'Bearer ' + KEY in FakeApi.seen_keys and ('#key=' not in d), str(rows))
            FakeApi.anonymous_commentator = True
            with open(os.path.join(pkg, 'app', 'stream-overlay', 'e2e-drive.html'), 'w', encoding='utf-8') as f:
                f.write(OVERLAY_DRIVER)
            r = driver_result(dump_dom(browser, ov + 'e2e-drive.html', prof))
            check('browser: stream-overlay driver finished', r.get('done') and 'error' not in r, str(r)[:300])
            check('browser: stream-overlay delay keys move the shown moment and the address keeps the delay',
                  r.get('rowsBefore') == 1 and r.get('rowsAfter') == 2 and r.get('search') == '?control=31&errors=0&delay=6435'
                  and r.get('hudShown') and r.get('hud', '').startswith('Viive 6435,0 s')
                  and r.get('search2') == '?control=31&errors=0&delay=6435.6' and 'PgUp/PgDn' in r.get('help', '')
                  and r.get('search3') == '?control=31&errors=0', str(r)[:400])

            # Competition Status Dashboard (V-PRX-16..18).
            dash = base + '/app/dashboard/'
            st, hd, page = get(dash)
            check('dashboard 200, HTML no-cache', st == 200 and hd.get('Cache-Control') == 'no-cache' and 'app.js' in page, str(st))
            check('portal lists the dashboard', 'Competition Status Dashboard' in portal and '/app/dashboard/' in portal)
            dom = dump_dom(browser, dash, prof)
            form = re.search(r'<form id="keyform"[^>]*>', dom)
            check('browser: dashboard asks for a safety key', form is not None and 'hidden' not in form.group(0)
                  and 'safety' in dom)
            FakeApi.anonymous_safety = True
            # The DOM is dumped when the page is idle, which can be before the
            # WebSocket has opened on a slow CI runner: load the view again, at
            # most three times, until the live indicator shows.
            for _ in range(3):
                FakeApi.ws_messages = []
                dom = dump_dom(browser, dash + '#view=summary', prof)
                if 'päivittyy heti' in dom:
                    break
            cards = re.findall(r'<div class="card[^"]*"><div class="n">(\d+)</div><div class="t">([^<]+)</div>', dom)
            check('browser: dashboard clock times from the API string', '12.00' in dom and not AMPM.search(dom),
                  str(re.findall(r'Päivitetty [^<]*', dom)[:1]))
            check('browser: dashboard summary cards',
                  ('3', 'maastossa') in cards and ('1', 'myöhässä') in cards and ('21', 'maalissa') in cards, str(cards))
            check('browser: dashboard class table marks the overdue class',
                  re.search(r'<tr class="overdue"><td>H21</td>', dom) is not None)
            check('browser: dashboard live indicator after the WebSocket subscription', 'päivittyy heti' in dom)
            dsubs = [m for m in FakeApi.ws_messages if m.get('op') == 'subscribe']
            check('browser: dashboard subscribes to passing and status', dsubs and dsubs[0].get('types') == ['passing', 'status'],
                  str(dsubs))
            dom = dump_dom(browser, dash + '#view=forest', prof)
            bibs = re.findall(r'<tr data-bib="(\d+)"', dom)
            check('browser: dashboard in-forest list, overdue first', bibs == ['11', '21', '12'], str(bibs))
            check('browser: dashboard shows overdue and uncertain', 'MYÖHÄSSÄ' in dom and 'ei havaintoa lähdön jälkeen' in dom
                  and 'rasti 31' in dom and '(2.1 km)' in dom)
            dom = dump_dom(browser, dash + '#view=forest&overdue=1', prof)
            check('browser: dashboard overdue filter', re.findall(r'<tr data-bib="(\d+)"', dom) == ['11'])
            dom = dump_dom(browser, dash + '#view=lastseen', prof)
            check('browser: dashboard last seen', re.search(r'<td>31</td><td class="num">2</td>', dom) is not None
                  and re.search(r'<td>lähtö</td><td class="num">1</td>', dom) is not None)
            check('browser: dashboard hides the changeover tab in an individual competition',
                  re.search(r'<a [^>]*id="tab-changeover"[^>]*hidden', dom) is not None)
            FakeApi.relay = True
            dom = dump_dom(browser, dash + '#view=changeover', prof)
            cards = re.findall(r'<div class="card[^"]*"><div class="n">(\d+)</div><div class="t">([^<]+)</div>', dom)
            check('browser: dashboard relay changeover', ('9', 'vaihtoalueella (arvio)') in cards and
                  re.search(r'<td>H21</td><td class="num">2</td><td class="num">0</td><td class="num">4</td>', dom) is not None,
                  str(cards))
            FakeApi.relay = False
            FakeApi.anonymous_safety = False
            wbad = ws_violations(FakeApi.ws_messages + subs)
            check('applications send only WebSocket messages of asyncapi.json (V-PRX-18)',
                  (FakeApi.ws_messages or subs) and not wbad, '; '.join(wbad) or 'no messages')
            probe = ws_violations([{"op": "listen"}, {"op": "subscribe", "colour": 1}, {"op": "subscribe", "types": ["x"]}])
            check('asyncapi check rejects an unknown op, field and type', len(probe) == 3, str(probe))
            probe = spec_violations(['/api/v1/nothing', '/api/v1/classes/H21/standings?colour=red',
                                     '/api/v1/classes/H21/standings?point=31'])
            check('spec check rejects an unknown path and an undocumented parameter', len(probe) == 2, str(probe))
            bad = spec_violations(FakeApi.requests + awards_requests + penalties_requests + laps_requests
                                  + entry_ops_requests)
            check('cis, dashboard, stream-overlay, awards, penalties, penalty-laps, dns and badge use only paths and parameters of openapi.json (V-PRX-18)',
                  FakeApi.requests and not bad, '; '.join(bad) or 'no requests')
            if a.screenshots:
                os.makedirs(a.screenshots, exist_ok=True)
                for name, url, size in (('mobile-status.png', '/app/mobile-status/', '504,900'),
                                        ('cis-standings.png', '/app/cis/#view=standings&class=H21', '1100,700'),
                                        ('cis-passings.png', '/app/cis/#view=passings&control=31', '1100,700'),
                                        ('stream-overlay.png', '/app/stream-overlay/?control=31&bg=black', '1920,1080'),
                                        ('stream-overlay-setup.png', '/app/stream-overlay/', '1100,1100'),
                                        ('dashboard.png', '/app/dashboard/#view=summary', '1100,900'),
                                        ('penalties.png', '/app/penalties/e2e-drive.html?mode=show', '504,1000'),
                                        ('penalty-laps.png', '/app/penalty-laps/e2e-drive.html?mode=show', '504,1000'),
                                        ('dns.png', '/app/dns/e2e-drive.html?mode=show', '504,1000'),
                                        ('badge.png', '/app/badge/e2e-drive.html?mode=show', '504,1000'),
                                        ('portal.png', '/portal/', '504,900'),
                                        ('developer.png', '/developer/', '1100,1600')):
                    screenshot(browser, base + url, prof, os.path.abspath(os.path.join(a.screenshots, name)), size)
                print('screenshots in %s' % os.path.abspath(a.screenshots))

        caddy.terminate()
        caddy.wait(10)
        log = ''
        if os.path.exists(os.path.join(pkg, 'caddy-access.log')):
            with open(os.path.join(pkg, 'caddy-access.log'), encoding='utf-8') as f:
                log = f.read()
        check('access log written, key not in it', bool(log) and KEY not in log)
    finally:
        if caddy and caddy.poll() is None:
            caddy.kill()
        shutil.rmtree(work, ignore_errors=True)

    print('%d/%d checks passed' % (sum(results), len(results)))
    return 0 if results and all(results) else 1


if __name__ == '__main__':
    sys.exit(main())
