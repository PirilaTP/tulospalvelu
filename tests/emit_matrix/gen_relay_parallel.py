#!/usr/bin/env python3
"""Relay emit test for PARALLEL legs of the small relay competition "para3abc" (KilpSrj.xml with leg 3 run by three
parallel runners 3A, 3B, 3C = record legs 3, 4, 5, and leg 4 (record leg 6) starting at the first finish of leg 3).

Usage: python gen_relay_parallel.py <relay folder with KILP.DAT, KilpSrj.xml (para3abc)> <out folder> [start hour [t0 hours]]

Record legs: 1, 2, 3 = 3A, 4 = 3B, 5 = 3C, 6 = leg 4 of the relay. The three parallel runners start together when
leg 2 finishes; 3B is the fastest, then 3A, then 3C; leg 6 starts at the first finish of 3A/3B/3C.
Teams: P1 = 3B has control 5 missing and a registered card 2 that completes it (the merge decides the first finish);
P2 = everything complete (control). Import groups: A = P2 L1..L6, P1 L1, P1 L2, P1 L3 (3A), P1 L5 (3C), P1 L4 (3B,
question yes); B = P1 L4 card 2; C = P1 L6.
"""
import json
import os
import random
import shutil
import struct
import sys

SRC = os.path.abspath(sys.argv[1])
ROOT = os.path.abspath(sys.argv[2])
os.makedirs(ROOT, exist_ok=True)
RECL, BASE, LEGSZ, NLEG = 1524, 138, 154, 9
BADGE_OFF = 101
READER = 250
PKG = 30000000
START = (int(sys.argv[3]) if len(sys.argv) > 3 else 13) * 3600
T0H = int(sys.argv[4]) if len(sys.argv) > 4 else 12
CODES = tuple(range(101, 111))
NC = len(CODES)
ALL = list(range(1, NC + 1))
m5 = [p for p in ALL if p != 5]

ALLP = ALL
TEAMS = [
    ('P1', {1: (ALLP, None), 2: (ALLP, None), 3: (ALLP, None), 4: (m5, ALLP), 5: (ALLP, None), 6: (ALLP, None)}),
    ('P2', {1: (ALLP, None), 2: (ALLP, None), 3: (ALLP, None), 4: (ALLP, None), 5: (ALLP, None), 6: (ALLP, None)}),
]
GROUPS = {
    'A': [('P2', 1, 1), ('P2', 2, 1), ('P2', 3, 1), ('P2', 4, 1), ('P2', 5, 1), ('P2', 6, 1), ('P1', 1, 1), ('P1', 2, 1),
          ('P1', 3, 1), ('P1', 5, 1), ('P1', 4, 1)],
    'B': [('P1', 4, 2)],
    'C': [('P1', 6, 1)],
}
SPEED = {3: (150, 420), 4: (90, 240), 5: (250, 520)}      # control interval range per parallel runner


def make_record(badge, T, maali, punches, L, clock_base):
    code = [0] * 50
    tm = [0] * 50
    rows = sorted(((c, a - clock_base) for c, a in punches), key=lambda x: x[1])
    k = 1
    for c, t in rows:
        code[k] = c
        tm[k] = max(1, min(65535, int(t)))
        k += 1
    code[k] = READER
    tm[k] = max(1, min(65535, int(L)))
    off = T0H * 36000
    T = (T - off) % 864000
    maali = (maali - off) % 864000
    return struct.pack('<IiHhii', PKG, badge, 0, 0, maali, T) + bytes(code) + \
        struct.pack('<50H', *tm) + struct.pack('<5h', 0, 0, 0, 0, 0) + struct.pack('<ii', badge, T + 12)


