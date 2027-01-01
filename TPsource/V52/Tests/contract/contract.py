#!/usr/bin/env python3
# Pekka Pirila's sports timekeeping program (Finnish: tulospalveluohjelma)
# Copyright (C) 2015 Pekka Pirila
# Licensed under the GNU General Public License v3 or later.
"""Contract test of the REST API of a running HkKisaWin or ViestiWin
(requirements V-TST-2 and V-PRX-9).

Calls every operation of doc/api/gen/openapi.json on a running program,
directly or through the Caddy proxy, and checks each response against the
description:
  - the description the program serves equals doc/api/gen/openapi.json,
    i.e. the one kuvaukset.py validated (V-TST-7);
  - the status code is documented for the operation, and so is the media
    type of the body;
  - a JSON body validates against the schema of that status and media
    type; fields the schema does not list are reported as warnings;
  - PDF, XML, HTML, CSV and YAML bodies have the expected form;
  - error cases: no key (401), a key with the wrong role (403), an unknown
    class (404), an invalid parameter (400), an operation of the other
    competition type (400) and If-None-Match with the ETag (304);
  - the WebSocket: upgrade (101), hello, subscribe and its reply against
    doc/api/gen/asyncapi.json;
  - data entry (phase 5) with --entry-key: DNS marked and reopened through
    the program's own save path, the state conflicts, If-Match and the
    rights; the run returns every competitor to its first state.
Every operation must answer at least once with 2xx (101 for the
WebSocket); a document the program could not make (503 pdf_unavailable) is
reported and fails the run.

Needs the locked description tools (doc/api/tools/requirements.lock:
jsonschema, referencing). Usage:
  python -I Tests/contract/contract.py --base http://127.0.0.1:8080 \\
      --domain hk --safety-key K --ops-key K [--entry-key K] [--profile direct]
      [--report f.md]
Exit status 0 = every check passed, 1 = a check failed, 2 = usage or setup.
"""

import argparse
import base64
import copy
import json
import os
import socket
import struct
import sys
import time
import urllib.error
import urllib.parse
import urllib.request
import xml.dom.minidom

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.normpath(os.path.join(HERE, '..', '..', '..', '..'))
GEN = os.path.join(ROOT, 'doc', 'api', 'gen')
METHODS = ('get', 'put', 'post', 'delete', 'patch', 'head', 'options')
DOC_RETRY_S = 120   # documents may answer 503 busy/timeout while they are made
# Operations documented but not implemented yet (doc/rest-api-toteutus.md):
# they may answer 503 not_available, which is reported as a warning.
KNOWN_GAPS = {}


class Response:
    def __init__(self, status, headers, body, seconds):
        self.status = status
        self.headers = headers
        self.body = body
        self.seconds = seconds

    def header(self, name):
        for k, v in self.headers:
            if k.lower() == name.lower():
                return v
        return None

    def media(self):
        t = self.header('Content-Type') or ''
        return t.split(';')[0].strip().lower()


def request(base, path, key=None, headers=None, timeout=60, method='GET', body=None):
    h = {'Accept': '*/*'}
    if key:
        h['Authorization'] = 'Bearer ' + key
    data = None
    if body is not None:
        data = body if isinstance(body, bytes) else json.dumps(body).encode('utf-8')
        h['Content-Type'] = 'application/json'
    h.update(headers or {})
    req = urllib.request.Request(base + path, data=data, headers=h, method=method)
    t = time.time()
    try:
        with urllib.request.urlopen(req, timeout=timeout) as r:
            return Response(r.status, list(r.headers.items()), r.read(), time.time() - t)
    except urllib.error.HTTPError as e:
        return Response(e.code, list(e.headers.items()), e.read(), time.time() - t)


class Schemas:
    """JSON Schema validation inside one description; a second, strict copy
    finds fields that the schema does not list."""

    def __init__(self, doc, draft7=False):
        import jsonschema
        from referencing import Registry, Resource
        from referencing.jsonschema import DRAFT202012, DRAFT7
        spec = DRAFT7 if draft7 else DRAFT202012
        self.cls = jsonschema.Draft7Validator if draft7 else jsonschema.Draft202012Validator
        self.registry = Registry().with_resource(
            'urn:doc', Resource.from_contents(doc, default_specification=spec))
        strict = strict_copy(doc) if not draft7 else doc
        self.strict = Registry().with_resource(
            'urn:doc', Resource.from_contents(strict, default_specification=spec))

    def errors(self, value, pointer, strict=False):
        v = self.cls({'$ref': 'urn:doc#' + pointer}, registry=self.strict if strict else self.registry,
                     format_checker=self.cls.FORMAT_CHECKER)
        return ['%s: %s' % ('/'.join(str(p) for p in e.absolute_path) or '(root)', e.message[:200])
                for e in v.iter_errors(value)]


