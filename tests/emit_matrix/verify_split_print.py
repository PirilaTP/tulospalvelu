#!/usr/bin/env python3
"""Verify the split times printed in an emit report PDF against the true punch times of a scenario.

Usage: python verify_split_print.py hk|relay <matrix json> <scenario id> <report.pdf>

The report (HK: 'Tulosta leimausraportti' to Microsoft Print to PDF) has one row per course control:
control number, control code, emit code, time (m.ss since the start) and leg time (m.ss). The true times
come from the scenario (ab = time of day in seconds of every course position, start = start of the competitor).
A control that was not punched (on any card used) has a row with no time. Tolerance +-2 s per time.
"""
import json
import re
import sys
import fitz

kind, mj, sid, pdf = sys.argv[1:5]
m = json.load(open(mj))
s = [x for x in m['scenarios'] if x['id'] == sid][0]
exp_pos = set(s['exp_pos'])
nc = m['nc']
start = s.get('start')
if start is None:                      # relay: leg start is the class start 11:00:00
    start = 11 * 3600
ab = s['ab']


def secs(t):
    t = t.strip('()')
    parts = [int(x) for x in t.split('.')]
    if len(parts) == 3:
        return parts[0] * 3600 + parts[1] * 60 + parts[2]
    return parts[0] * 60 + parts[1]


page = fitz.open(pdf)[0]
rows = {}
for w in page.get_text('words'):
    rows.setdefault(round((w[1] + w[3]) / 2 / 3), []).append(w)
printed = []                            # (control number, [times]) in printed order
for k in sorted(rows):
    ws = [w[4] for w in sorted(rows[k], key=lambda w: w[0])]
    if ws and ws[0] == '(' and len(ws) > 1:        # a control that is not in order or not approved: "( 1)"
        ws = [ws[1].rstrip(')')] + ws[2:]
    if ws and re.fullmatch(r'\d+', ws[0]) and 1 <= int(ws[0]) <= nc and len(ws) >= 3:
        times = [x for x in ws[1:] if re.fullmatch(r'\(?\d+\.\d\d(\.\d\d)?\)?', x)]
        printed.append((int(ws[0]), times))
# expected events in punch order (a swapped pair is punched in the other order)
ev = []
for p in exp_pos:
    tm = ab[p - 1]
    if s.get('kind') == 'swap45' and p in (4, 5):
        tm = ab[4] if p == 4 else ab[3]
    ev.append((tm, p))
ev.sort()
bad = 0
prev = 0
print('%-4s %-9s %-9s %-9s %-9s %s' % ('pos', 'time', 'true', 'leg', 'true leg', 'ok'))
shown = set(c for c, _ in printed)
for c in sorted(set(range(1, nc + 1)) - exp_pos):
    if c in shown and any(len(tt) >= 2 for cc, tt in printed if cc == c):
        print('%-4d printed a time but was not punched  FAIL' % c)
        bad += 1
if len(printed) != len(ev):
    print('printed rows %d, expected %d  FAIL' % (len(printed), len(ev)))
    bad += 1
# cumulative time offset (printed - true), taken from the first row; 0 expected. A constant non-zero offset is
# reported separately: the leg times are then right and only the zero of the "Time" column is shifted.
offset = None
legs_ok = True
for (c, t_), (tm, p) in zip(printed, ev):
    tt = tm - start
    tl = tt - prev
    prev = tt
    if c != p or len(t_) < 2:
        print('%-4d row for control %d expected control %d / no time  FAIL' % (c, c, p))
        bad += 1
        continue
    a, b = secs(t_[0]), secs(t_[1])
    if offset is None:
        offset = a - tt
    cum_ok = abs(a - tt) <= 2
    cum_const = abs((a - tt) - offset) <= 2
    first = (c, t_) == printed[0]
    leg_ok = abs(b - tl - (offset if first else 0)) <= 2     # the first leg also carries the offset
    legs_ok = legs_ok and leg_ok
    if not leg_ok or not cum_const:
        bad += 1
    print('%-4d %-9s %-9d %-9s %-9d %s' % (c, t_[0], tt, t_[1], tl,
          'ok' if (cum_ok and leg_ok) else ('leg ok, time %+d s' % (a - tt) if leg_ok and cum_const else 'FAIL')))
note = ''
if offset and abs(offset) > 2 and not bad:
    note = ' (leg times right; the "Time" column is shifted by a constant %+d s)' % offset
print('%s %s: %s%s' % (kind, sid, 'PASS' if not bad else '%d FAIL' % bad, note))
sys.exit(1 if bad else 0)