raw = open(os.path.join(SRC, 'KILP.DAT'), 'rb').read()
head = raw[:RECL]
tmpl = raw[2 * RECL:3 * RECL]
out = bytearray(head)
info = {}
for i, (tid, legs) in enumerate(TEAMS):
    b = bytearray(tmpl)
    bib = 101 + i
    struct.pack_into('<h', b, 2, bib)
    b[8:8 + 51] = (b'Seura%02d' % (i + 1)).ljust(51, b'\0')
    b[71:71 + 8] = (b'Team%02d' % (i + 1)).ljust(8, b'\0')
    info[tid] = dict(bib=bib, rec=len(out) // RECL, legs={})
    for leg in range(NLEG):
        b[BASE + leg * LEGSZ:BASE + leg * LEGSZ + 41] = (b'%s|Osuus%d' % (tid.encode(), leg + 1)).ljust(41, b'\0')
        b[BASE + leg * LEGSZ + 92:BASE + leg * LEGSZ + 101] = b'A'.ljust(9, bytes(1))
        struct.pack_into('<ih', b, BASE + leg * LEGSZ + 148, -86400000, 0)
        b1 = 970000 + 100 * (leg + 1) + i + 1
        spec = legs.get(leg + 1)
        reg = 980000 + 100 * (leg + 1) + i + 1 if spec and isinstance(spec[1], list) else 0
        struct.pack_into('<ii', b, BASE + leg * LEGSZ + BADGE_OFF, b1, reg)
        if spec:
            info[tid]['legs'][leg + 1] = dict(b1=b1, b2=reg, spec=[spec[0], spec[1]])
    out += b
struct.pack_into('<i', out, 6, len(out) // RECL)
open(os.path.join(ROOT, 'KILP.DAT'), 'wb').write(out)
shutil.copy(os.path.join(SRC, 'KilpSrj.xml'), os.path.join(ROOT, 'KilpSrj.xml'))

xml = ['﻿<?xml version="1.0" encoding="UTF-8" standalone="yes"?>',
       '<CourseData createTime="2026-12-06T10:00:00+02:00" creator="gen_relay_multi">',
       '\t<IOFVersion version="2.0.3"/>', '\t<Map>', '\t\t<Scale>10000</Scale>', '\t</Map>']
for c in CODES:
    xml += ['\t<Control>', '\t\t<ControlCode>%d</ControlCode>' % c, '\t\t<PunchingUnit>',
            '\t\t\t<UnitCode>%d</UnitCode>' % c, '\t\t</PunchingUnit>', '\t</Control>']
xml += ['\t<Course>', '\t\t<CourseName>A</CourseName>', '\t\t<CourseId />', '\t\t<CourseVariation>',
        '\t\t\t<CourseVariationId>0</CourseVariationId>', '\t\t\t<Name>A</Name>',
        '\t\t\t<CourseLength>0</CourseLength>', '\t\t\t<CourseClimb>0</CourseClimb>',
        '\t\t\t<ClearECard>-1</ClearECard>', '\t\t\t<AutoResult>Yes</AutoResult>']
for k, c in enumerate(CODES):
    xml += ['\t\t\t<CourseControl>', '\t\t\t\t<Sequence>%d</Sequence>' % (k + 1),
            '\t\t\t\t<ControlCode>%d</ControlCode>' % c, '\t\t\t</CourseControl>']
xml += ['\t\t</CourseVariation>', '\t</Course>', '</CourseData>', '']
open(os.path.join(ROOT, 'radat.xml'), 'wb').write('\r\n'.join(xml).encode('utf-8'))

cards = {}
for i, (tid, legs) in enumerate(TEAMS):
    rng = random.Random(7500 + i)
    fins = {}
    for leg in sorted(legs):
        if leg == 1:
            lstart = START
        elif leg == 2:
            lstart = fins[1]
        elif leg in (3, 4, 5):
            lstart = fins[2]
        else:
            lstart = min(fins[3], fins[4], fins[5])        # first finish of the parallel runners
        lo, hi = SPEED.get(leg, (150, 420))
        t = lstart + (5 * 60 if leg == 1 else 20)
        ab = []
        for _ in CODES:
            t += rng.randint(lo, hi)
            ab.append(t)
        fin = t + rng.randint(60, 200)
        fins[leg] = ab[-1]                                 # the course finishes on control 110
        c1, c2 = legs[leg]
        base1 = (START - 60 - (i % 7) * 13) if leg == 1 else lstart - 120 - (i % 5) * 7
        T1 = (fin + 240 + (i * 37) % 500) * 10
        maali = fin * 10
        pun1 = [] if c1 == 'blank' else [(CODES[p - 1], ab[p - 1]) for p in c1]
        r1 = make_record(info[tid]['legs'][leg]['b1'], T1, maali, pun1, T1 // 10 - base1, base1)
        r2 = None
        if isinstance(c2, list):
            base2 = base1 - 4000
            T2 = T1 + 600
            pun2 = [(CODES[p - 1], ab[p - 1] + (1 if (i + p) % 2 else 0)) for p in c2]
            r2 = make_record(info[tid]['legs'][leg]['b2'], T2, maali, pun2, T2 // 10 - base2, base2)
        cards[(tid, leg)] = (r1, r2)
        info[tid]['legs'][leg].update(ab=ab, fin=fin, start=lstart)
blank = bytearray(188)
struct.pack_into('<I', blank, 0, PKG)
for g, items in GROUPS.items():
    data = b''
    for tid, leg, which in items:
        data += cards[(tid, leg)][which - 1]
    open(os.path.join(ROOT, 'emit_P%s.dat' % g), 'wb').write(data + bytes(blank))
json.dump(dict(course=list(CODES), nc=NC, recl=RECL, start=START, teams=info, groups=GROUPS),
          open(os.path.join(ROOT, 'relay_parallel.json'), 'w'), indent=1)
lines = ['# Relay emit test, parallel legs (class PARN, leg 3 = 3A/3B/3C)', '',
         'Course A: controls 101..110. Import groups in order, one import form run each:', '']
for g, items in GROUPS.items():
    lines.append('* %s: %s' % (g, ', '.join('%sL%dC%d' % x for x in items)))
open(os.path.join(ROOT, 'SCENARIOS_RELAY_PARALLEL.md'), 'w', encoding='utf-8').write('\n'.join(lines) + '\n')
print('teams', len(TEAMS), 'groups', len(GROUPS))