def strict_copy(doc):
    """unevaluatedProperties: false on every object schema that is not a part
    of a composition (allOf/anyOf/oneOf member or the target of one), so that
    a field the description does not list is found."""
    doc = copy.deepcopy(doc)
    parts = set()      # ids of the dicts that are composition members
    targets = set()    # component schema names referenced by members

    def walk(node):
        if isinstance(node, dict):
            for k in ('allOf', 'anyOf', 'oneOf'):
                for m in node.get(k) or []:
                    parts.add(id(m))
                    ref = m.get('$ref', '') if isinstance(m, dict) else ''
                    if ref.startswith('#/components/schemas/'):
                        targets.add(ref.split('/')[-1])
            for v in node.values():
                walk(v)
        elif isinstance(node, list):
            for v in node:
                walk(v)
    walk(doc)
    schemas = (doc.get('components') or {}).get('schemas') or {}

    def mark(node, name=None):
        if isinstance(node, dict):
            objectish = 'properties' in node or 'allOf' in node
            if (objectish and id(node) not in parts and name not in targets
                    and 'additionalProperties' not in node and 'unevaluatedProperties' not in node):
                node['unevaluatedProperties'] = False
            for k, v in node.items():
                mark(v)
        elif isinstance(node, list):
            for v in node:
                mark(v)
    for n, s in schemas.items():
        mark(s, n)
    for item in (doc.get('paths') or {}).values():
        mark(item)
    return doc


