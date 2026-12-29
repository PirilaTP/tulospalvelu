#!/usr/bin/env python3
"""Verify the relay HTML "Emit-valiajat" printout (ViestiWin: Tulosteet - Tiedostotulostus - Emit-valiajat).

Usage: python verify_emit_splits_relay.py <printout.html> <relay_matrix.json>

Per team a table: Leg, Name, Course, leg time, then 'code: time' for every control (an empty cell for a control with
no time). The table is "Aika rastille" (time from the start to the control) or "Rastivalin aika" (leg time; the
program subtracts the time of the PREVIOUS course control, or 0 if that control has no time). A file made with
'Molemmat' holds both tables for every team.
For every team: every time within 2 s of the truth; controls not punched have no time. For the leg table also the
expected value when a control is missing: a leg after a missing control has an EMPTY cell (a time measured from the
start would not be a time between two controls). The team heading must not carry a place number.
"""
import html
import json
import re
import sys

page, mj = sys.argv[1], sys.argv[2]
m = json.load(open(mj))
nc = m['nc']
byno = {s['bib']: s for s in m['scenarios'] if s['id'] != 'T1'}
t = open(page, encoding='utf-8', errors='replace').read()
body = t[t.rfind('</style>'):]
parts = re.split(r'(<p><b>[^<]*</b></p>)', body)
teams = []
for i in range(1, len(parts), 2):
    head = html.unescape(re.sub(r'<[^>]+>', '', parts[i]))
    mm = re.match(r'\s*(?:(-?\d+)\.\s+)?(\d+)\s', head)
    kno = int(mm.group(2)) if mm else None
    if mm and mm.group(1):
        print('team %s: heading has a place number %s (expected none)' % (kno, mm.group(1)))
        heading_bad = True
    tbls = re.findall(r'<table.*?</table>', parts[i + 1], re.S | re.I)
    for tb in tbls:
        kind = 'cum' if 'Aika rastille' in tb or 'Start to control' in tb else 'leg'
        cells = re.findall(r'<td[^>]*?(?:/>|>(.*?)</td>)', tb.split('</tr>', 1)[1], re.S | re.I)
        row = []
        for c in cells[4:]:
            c = html.unescape(re.sub(r'<[^>]+>', '', c or '')).strip()
            mt = re.fullmatch(r'(\d+):\s*(\d+:\d+(?::\d+)?)', c) if c else None
            row.append((int(mt.group(1)), mt.group(2)) if mt else None)
        teams.append((kno, kind, row))


def secs(x):
    a = [int(v) for v in x.split(':')]
    return a[0] * 3600 + a[1] * 60 + a[2] if len(a) == 3 else a[0] * 60 + a[1]


bad = 1 if 'heading_bad' in globals() else 0
notes = 0
for kno, kind, row in teams:
    s = byno.get(kno)
    if s is None:
        print('team %s: no scenario' % kno)
        bad += 1
        continue
    st = s.get('start') or 11 * 3600
    pos = set(s['exp_pos'])
    tr = {p: s['ab'][p - 1] - st for p in pos}
    problems = []
    for p in range(1, nc + 1):
        cell = row[p - 1] if p - 1 < len(row) else None
        if kind == 'cum':
            exp = tr.get(p)
        else:
            exp = (tr[p] - (tr[p - 1] if p > 1 else 0)) if p in tr and (p == 1 or (p - 1) in tr) else None
        if exp is None:
            if cell is not None:
                problems.append('%d:unexpected' % p)
            continue
        if cell is None:
            problems.append('%d:missing' % p)
            continue
        if cell[0] != 100 + p or abs(secs(cell[1]) - exp) > 2:
            problems.append('%d:%s!=%d' % (p, cell[1], exp))
    note = ''
    if kind == 'leg':
        after_missing = [p for p in sorted(tr) if p > 1 and (p - 1) not in tr]
        if after_missing:
            note = ' (blank cell expected after missing control %s)' % after_missing
            notes += 1
    if problems:
        bad += 1
    print('%-4s %-4s %-3s %s%s' % (s['id'], kno, kind, 'PASS' if not problems else 'FAIL ' + ' '.join(problems), note))
print('%d tables, %s, %d notes' % (len(teams), 'all PASS' if not bad and teams else '%d FAIL' % bad, notes))
sys.exit(1 if bad or not teams else 0)
