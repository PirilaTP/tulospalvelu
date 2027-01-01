#!/usr/bin/env python3
# Two programs on one computer: data entry on the API computer (replica)
# and the main computer (primary), linked by the program's own UDP data
# transfer (requirements V-VKA-1..5, V-SYO-23; doc/rest-api-toteutus.md 13.11).
# Run by run-replica.ps1, one phase at a time:
#
#   replica.py --phase sync    both running: link state, entries both ways
#   replica.py --phase down    primary closed: queued entry, stale_replica
#   replica.py --phase up      primary started again: the queue arrives
#   replica.py --phase undo    both running: the changes back
#
# State between the phases: --state (JSON). Exit status 1 on a failure.
# Standard library only.

import argparse
import json
import sys
import time
import urllib.error
import urllib.request

FAILS = []
NOTES = []


def fail(text):
    FAILS.append(text)
    print('FAIL ' + text)


def note(text):
    NOTES.append(text)
    print(text)


def request(base, path, key=None, method='GET', body=None, timeout=30):
    h = {'Accept': 'application/json'}
    if key:
        h['Authorization'] = 'Bearer ' + key
    data = None
    if body is not None:
        data = json.dumps(body).encode('utf-8')
        h['Content-Type'] = 'application/json'
    req = urllib.request.Request(base + path, data=data, headers=h, method=method)
    try:
        with urllib.request.urlopen(req, timeout=timeout) as r:
            status, raw = r.status, r.read()
    except urllib.error.HTTPError as e:
        status, raw = e.code, e.read()
    try:
        return status, json.loads(raw.decode('utf-8')) if raw else {}
    except ValueError:
        return status, {}


def expect(what, got, want):
    status, body = got
    if status != want:
        fail('%s: status %d, expected %d: %s' % (what, status, want, json.dumps(body)[:300]))
    return body


def wait_for(what, fn, seconds):
    """Polls fn() every 100 ms until it is true; the delay in ms or None."""
    t0 = time.time()
    while time.time() - t0 < seconds:
        if fn():
            return int((time.time() - t0) * 1000)
        time.sleep(0.1)
    fail('%s: not seen in %d s' % (what, seconds))
    return None