class Contract:
    def __init__(self, args, openapi, asyncapi):
        self.base = args.base.rstrip('/')
        self.domain = args.domain
        self.safety_key = args.safety_key
        self.ops_key = args.ops_key
        self.entry_key = args.entry_key
        self.openapi = openapi
        self.asyncapi = asyncapi
        self.schemas = Schemas(openapi)
        self.async_schemas = Schemas(asyncapi, draft7=True)
        self.failures = []
        self.warnings = []
        self.rows = []            # (operationId, method, path, status, result)
        self.passed = {}          # operationId -> True once 2xx/101
        self.ops = {}
        for p, item in openapi['paths'].items():
            for m in METHODS:
                if m in item:
                    self.ops[item[m]['operationId']] = (m, p, item[m])

    # ------------------------------------------------------------ checks
    def fail(self, where, text):
        self.failures.append('%s: %s' % (where, text))

    def warn(self, where, text):
        if '%s: %s' % (where, text) not in self.warnings:
            self.warnings.append('%s: %s' % (where, text))

    def documented(self, op, status):
        responses = op['responses']
        r = responses.get(str(status)) or responses.get('default')
        if r is None:
            return None, None
        ptr = None
        if '$ref' in r:
            ptr = r['$ref'][1:]
            r = self.resolve(r['$ref'])
        return r, ptr

    def resolve(self, ref):
        node = self.openapi
        for part in ref[2:].split('/'):
            node = node[part.replace('~1', '/').replace('~0', '~')]
        return node

    def check(self, oid, path, res, expect=None, note=''):
        """Checks one response of operation oid; returns True if it passed."""
        method, template, op = self.ops[oid]
        where = '%s %s%s' % (method.upper(), path, (' (' + note + ')') if note else '')
        ok = True
        if expect is not None and res.status not in (expect if isinstance(expect, tuple) else (expect,)):
            self.fail(where, 'status %d, expected %s; body %r' % (res.status, expect, res.body[:200]))
            ok = False
        r, ptr = self.documented(op, res.status)
        if r is None:
            self.fail(where, 'status %d is not documented' % res.status)
            ok = False
        elif res.status != 304 and res.status != 101:
            content = r.get('content') or {}
            media = res.media()
            if content and media not in content:
                self.fail(where, 'media type %r not documented for %d (%s)'
                          % (media, res.status, ', '.join(content)))
                ok = False
            elif media in content:
                ok = self.check_body(where, oid, template, res, content[media], media,
                                     ptr, method) and ok
        self.rows.append((oid, method.upper(), path + ((' (' + note + ')') if note else ''),
                          res.status, 'ok' if ok else 'FAIL'))
        if ok and (200 <= res.status < 300 or res.status == 101):
            self.passed[oid] = True
        return ok

    def check_body(self, where, oid, template, res, media_obj, media, ptr, method):
        body = res.body
        if media == 'application/json':
            try:
                value = json.loads(body.decode('utf-8'))
            except (UnicodeDecodeError, ValueError) as e:
                self.fail(where, 'body is not JSON: %s' % e)
                return False
            if 'schema' not in media_obj:
                return True           # e.g. the descriptions themselves
            if ptr is None:
                ptr = '/paths/%s/%s/responses/%d' % (template.replace('~', '~0').replace('/', '~1'),
                                                       method, res.status)
            sp = '%s/content/%s/schema' % (ptr, media.replace('/', '~1'))
            errs = self.schemas.errors(value, sp)
            for e in errs[:5]:
                self.fail(where, 'schema: ' + e)
            if errs:
                return False
            for e in self.schemas.errors(value, sp, strict=True)[:5]:
                self.warn(oid, 'field not in the description: ' + e)
            return True
        if media == 'application/pdf':
            if not body.startswith(b'%PDF-'):
                self.fail(where, 'not a PDF file')
                return False
        elif media in ('application/xml', 'text/xml'):
            try:
                xml.dom.minidom.parseString(body)
            except Exception as e:
                self.fail(where, 'XML does not parse: %s' % e)
                return False
        elif media == 'text/html':
            if b'<' not in body[:200]:
                self.fail(where, 'not HTML')
                return False
        elif media == 'text/csv':
            if not body.startswith(b'\xef\xbb\xbf') or b'\r\n' not in body:
                self.fail(where, 'CSV without BOM or CRLF')
                return False
        if not body:
            self.fail(where, 'empty body')
            return False
        try:
            body.decode('utf-8') if media != 'application/pdf' else None
        except UnicodeDecodeError:
            self.fail(where, 'body is not UTF-8')
            return False
        return True

    # ------------------------------------------------------------ calls
    def key_for(self, op):
        roles = op.get('x-roles') or []
        if not roles or 'public' in roles or 'commentator' in roles:
            return None             # anonymous roles of the test configuration
        if 'safety' in roles:
            return self.safety_key
        if roles == ['entry']:
            return self.entry_key
        return self.ops_key

    def applies(self, oid):
        path = self.ops[oid][1]
        relay_only = '/legs/' in path or path.startswith('/api/v1/teams') or path.endswith('/changeover')
        individual_only = path.startswith('/api/v1/competitors/{bib}')
        if (self.ops[oid][2].get('x-roles') or []) == ['entry'] and not self.entry_key:
            return False            # data entry is checked only with --entry-key
        if self.domain == 'hk':
            return not relay_only
        return not individual_only

    def call(self, oid, params=None, query=None, key='default', headers=None, expect=None, note='',
             retry=True, body=None):
        method, template, op = self.ops[oid]
        path = template
        for k, v in (params or {}).items():
            path = path.replace('{%s}' % k, urllib.parse.quote(str(v), safe=''))
        if query:
            path += '?' + urllib.parse.urlencode(query)
        if key == 'default':
            key = self.key_for(op)
        until = time.time() + DOC_RETRY_S
        while True:
            res = request(self.base, path, key, headers, method=method.upper(), body=body)
            if not (retry and res.status == 503 and res.header('Retry-After') and time.time() < until):
                break
            time.sleep(min(int(res.header('Retry-After') or 1), 5))
        self.check(oid, path, res, expect, note)
        return res

    def json(self, res):
        try:
            return json.loads(res.body.decode('utf-8'))
        except ValueError:
            return {}

    # ------------------------------------------------------------ run
    def run(self):
        served = request(self.base, '/api/v1/openapi.json')
        with open(os.path.join(GEN, 'openapi.json'), 'rb') as f:
            if served.body != f.read():
                self.fail('openapi.json', 'the program serves a description other than doc/api/gen/openapi.json '
                          '(built from other sources?)')

        # Open operations and discovery.
        for oid in ('getApiRoot', 'getVersion', 'getHealth', 'getDocsPage', 'getV1Root', 'getV1Version',
                    'getOpenApiJson', 'getOpenApiYaml', 'getAsyncApiJson', 'getAsyncApiYaml'):
            self.call(oid, expect=200)
        page = request(self.base, '/api/docs').body.decode('utf-8', 'replace')
        if '<!--tp:application-->' in page or 'WebSocket messages' not in page:
            self.fail('GET /api/docs', 'not the page generated from the descriptions (V-SPEC-6)')
        self.call('getCompetition', expect=200)
        classes = self.json(self.call('getClasses', expect=200)).get('classes') or []
        controls = self.json(self.call('getControls', expect=200)).get('controls') or []
        self.call('getStatus', expect=200)
        if not classes:
            self.fail('discovery', 'no classes in the competition')
            return
        cls = max(classes, key=lambda c: c.get('entries') or 0)['name']
        code = controls[0]['code'] if controls else None
        if self.domain == 'hk':
            rows = self.json(self.call('getClassStandings', {'class': cls}, expect=200)).get('rows') or []
        else:
            rows = self.json(self.call('getClassLegStandings', {'class': cls, 'leg': 1}, expect=200)).get('rows') or []
        bib = rows[0]['bib'] if rows else None
        name = (rows[0].get('last_name') or rows[0].get('name') or 'xx')[:3] if rows else 'xx'

        # Every operation with a valid request.
        c, cl = {'class': cls}, {'class': cls, 'leg': 1}
        self.call('getClassSplits', c, expect=200)
        self.call('getStatusConnections', expect=200)
        self.call('getStatusApi', expect=200)
        # Phase 5: any valid key may ping (V-SYO-23); the audit log needs operations.
        self.call('getPing', key=self.safety_key, expect=200)
        self.call('getAuditLog', expect=200)
        self.call('getAuditLog', query={'since': 0, 'limit': 10}, expect=200, note='since, limit')
        if self.domain == 'hk':
            self.call('getClassStandings', c, {'splits': 'all'}, expect=200, note='splits=all')
        else:
            self.call('getClassStandings', c, expect=200)
            self.call('getClassLegSplits', cl, expect=200)
            self.call('getClassLegStandings', cl, {'splits': 'all'}, expect=200, note='splits=all')
        if code:
            self.call('getControlPassings', {'code': code}, expect=200)
            self.call('getControlPassings', {'code': code}, {'types': 'passing,correction,status', 'limit': 5},
                      expect=200, note='types')
        else:
            self.fail('discovery', 'no controls')
        self.call('searchCompetitors', query={'name': name}, expect=200)
        if bib is None:
            self.fail('discovery', 'no rows in the standings of ' + cls)
        elif self.domain == 'hk':
            self.call('getCompetitor', {'bib': bib}, expect=200)
        else:
            self.call('getTeam', {'bib': bib}, expect=200)
            self.call('getTeamLeg', {'bib': bib, 'leg': 1}, expect=200)
        for oid in ('getSafetySummary', 'getSafetyInForest', 'getSafetyLastSeen', 'getSafetyHistory'):
            self.call(oid, expect=200)
            self.call(oid, query={'format': 'csv'}, expect=200, note='csv')
        self.call('getSafetyHistory', query={'interval_min': 15, 'format': 'csv', 'delimiter': 'comma'},
                  expect=200, note='csv comma')
        if self.domain == 'relay':
            self.call('getSafetyChangeover', expect=200)
            self.call('getSafetyChangeover', query={'list': 'true', 'format': 'csv'}, expect=200, note='csv')
        for oid in ('getClassResultsHtml', 'getClassResultsJson', 'getClassResultsPdf'):
            self.call(oid, c, expect=200)
        if self.domain == 'relay':
            for oid in ('getLegResultsHtml', 'getLegResultsJson', 'getLegResultsPdf'):
                self.call(oid, cl, expect=200)
        for oid in ('getResultsHtml', 'getResultsJson', 'getResultsPdf'):
            self.call(oid, query={'classes': cls}, expect=200)
        self.call('getResultsIofXml', expect=200)
        self.websocket()

        # Error cases.
        self.call('getSafetySummary', key=None, expect=401, note='no key')
        self.call('getStatusApi', key=None, expect=401, note='no key')
        self.call('getStatusApi', key=self.safety_key, expect=403, note='safety key')
        self.call('getPing', key=None, expect=401, note='no key')
        self.call('getAuditLog', key=self.safety_key, expect=403, note='safety key')
        self.call('getAuditLog', query={'limit': 0}, expect=400, note='limit=0')
        self.call('getClassSplits', {'class': 'NO-SUCH-CLASS'}, expect=404, note='unknown class')
        self.call('getClassResultsHtml', {'class': 'NO-SUCH-CLASS'}, expect=404, note='unknown class')
        self.call('getSafetyHistory', query={'interval_min': 0}, expect=400, note='interval_min=0')
        self.call('getSafetySummary', query={'format': 'xls'}, expect=400, note='format=xls')
        self.call('getControlPassings', {'code': code or '31'}, {'limit': 0}, expect=400, note='limit=0')
        if self.domain == 'hk':
            self.call('getTeam', {'bib': bib or 1}, expect=400, note='relay only')
            self.call('getClassLegStandings', cl, expect=400, note='relay only')
            self.call('getSafetyChangeover', expect=400, note='relay only')
        else:
            self.call('getCompetitor', {'bib': bib or 1}, expect=400, note='individual only')
        for oid, params in (('getClassStandings' if self.domain == 'hk' else 'getClassLegStandings',
                             c if self.domain == 'hk' else cl),
                            ('getOpenApiJson', None), ('getDocsPage', None)):
            first = self.call(oid, params, expect=200, note='for ETag')
            etag = first.header('ETag')
            if etag:
                self.call(oid, params, headers={'If-None-Match': etag}, expect=304, note='If-None-Match')
            else:
                self.fail(oid, 'no ETag')

        if self.entry_key:
            self.entry(classes)

        for oid in self.ops:
            if self.applies(oid) and oid not in self.passed and oid not in KNOWN_GAPS:
                self.fail(oid, 'never answered with success in this run')

    # ------------------------------------------------------------ data entry
    def entry(self, classes):
        """DNS operations (phase 5 batch 2) through the program's own save
        path. The configuration of run-contract.ps1 has entry.enabled,
        entry.source = primary (no main computer to check) and an entry key
        without force. Every change is undone at the end."""
        hk = self.domain == 'hk'
        mark, clear, reopen = (('markCompetitorDns', 'clearCompetitorDns', 'reopenCompetitor') if hk
                               else ('markLegDns', 'clearLegDns', 'reopenLeg'))
        leg = 1
        open_leg = done_leg = 1

        # Every competitor with a start time is a row at the point start; the
        # finish rows give one with a time for the 409 case. The test data has
        # few competitors per class, so several classes are looked at.
        def target(bib):
            return {'bib': bib} if hk else {'bib': bib, 'leg': leg}

        open_bib = done_bib = None
        tries = 0
        for c in sorted(classes, key=lambda x: -(x.get('entries') or 0))[:30]:
            if open_bib is not None and done_bib is not None:
                break
            name = c.get('name')
            if not hk:
                leg = c.get('legs') or 1
            p = {'class': name} if hk else {'class': name, 'leg': leg}
            oid = 'getClassStandings' if hk else 'getClassLegStandings'
            if open_bib is None:
                start = self.json(self.call(oid, p, {'point': 'start'}, expect=200,
                                            note='point=start')).get('rows') or []
                for r in start:
                    if r.get('status_code') == '-' and r.get('last_passed') is None and tries < 20:
                        tries += 1
                        res = self.call(mark, target(r['bib']), expect=(200, 409), note='find an open one')
                        if res.status == 200 and self.json(res).get('changed'):
                            open_bib = r['bib']
                            open_leg = leg
                            break
            if done_bib is None:
                for r in self.json(self.call(oid, p, expect=200, note='finish')).get('rows') or []:
                    if r.get('time_ms') is not None:
                        done_bib = r['bib']
                        done_leg = leg
                        break
        if open_bib is None:
            self.fail(mark, 'no open competitor in the first 30 classes')
            return
        leg = open_leg
        t = target(open_bib)
        body = self.json(self.call(mark, t, expect=200, note='again'))
        if body.get('changed') is not False or body.get('status') != 'E':
            self.fail(mark, 'repeat should be changed false, status E: %r' % body)
        etag = self.call(clear, t, expect=200).header('ETag')
        if not etag:
            self.fail(clear, 'no ETag')
        self.call(mark, t, headers={'If-Match': '"rnot-the-etag"'}, expect=412, note='wrong If-Match')
        self.call(mark, t, headers={'If-Match': etag or '*'}, body={'reason': 'contract test'}, expect=200,
                  note='If-Match, reason')
        self.call(reopen, t, expect=200)
        self.call(reopen, t, expect=200, note='already open')
        if done_bib is not None:
            d = {'bib': done_bib} if hk else {'bib': done_bib, 'leg': done_leg}
            res = self.call(mark, d, expect=409, note='has a time')
            if self.json(res).get('error') != 'state_conflict':
                self.fail(mark, '409 without error state_conflict')
            self.call(clear, d, expect=(200, 409), note='not E')
        else:
            self.warn(mark, 'no competitor with a time for the 409 case')
        self.call(mark, t, query={'force': 'true'}, expect=403, note='force without the right')
        self.call(mark, t, body={'unknown': 1}, expect=400, note='invalid body')
        self.call(mark, t, key=None, expect=401, note='no key')
        self.call(mark, t, key=self.ops_key, expect=403, note='operations key')
        self.call(mark, {'bib': 99999} if hk else {'bib': 99999, 'leg': leg}, expect=404, note='unknown bib')
        entry = open_bib if hk else {'bib': open_bib, 'leg': leg}
        unknown = 99999 if hk else {'bib': 99999, 'leg': leg}
        res = self.json(self.call('markDnsBatch', body={'entries': [entry, unknown], 'reason': 'contract'},
                                  expect=200))
        if res.get('changed') != 1 or res.get('failed') != 1:
            self.fail('markDnsBatch', 'expected 1 changed and 1 failed: %r' % res)
        self.call('markDnsBatch', body={'entries': []}, expect=400, note='empty')
        self.call(clear, t, expect=200, note='undo')
        log = self.json(self.call('getAuditLog', query={'limit': 50}, expect=200, note='after entry'))
        if not any(e.get('operation') == 'dns' and e.get('changed') for e in log.get('entries') or []):
            self.fail('getAuditLog', 'no audit entry of the DNS marks')
        if hk:
            self.start_time(open_bib)
        other = None
        if done_bib is not None:
            other = {'bib': done_bib} if hk else {'bib': done_bib, 'leg': done_leg}
        self.badge(t, other)
        self.penalties(t)
        if not hk:
            self.runner(t)

    def start_time(self, bib):
        """New start time (phase 5 batch 3) on an open competitor: read the
        record's ETag, the If-Match rules, and in an interval start a change
        of 10 s that is undone."""
        g, s = 'getStartTime', 'setStartTime'
        t = {'bib': bib}
        res = self.call(g, t, expect=200)
        cur = self.json(res)
        etag = res.header('ETag')
        if not etag:
            self.fail(g, 'no ETag')
            return
        if res.header('Cache-Control') != 'no-store':
            self.fail(g, 'Cache-Control %r' % res.header('Cache-Control'))
        start = cur.get('start')
        new = start or '12:00:00'
        if start:
            h, m, sec = start.split('.')[0].split(':')
            n = (int(h) * 3600 + int(m) * 60 + int(sec) + 10) % 86400
            new = '%02d:%02d:%02d' % (n // 3600, n // 60 % 60, n % 60)
        self.call(s, t, body={'start': new}, expect=428, note='no If-Match')
        self.call(s, t, body={'start': new}, headers={'If-Match': '"rnot-the-etag"'}, expect=412,
                  note='wrong If-Match')
        self.call(s, t, body={'start': '25:00:00'}, headers={'If-Match': etag}, expect=400, note='invalid time')
        self.call(s, t, body={'start': new}, headers={'If-Match': etag}, key=self.ops_key, expect=403,
                  note='operations key')
        if not cur.get('interval_start'):
            res = self.call(s, t, body={'start': new}, headers={'If-Match': etag}, expect=422,
                            note='not an interval start')
            if self.json(res).get('error') != 'not_interval_start':
                self.fail(s, '422 without error not_interval_start')
            self.warn(s, 'the class of bib %s is not an interval start: no change was tried' % bib)
            return
        if not start:
            self.warn(s, 'bib %s has no start time: no change was tried (it could not be undone)' % bib)
            return
        if cur.get('start_gate') and cur.get('actual_start') not in (None, start):
            self.warn(s, 'bib %s has an actual start: no change was tried' % bib)
            return
        res = self.call(s, t, body={'start': new, 'reason': 'contract test'}, headers={'If-Match': etag},
                        expect=200, note='change')
        body = self.json(res)
        if body.get('start') != new or body.get('changed') is not True or body.get('source') != 'api' or \
                body.get('previous_start') != start:
            self.fail(s, 'unexpected answer %r' % body)
        etag2 = res.header('ETag')
        if not etag2 or etag2 == etag:
            self.fail(s, 'the ETag did not change')
        self.call(s, t, body={'start': start}, headers={'If-Match': etag}, expect=412, note='old ETag')
        res = self.call(s, t, body={'start': start, 'reason': 'contract test undo'},
                        headers={'If-Match': etag2 or '*'}, expect=200, note='undo')
        if self.json(res).get('start') != start:
            self.fail(s, 'undo did not restore %s' % start)
        log = self.json(self.call('getAuditLog', query={'limit': 20}, expect=200, note='after start time'))
        if not any(e.get('operation') == 'start_time' and e.get('changed') for e in log.get('entries') or []):
            self.fail('getAuditLog', 'no audit entry of the start time change')

    def badge(self, t, other):
        """Card change (phase 5 batch 4) on the open competitor or leg t: a
        new card, the same again, If-Match, the card on another competitor
        (other) and back to the old card."""
        s = 'setCompetitorBadge' if self.domain == 'hk' else 'setLegBadge'
        card = 2000000000 + t['bib'] * 10 + t.get('leg', 0)
        self.call(s, t, body={'card': 0}, expect=400, note='card 0')
        self.call(s, t, body={'card': card}, key=self.ops_key, expect=403, note='operations key')
        self.call(s, t, body={'card': card, 'force': True}, expect=403, note='force without the right')
        res = self.call(s, t, body={'card': card, 'reason': 'contract test'}, expect=(200, 409), note='change')
        body = self.json(res)
        if res.status == 200 and body.get('changed') is False:
            # The test card of an earlier run (the API cannot remove a card).
            card += 5
            res = self.call(s, t, body={'card': card, 'reason': 'contract test'}, expect=200, note='change')
            body = self.json(res)
        if res.status == 409:
            if body.get('error') != 'readout_exists':
                self.fail(s, 'unexpected 409 %r' % body)
            self.warn(s, 'a card has been read for %r: no change was tried' % t)
            return
        old = body.get('previous_card')
        if body.get('card') != card or body.get('changed') is not True or body.get('slot') != 0:
            self.fail(s, 'unexpected answer %r' % body)
        etag = res.header('ETag')
        if not etag:
            self.fail(s, 'no ETag')
        if res.header('Cache-Control') != 'no-store':
            self.fail(s, 'Cache-Control %r' % res.header('Cache-Control'))
        again = self.json(self.call(s, t, body={'card': card}, headers={'If-Match': etag or '*'}, expect=200,
                                    note='same card, If-Match'))
        if again.get('changed') is not False:
            self.fail(s, 'the same card again should be changed false: %r' % again)
        self.call(s, t, body={'card': card + 1}, headers={'If-Match': '"rnot-the-etag"'}, expect=412,
                  note='wrong If-Match')
        if other is not None and other != t:
            res = self.call(s, other, body={'card': card}, expect=409, note='card in use')
            b = self.json(res)
            if b.get('error') != 'card_in_use' or b.get('holder') != t['bib'] or \
                    (self.domain != 'hk' and b.get('holder_leg') != t['leg']):
                self.fail(s, 'card_in_use should name %r: %r' % (t, b))
        else:
            self.warn(s, 'no other competitor for the card_in_use case')
        if old:
            res = self.call(s, t, body={'card': old, 'reason': 'contract test undo'}, expect=200, note='undo')
            if self.json(res).get('card') != old:
                self.fail(s, 'undo did not restore card %s' % old)
        else:
            self.warn(s, '%r had no card: the test card %d stays' % (t, card))
        log = self.json(self.call('getAuditLog', query={'limit': 20}, expect=200, note='after badge'))
        if not any(e.get('operation') == 'badge' and e.get('changed') for e in log.get('entries') or []):
            self.fail('getAuditLog', 'no audit entry of the card change')

    def penalties(self, t):
        """Shooting penalties (phase 5 batch 5) on the open competitor or leg
        t: read with the ETag, one shooting and the whole table, undone. In a
        competition without shootings only the 422 answers are checked."""
        hk = self.domain == 'hk'
        g, s, one = (('getPenalties', 'setPenalties', 'setShootingPenalty') if hk
                     else ('getLegPenalties', 'setLegPenalties', 'setLegShootingPenalty'))
        res = self.call(g, t, expect=(200, 422))
        if res.status == 422:
            err = self.json(res).get('error')
            if err not in ('penalties_not_used', 'unsupported_penalty_type'):
                self.fail(g, 'unexpected 422 %r' % err)
            n = dict(t, n=1)
            res = self.call(one, n, body={'misses': 1}, expect=422, note=err)
            if self.json(res).get('error') != err:
                self.fail(one, 'expected %s' % err)
            self.warn(s, 'the test competition has no shooting penalties (%s): no change was tried' % err)
            return
        cur = self.json(res)
        etag = res.header('ETag')
        if not etag:
            self.fail(g, 'no ETag')
        old = cur.get('shootings') or []
        if not old:
            self.fail(g, 'no shootings')
            return
        self.call(s, t, body={'shootings': old}, expect=428, note='no If-Match')
        self.call(s, t, body={'shootings': old + [0]}, headers={'If-Match': etag or '*'}, expect=422,
                  note='too many shootings')
        n = dict(t, n=len(old) + 1)
        self.call(one, n, body={'misses': 1}, expect=422, note='shooting number')
        n = dict(t, n=1)
        self.call(one, n, body={'misses': 1}, key=self.ops_key, expect=403, note='operations key')
        new = 1 if old[0] != 1 else 0
        res = self.call(one, n, body={'misses': new, 'reason': 'contract test'}, expect=200, note='one shooting')
        b = self.json(res)
        if (b.get('shootings') or [None])[0] != new or b.get('changed') is not True:
            self.fail(one, 'unexpected answer %r' % b)
        etag2 = res.header('ETag')
        res = self.call(s, t, body={'shootings': old, 'reason': 'contract test undo'},
                        headers={'If-Match': etag2 or '*'}, expect=200, note='undo')
        if self.json(res).get('shootings') != old:
            self.fail(s, 'undo did not restore %r' % old)
        log = self.json(self.call('getAuditLog', query={'limit': 20}, expect=200, note='after penalties'))
        if not any(e.get('operation') == 'penalties' and e.get('changed') for e in log.get('entries') or []):
            self.fail('getAuditLog', 'no audit entry of the penalties')

    def runner(self, t):
        """Runner of a relay leg (phase 5 batch 6): a new name with a
        Finnish letter, club and license, the checks of the name, and back."""
        s = 'setLegRunner'
        self.call(s, t, body={}, expect=400, note='empty body')
        self.call(s, t, body={'last_name': 'x' * 45}, expect=422, note='too long')
        self.call(s, t, body={'first_name': 'A|B'}, expect=422, note='unsupported character')
        self.call(s, t, body={'club': 'x'}, key=self.ops_key, expect=403, note='operations key')
        new = {'first_name': 'Testi', 'last_name': 'J\u00e4rvinen', 'club': 'Testiseura', 'license': 987654}
        res = self.call(s, t, body=dict(new, reason='contract test'), expect=200, note='change')
        b = self.json(res)
        old = b.get('previous') or {}
        for k, v in new.items():
            if b.get(k) != v:
                self.fail(s, '%s: expected %r, got %r' % (k, v, b.get(k)))
        if b.get('changed') is not True:
            self.fail(s, 'changed should be true: %r' % b)
        again = self.json(self.call(s, t, body=new, expect=200, note='again'))
        if again.get('changed') is not False:
            self.fail(s, 'the same values again should be changed false')
        self.call(s, t, body={'club': 'x'}, headers={'If-Match': '"rnot-the-etag"'}, expect=412,
                  note='wrong If-Match')
        undo = {'first_name': old.get('first_name') or '', 'club': old.get('club') or '',
                'license': old.get('license') or 0, 'reason': 'contract test undo'}
        if old.get('last_name'):
            undo['last_name'] = old['last_name']
        res = self.call(s, t, body=undo, expect=200, note='undo')
        b = self.json(res)
        for k in ('first_name', 'last_name', 'club', 'license'):
            if b.get(k) != old.get(k):
                self.fail(s, 'undo: %s is %r, was %r' % (k, b.get(k), old.get(k)))
        log = self.json(self.call('getAuditLog', query={'limit': 20}, expect=200, note='after runner'))
        if not any(e.get('operation') == 'runner' and e.get('changed') for e in log.get('entries') or []):
            self.fail('getAuditLog', 'no audit entry of the runner change')

    # ------------------------------------------------------------ WebSocket
    def websocket(self):
        oid = 'openWebSocket'
        u = urllib.parse.urlparse(self.base)
        where = 'GET /api/v1/ws'
        try:
            s = socket.create_connection((u.hostname, u.port or 80), timeout=10)
        except OSError as e:
            self.fail(where, 'connect: %s' % e)
            return
        try:
            key = base64.b64encode(os.urandom(16)).decode()
            s.sendall(('GET /api/v1/ws HTTP/1.1\r\nHost: %s\r\nUpgrade: websocket\r\nConnection: Upgrade\r\n'
                       'Sec-WebSocket-Key: %s\r\nSec-WebSocket-Version: 13\r\n'
                       'Sec-WebSocket-Protocol: tulospalvelu.v1\r\n\r\n' % (u.netloc, key)).encode())
            head = b''
            while b'\r\n\r\n' not in head:
                b = s.recv(4096)
                if not b:
                    break
                head += b
            head, rest = head.split(b'\r\n\r\n', 1) if b'\r\n\r\n' in head else (head, b'')
            lines = head.decode('latin-1').split('\r\n')
            status = int(lines[0].split()[1]) if lines and len(lines[0].split()) > 1 else 0
            hdrs = [tuple(x.split(':', 1)) for x in lines[1:] if ':' in x]
            hdrs = [(k.strip(), v.strip()) for k, v in hdrs]
            res = Response(status, hdrs, b'', 0)
            if not self.check(oid, '/api/v1/ws', res, 101):
                return
            if (res.header('Sec-WebSocket-Protocol') or '') != 'tulospalvelu.v1':
                self.fail(where, 'subprotocol %r' % res.header('Sec-WebSocket-Protocol'))
            buf = [rest]
            hello = self.ws_read(s, buf)
            self.ws_check(where, 'hello', hello)
            sub = {'op': 'subscribe', 'id': 1, 'types': ['passing']}
            self.ws_send(s, json.dumps(sub).encode())
            for _ in range(20):          # events may come before the reply
                m = self.ws_read(s, buf)
                if m is None or m.get('type') != 'passing':
                    break
            self.ws_check(where, 'subscribed', m)
        except (OSError, ValueError) as e:
            self.fail(where, 'WebSocket: %s' % e)
        finally:
            s.close()

    def ws_check(self, where, name, value):
        if value is None or value.get('type') != name:
            self.fail(where, 'expected %s, got %r' % (name, value))
            return
        ptr = '/components/messages/%s/payload' % name
        for e in self.async_schemas.errors(value, ptr)[:5]:
            self.fail(where, '%s: %s' % (name, e))

    @staticmethod
    def ws_send(s, payload):
        mask = os.urandom(4)
        n = len(payload)
        head = bytes([0x81]) + (bytes([0x80 | n]) if n < 126 else bytes([0xFE]) + struct.pack('>H', n))
        s.sendall(head + mask + bytes(b ^ mask[i % 4] for i, b in enumerate(payload)))

    @staticmethod
    def ws_read(s, buf):
        def need(n):
            while len(buf[0]) < n:
                b = s.recv(65536)
                if not b:
                    raise ValueError('connection closed')
                buf[0] += b
            d, buf[0] = buf[0][:n], buf[0][n:]
            return d
        while True:
            h = need(2)
            op, n = h[0] & 0x0F, h[1] & 0x7F
            if n == 126:
                n = struct.unpack('>H', need(2))[0]
            elif n == 127:
                n = struct.unpack('>Q', need(8))[0]
            data = need(n)
            if op == 1:
                return json.loads(data.decode('utf-8'))
            if op == 8:
                return None

    # ------------------------------------------------------------ report
    def report(self, profile):
        out = ['# REST API contract test (V-TST-2, V-PRX-9)', '',
               '- Base: %s, profile %s, domain %s' % (self.base, profile, self.domain),
               '- Operations: %d in the description, %d with success, %d not in this domain'
               % (len(self.ops), len(self.passed), sum(1 for o in self.ops if not self.applies(o))),
               '- Requests: %d, failures %d, warnings %d' % (len(self.rows), len(self.failures), len(self.warnings)),
               '', '## Failures', '']
        out += ['- ' + f for f in self.failures] or ['None.']
        out += ['', '## Warnings', '']
        out += ['- ' + w for w in self.warnings] or ['None.']
        out += ['', '## Requests', '', '| Operation | Method | Path | Status | Result |', '|---|---|---|---|---|']
        out += ['| %s | %s | `%s` | %d | %s |' % r for r in self.rows]
        return '\n'.join(out) + '\n'


def main(argv):
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--base', required=True)
    ap.add_argument('--domain', choices=('hk', 'relay'), required=True)
    ap.add_argument('--safety-key', required=True)
    ap.add_argument('--ops-key', required=True)
    ap.add_argument('--entry-key', help='a key with the role entry; without it data entry is not checked')
    ap.add_argument('--profile', default='direct')
    ap.add_argument('--report')
    args = ap.parse_args(argv[1:])
    try:
        import jsonschema  # noqa: F401
        import referencing  # noqa: F401
    except ImportError:
        sys.stderr.write('contract.py: install the locked tools: '
                         'python -m pip install -r doc/api/tools/requirements.lock\n')
        return 2
    with open(os.path.join(GEN, 'openapi.json'), encoding='utf-8') as f:
        openapi = json.load(f)
    with open(os.path.join(GEN, 'asyncapi.json'), encoding='utf-8') as f:
        asyncapi = json.load(f)
    c = Contract(args, openapi, asyncapi)
    c.run()
    text = c.report(args.profile)
    if args.report:
        with open(args.report, 'w', encoding='utf-8', newline='\n') as f:
            f.write(text)
    for w in c.warnings:
        print('WARNING ' + w)
    for f in c.failures:
        print('FAIL ' + f)
    print('contract %s %s: %d requests, %d operations ok, %d failures, %d warnings'
          % (args.profile, args.domain, len(c.rows), len(c.passed), len(c.failures), len(c.warnings)))
    return 1 if c.failures else 0


if __name__ == '__main__':
    sys.exit(main(sys.argv))
