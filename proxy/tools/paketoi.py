#!/usr/bin/env python3
# Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
# Copyright (C) 2015 Pekka Pirila
# Licensed under the GNU General Public License v3 or later.
"""Checks and builds the proxy package tulospalvelu-proxy-<version>.zip
(requirements V-PRX-21, V-PRX-26). Standard library only.

Checks:
  - every app/<name>/ has index.html and a valid app.json: name equals the
    directory, [a-z0-9-], title, description, version, roles (known roles),
    api ("v<major>");
  - no file of portal/, developer/ or app/ loads anything from an external
    address (src/href/url()/import with http:// or https://, V-PRX-14);
  - Caddyfile and README.md exist.

Usage, from the repository root:
  python -I proxy/tools/paketoi.py tarkista
  python -I proxy/tools/paketoi.py paketoi --version 5.21.1 [--out dist]
"""

import argparse
import json
import os
import re
import sys
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
PROXY = os.path.dirname(HERE)
ROLES = {'public', 'commentator', 'safety', 'operations', 'entry'}
TOP_FILES = ('Caddyfile', 'README.md')
TOP_DIRS = ('portal', 'developer', 'app')
EXTERNAL = re.compile(r'''(?:\b(?:src|href)\s*=\s*["']?|url\(\s*["']?|\bimport\s[^;]*?["']|@import\s+["'])https?://''', re.I)
TEXT_EXT = ('.html', '.htm', '.js', '.mjs', '.css', '.json', '.svg')
# Zip entries get a fixed time so the same sources give the same package.
FIXED_TIME = (2020, 1, 1, 0, 0, 0)


def check_app(name, errors):
    d = os.path.join(PROXY, 'app', name)
    where = 'app/%s' % name
    if not re.fullmatch(r'[a-z0-9]+(?:-[a-z0-9]+)*', name):
        errors.append('%s: directory name must be [a-z0-9-] (V-PRX-21)' % where)
    if not os.path.isfile(os.path.join(d, 'index.html')):
        errors.append('%s: index.html missing' % where)
    try:
        with open(os.path.join(d, 'app.json'), encoding='utf-8') as f:
            m = json.load(f)
    except (OSError, ValueError) as e:
        errors.append('%s/app.json: %s' % (where, e))
        return
    if not isinstance(m, dict):
        errors.append('%s/app.json: must be an object' % where)
        return
    if m.get('name') != name:
        errors.append('%s/app.json: name %r must equal the directory name' % (where, m.get('name')))
    for k in ('title', 'description', 'version'):
        if not isinstance(m.get(k), str) or not m[k].strip():
            errors.append('%s/app.json: %s must be a non-empty string' % (where, k))
    roles = m.get('roles')
    if not isinstance(roles, list) or not all(isinstance(r, str) for r in roles):
        errors.append('%s/app.json: roles must be a list of role names ([] = no key)' % where)
    else:
        for r in roles:
            if r not in ROLES:
                errors.append('%s/app.json: unknown role %r' % (where, r))
    if not isinstance(m.get('api'), str) or not re.fullmatch(r'v\d+', m['api']):
        errors.append('%s/app.json: api must be like "v1"' % where)


def files_of(top):
    for root, dirs, files in os.walk(os.path.join(PROXY, top)):
        dirs.sort()
        for f in sorted(files):
            yield os.path.join(root, f)


def check(errors):
    for f in TOP_FILES:
        if not os.path.isfile(os.path.join(PROXY, f)):
            errors.append('%s missing' % f)
    for t in TOP_DIRS:
        if not os.path.isdir(os.path.join(PROXY, t)):
            errors.append('%s/ missing' % t)
    apps = sorted(n for n in os.listdir(os.path.join(PROXY, 'app'))
                  if os.path.isdir(os.path.join(PROXY, 'app', n)))
    if not apps:
        errors.append('app/ has no applications')
    for name in apps:
        check_app(name, errors)
    for t in TOP_DIRS:
        for p in files_of(t):
            if p.lower().endswith(TEXT_EXT):
                with open(p, encoding='utf-8') as f:
                    for i, line in enumerate(f, 1):
                        if EXTERNAL.search(line):
                            errors.append('%s:%d: loads from an external address (V-PRX-14)'
                                          % (os.path.relpath(p, PROXY).replace(os.sep, '/'), i))
    return apps


def build(version, out):
    os.makedirs(out, exist_ok=True)
    name = 'tulospalvelu-proxy-%s.zip' % version
    path = os.path.join(out, name)
    entries = [os.path.join(PROXY, f) for f in TOP_FILES]
    for t in TOP_DIRS:
        entries.extend(files_of(t))
    with zipfile.ZipFile(path, 'w', zipfile.ZIP_DEFLATED) as z:
        for p in entries:
            arc = 'tulospalvelu-proxy/' + os.path.relpath(p, PROXY).replace(os.sep, '/')
            info = zipfile.ZipInfo(arc, FIXED_TIME)
            info.compress_type = zipfile.ZIP_DEFLATED
            info.external_attr = 0o644 << 16
            with open(p, 'rb') as f:
                z.writestr(info, f.read())
    return path, len(entries)


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument('mode', choices=('tarkista', 'paketoi'))
    ap.add_argument('--version', help='package version, e.g. the release tag')
    ap.add_argument('--out', default='dist', help='output directory (default: dist)')
    a = ap.parse_args()
    errors = []
    apps = check(errors)
    for e in errors:
        sys.stderr.write('ERROR %s\n' % e)
    if errors:
        sys.stderr.write('paketoi.py: %d error(s)\n' % len(errors))
        return 1
    if a.mode == 'tarkista':
        print('paketoi.py tarkista: proxy package ok, applications: %s' % ', '.join(apps))
        return 0
    if not a.version or not re.fullmatch(r'[0-9A-Za-z._-]+', a.version):
        sys.stderr.write('paketoi.py: --version is required ([0-9A-Za-z._-])\n')
        return 1
    path, n = build(a.version.lstrip('v'), a.out)
    print('paketoi.py: wrote %s (%d files, applications: %s)' % (path, n, ', '.join(apps)))
    return 0


if __name__ == '__main__':
    sys.exit(main())