class Run:
    def __init__(self, a):
        self.a = a
        self.hk = a.domain == 'hk'
        self.rep = a.replica
        self.pri = a.primary
        self.key = a.entry_key

    def target(self, bib):
        return '/api/v1/competitors/%d' % bib if self.hk else '/api/v1/teams/%d/legs/1' % bib

    def penalties(self, base, bib):
        return request(base, self.target(bib) + '/penalties', self.key)

    def shooting(self, base, bib, n):
        s, b = self.penalties(base, bib)
        sh = b.get('shootings') or []
        return sh[n - 1] if s == 200 and len(sh) >= n else 'n/a'

    def status(self, base, bib):
        s, b = self.penalties(base, bib)
        return b.get('status') if s == 200 else None

    def find_open(self):
        """Open competitors (relay: leg 1) with shootings, from the start
        point of the classes on the replica."""
        s, classes = request(self.rep, '/api/v1/classes')
        found = []
        for c in (classes.get('classes') or [])[:40]:
            path = ('/api/v1/classes/%s/standings?point=start' % c['name'] if self.hk else
                    '/api/v1/classes/%s/legs/1/standings?point=start' % c['name'])
            s, st = request(self.rep, path)
            for r in st.get('rows') or []:
                if r.get('status_code') == '-' and r.get('last_passed') is None:
                    ps, pb = self.penalties(self.rep, r['bib'])
                    if ps == 200 and len(pb.get('shootings') or []) >= 3:
                        found.append(r['bib'])
                        break
            if len(found) >= 3:
                return found
        fail('fewer than three open competitors with shootings')
        return found

    def link(self, want_connected, seconds=30):
        def ok():
            s, b = request(self.rep, '/api/v1/ping', self.key)
            return s == 200 and b.get('connected') is want_connected
        ms = wait_for('ping connected %s' % want_connected, ok, seconds)
        s, b = request(self.rep, '/api/v1/status/connections', self.a.ops_key)
        note('status/connections: %s' % json.dumps(b.get('upstream')))
        return ms

    # ------------------------------------------------------------------ phases

    def sync(self, st):
        ms = self.link(True)
        if ms is not None:
            note('replica connected after %d ms' % ms)
        bibs = self.find_open()
        if len(bibs) < 3:
            return
        st['bibs'] = bibs
        a, b, c = bibs
        st['old'] = {str(x): self.penalties(self.rep, x)[1].get('shootings') for x in bibs}
        # The other computer must hold the same record before the entry.
        for x in bibs:
            if self.penalties(self.pri, x)[1].get('shootings') != st['old'][str(x)]:
                fail('bib %d: the computers differ before the test' % x)

        # 1. Replica -> primary: a penalty and DNS.
        expect('replica penalty', request(self.rep, self.target(a) + '/penalties/1', self.key, 'PUT',
                                          {'misses': 3, 'reason': 'replica test'}), 200)
        ms = wait_for('replica penalty on the primary', lambda: self.shooting(self.pri, a, 1) == 3, 20)
        note('replica -> primary, penalty: %s ms' % ms)
        expect('replica DNS', request(self.rep, self.target(b) + '/dns', self.key, 'POST', {}), 200)
        ms = wait_for('replica DNS on the primary', lambda: self.status(self.pri, b) == 'E', 20)
        note('replica -> primary, DNS: %s ms' % ms)
        if not self.hk:
            s, t = request(self.rep, self.target(a))
            st['runner'] = t.get('name')
            body = expect('replica runner', request(self.rep, self.target(a) + '/runner', self.key, 'PUT',
                                                    {'first_name': 'Replika', 'reason': 'replica test'}), 200)
            st['runner_before'] = body.get('previous')
            ms = wait_for('replica runner on the primary',
                          lambda: 'Replika' in (request(self.pri, self.target(a))[1].get('name') or ''), 20)
            note('replica -> primary, runner: %s ms' % ms)

        # 2. Primary -> replica: the API computer follows the main computer.
        expect('primary penalty', request(self.pri, self.target(c) + '/penalties/2', self.key, 'PUT',
                                          {'misses': 2, 'reason': 'replica test'}), 200)
        ms = wait_for('primary penalty on the replica', lambda: self.shooting(self.rep, c, 2) == 2, 20)
        note('primary -> replica, penalty: %s ms' % ms)

        # 3. The audit log of the replica has the entries; the primary's
        #    has only its own.
        s, log = request(self.rep, '/api/v1/audit?limit=50', self.a.ops_key)
        ops = [e.get('operation') for e in log.get('entries') or [] if e.get('changed')]
        if 'penalties' not in ops or 'dns' not in ops:
            fail('replica audit log: %r' % ops)

    def down(self, st):
        a = st['bibs'][0]
        # The link is still open and nothing waits: entries are taken (151).
        s, b = request(self.rep, '/api/v1/ping', self.key)
        note('primary closed, ping: %s %s' % (s, json.dumps(b)))
        expect('entry while the primary is closed', request(self.rep, self.target(a) + '/penalties/3', self.key,
                                                             'PUT', {'misses': 1, 'reason': 'queued'}), 200)
        wait = self.a.max_stale + 2
        time.sleep(wait)
        s, b = request(self.rep, self.target(a) + '/penalties/3', self.key, 'PUT', {'misses': 2})
        if s != 503 or b.get('error') != 'stale_replica':
            fail('second entry %d s later: %d %s, expected 503 stale_replica' % (wait, s, json.dumps(b)))
        else:
            note('second entry %d s later: 503 stale_replica (%s)' % (wait, b.get('message')))
        s, b = request(self.rep, '/api/v1/ping', self.key)
        if s != 200 or b.get('connected') is not False:
            fail('ping while stale: %d %s' % (s, json.dumps(b)))
        if self.shooting(self.rep, a, 3) != 1:
            fail('the refused entry changed the replica')

    def up(self, st):
        a = st['bibs'][0]
        ms = wait_for('queued entry on the restarted primary', lambda: self.shooting(self.pri, a, 3) == 1, 60)
        note('primary restarted, queued entry arrived: %s ms after its API answered' % ms)
        ms = self.link(True, 60)
        note('replica connected again: %s ms' % ms)
        expect('entry after the restart', request(self.rep, self.target(a) + '/penalties/3', self.key, 'PUT',
                                                  {'misses': 2, 'reason': 'after restart'}), 200)
        wait_for('entry after the restart on the primary', lambda: self.shooting(self.pri, a, 3) == 2, 20)

    def undo(self, st):
        bibs = st.get('bibs') or []
        if len(bibs) < 3:
            return
        a, b, c = bibs
        for x in (a, c):
            old = st['old'][str(x)]
            # Whole-table writes need If-Match (decision 173).
            s, cur = self.penalties(self.rep, x)
            etag = None
            req = urllib.request.Request(self.rep + self.target(x) + '/penalties',
                                         headers={'Authorization': 'Bearer ' + self.key})
            with urllib.request.urlopen(req, timeout=30) as r:
                etag = r.headers.get('ETag')
            h = {'Authorization': 'Bearer ' + self.key, 'Content-Type': 'application/json', 'If-Match': etag}
            data = json.dumps({'shootings': old, 'reason': 'replica test undo'}).encode('utf-8')
            try:
                with urllib.request.urlopen(urllib.request.Request(self.rep + self.target(x) + '/penalties',
                                                                   data=data, headers=h, method='PUT'),
                                            timeout=30) as r:
                    pass
            except urllib.error.HTTPError as e:
                fail('undo penalties %d: %d %s' % (x, e.code, e.read()[:200]))
        expect('undo DNS', request(self.rep, self.target(b) + '/dns', self.key, 'DELETE'), 200)
        if not self.hk and st.get('runner_before'):
            p = st['runner_before']
            expect('undo runner', request(self.rep, self.target(a) + '/runner', self.key, 'PUT',
                                          {'first_name': p.get('first_name') or ''}), 200)
        for x in bibs:
            want = st['old'][str(x)]
            wait_for('undo of %d on the primary' % x,
                     lambda: self.penalties(self.pri, x)[1].get('shootings') == want, 20)
        wait_for('undo of DNS on the primary', lambda: self.status(self.pri, b) == '-', 20)


def main(argv):
    p = argparse.ArgumentParser()
    p.add_argument('--phase', required=True, choices=['sync', 'down', 'up', 'undo'])
    p.add_argument('--domain', required=True, choices=['hk', 'relay'])
    p.add_argument('--replica', default='http://127.0.0.1:8080')
    p.add_argument('--primary', default='http://127.0.0.1:8081')
    p.add_argument('--entry-key', required=True)
    p.add_argument('--ops-key', required=True)
    p.add_argument('--max-stale', type=int, default=5)
    p.add_argument('--state', required=True)
    a = p.parse_args(argv)
    try:
        with open(a.state, encoding='utf-8') as f:
            st = json.load(f)
    except (OSError, ValueError):
        st = {}
    r = Run(a)
    getattr(r, a.phase)(st)
    with open(a.state, 'w', encoding='utf-8') as f:
        json.dump(st, f)
    print('replica %s %s: %d failures' % (a.domain, a.phase, len(FAILS)))
    return 1 if FAILS else 0


if __name__ == '__main__':
    sys.exit(main(sys.argv[1:]))
