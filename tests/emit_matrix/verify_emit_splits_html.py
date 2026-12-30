#!/usr/bin/env python3
"""Verify the HTML "Emit-valiajat" printout (Tulosteet - Tiedostotulostus - Tulokset - Emit-valiajat, 'Ajat rasteittain').

Usage: python verify_emit_splits_html.py <printout.html> <matrix json> [relay]

Each row of the table: place, name, then for every control (the finish control is left out) the rank at the control
and the cumulative time m:ss since the start, then the result. For every competitor found in the matrix (by name; for
the relay by 'Rnn Kortti') the script checks
  * the cumulative time of every punched control against the true time (+-2 s; the printout rounds to seconds),
  * that controls that were not punched (on any card used) have no time,
  * the rank at every control against the ranks computed from the TRUE times of all competitors in the table
    (a competitor within 2 s counts either way, as the printout rounds to seconds).
For a card with two controls swapped the rank column of the swapped controls is left out of the rank check.
"""
import html
import json
import re
import sys

page, mj = sys.argv[1], sys.argv[2]
_raw = open(page, encoding='utf-8', errors='replace').read()
_tables = re.findall(r'<table.*?</table>', _raw, re.S)
if len(_tables) > 1 and '--part' not in sys.argv:            # several tables in one file: check each
    import os
    import subprocess
    import tempfile
    rc = 0
    for _i, _tb in enumerate(_tables):
        _fn = os.path.join(tempfile.gettempdir(), 'emitsplit_part%d.html' % _i)
        open(_fn, 'w', encoding='utf-8').write(_tb)
        print('--- table %d of %d' % (_i + 1, len(_tables)))
        rc |= subprocess.run([sys.executable, __file__, _fn, mj] + sys.argv[3:] + ['--part']).returncode
    sys.exit(rc)
relay = 'relay' in sys.argv[3:]
m = json.load(open(mj))
nc = m['nc']
byname = {}
for s in m['scenarios']:
    if s['id'] == 'T1':
        continue
    key = ('R%02d Kortti' % int(s['id'][1:])) if relay else s['name']
    byname[key] = s
t = open(page, encoding='utf-8', errors='replace').read()
rows = re.findall(r'<tr[^>]*>(.*?)</tr>', t, re.S)
table = []
for r in rows:
    cells = [html.unescape(re.sub(r'<[^>]+>', '', c)).strip() for c in re.findall(r'<t[dh][^>]*>(.*?)</t[dh]>', r, re.S)]
    if len(cells) >= 4 and re.fullmatch(r'\d+\.?', cells[0]):
        table.append(cells)


def secs(x):
    a = x.split(':')
    return int(a[0]) * 60 + int(a[1]) if len(a) == 2 else int(a[0]) * 3600 + int(a[1]) * 60 + int(a[2])


comp = []
for c in table:
    name = c[1]
    s = byname.get(name)
    if s is None:
        # names with non-ascii characters are mangled by the console; match on the ascii prefix
        cand = [k for k in byname if k.split()[0] == name.split()[0]]
        s = byname[cand[0]] if len(cand) == 1 else None
    if s is None:
        print('no scenario for', name)
        continue
    cols = c[2:]
    got = {}
    npos = nc if len(cols) >= 2 * nc + 1 else nc - 1      # leg table: 10 legs, cumulative table: finish left out
    for p in range(1, npos + 1):
        rk, tm = cols[2 * (p - 1)], cols[2 * (p - 1) + 1]
        got[p] = (rk, tm)
    comp.append((s, name, got))

start = lambda s: s.get('start') or 11 * 3600
leg = bool(comp) and len(comp[0][2]) == nc
npos = nc if leg else nc - 1
bad = 0
truth = {}
for s, name, got in comp:
    pos = set(s['exp_pos'])
    tr = {}
    for p in range(1, nc + 1):
        if p in pos:
            tm = s['ab'][p - 1]
            if s.get('kind') == 'swap45' and p in (4, 5):
                tm = s['ab'][4] if p == 4 else s['ab'][3]
            tr[p] = tm - start(s)
    if leg:                                   # leg time = time at the control - time at the previous one
        lg = {}
        for p in range(1, nc + 1):
            if p in tr and (p == 1 or (p - 1) in tr) and tr[p] - (tr[p - 1] if p > 1 else 0) > 0:
                lg[p] = tr[p] - (tr[p - 1] if p > 1 else 0)
        tr = lg
    truth[s['id']] = tr
for s, name, got in comp:
    tr = truth[s['id']]
    line = []
    ok = True
    for p in range(1, npos + 1):
        rk, tm = got[p]
        if p in tr:
            if not tm or tm == '-':
                ok = False; line.append('%d:missing' % p); continue
            d = secs(tm) - tr[p]
            if abs(d) > 2:
                ok = False; line.append('%d:%+ds' % (p, d))
        else:
            if tm and tm != '-':
                ok = False; line.append('%d:unexpected' % p)
    # ranks from true times
    for p in range(1, npos + 1):
        if p not in tr or (s.get('kind') == 'swap45' and p in (4, 5) and not leg):
            continue
        rk = got[p][0].rstrip('.')
        others = [truth[o['id']][p] for o, n, g in comp if o['id'] != s['id'] and p in truth[o['id']]]
        lo = 1 + sum(1 for x in others if x < tr[p] - 2)       # competitors clearly faster
        hi = 1 + sum(1 for x in others if x <= tr[p] + 2)      # plus those within the 2 s rounding window
        if not rk.isdigit() or not (lo <= int(rk) <= hi):
            ok = False; line.append('rank%d:%s not in %d..%d' % (p, got[p][0], lo, hi))
    bad += (not ok)
    print('%-5s %-18s %s %s' % (s['id'], name[:18], 'PASS' if ok else 'FAIL', ' '.join(line)))
print('%d competitors, %s' % (len(comp), 'all PASS' if not bad and comp else '%d FAIL' % bad))
sys.exit(1 if bad or not comp else 0)
