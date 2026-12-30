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
    needs one, and shows the class table when anonymous users may read it.

Usage: python -I proxy/tools/e2e.py [--caddy <caddy.exe>] [--browser <exe>]
                                    [--screenshots <dir>]   (phone-sized PNGs)
"""

import argparse
import http.server
import json
import os
import re
import shutil
import socket
import subprocess
import sys
import tempfile
import threading
import time
import urllib.error
import urllib.request
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(HERE))
GEN = os.path.join(ROOT, 'doc', 'api', 'gen')
KEY = 'test-commentator-key'

COMPETITION = {"name": "E2E-kisa Äänekoski", "date": "2026-11-29", "sport": "orienteering",
               "sub_sport": None, "kind": "individual", "stages": 1, "active_stage": 1,
               "server_time": "2026-11-29T12:00:00+02:00", "active_heat": None}


def counts(registered, results, dnf, dsq, dns):
    return {"registered": registered, "results": results, "dnf": dnf, "dsq": dsq, "dns": dns,
            "open": registered - results - dnf - dsq - dns, "cards_presented": None, "cards_read": None}


STATUS = {"card_system": "emit", "totals": counts(30, 12, 2, 1, 3),
          "by_class": [dict(counts(20, 10, 1, 1, 2), **{"class": "H21"}),
                       dict(counts(10, 2, 1, 0, 1), **{"class": "D21"})]}


class FakeApi(http.server.BaseHTTPRequestHandler):
    anonymous_status = False
    competition_forbidden = False  # an operations-only key (403)
    version_requires_key = False   # docs.public = "no"
    seen_keys = []
    forwarded = None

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

    def do_GET(self):
        path = self.path.split('?')[0]
        auth = self.headers.get('Authorization', '')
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
                                        "domain": "individual", "app_version": "5.21", "api_version": "1.0.0",
                                        "features": {"websocket": False}})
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
        return self.send_json(404, {"error": "not_found", "message": "Unknown path."})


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
        env = dict(os.environ, TULOSPALVELU_PROXY_ROOT=pkg)
        caddy = subprocess.Popen([a.caddy, 'run', '--config', 'Caddyfile.e2e', '--adapter', 'caddyfile'],
                                 cwd=pkg, env=env, stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
        base = 'http://127.0.0.1:%d' % web_port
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
            if a.screenshots:
                os.makedirs(a.screenshots, exist_ok=True)
                for name, url, size in (('mobile-status.png', '/app/mobile-status/', '504,900'),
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
