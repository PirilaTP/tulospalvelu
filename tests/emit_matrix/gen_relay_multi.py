#!/usr/bin/env python3
"""Relay emit test for legs 2 and later (sequential legs) of the small relay competition "para3abc".

Usage: python gen_relay_multi.py <relay folder with KILP.DAT, KilpSrj.xml (para3abc)> <out folder> [start hour [t0 hours]]

Like gen_relay_matrix.py (leg 1 only) but with a card per leg: the runner of leg n starts when the runner of
leg n-1 finishes, and every leg of a team has its own Badge (and, where wanted, a registered Badge2).
Writes into <out folder>: KILP.DAT (5 teams, bib 101..105, class PARN), radat.xml (course A of 10 controls, codes
101..110), import files emit_A.dat ... emit_G.dat (one import at a time: every file ends with an empty record,
the reader thread needs one record after a card), relay_multi.json (true times) and SCENARIOS_RELAY_MULTI.md.

Scenarios (L = leg, c1 = card 1 positions, c2 = card 2):
  M1 L1 control 5 missing + card 2 complete (registered), then L2 complete   (leg 2 starts at the merged finish)
  M2 L1 complete, L2 control 5 missing + card 2 complete (registered)
  M3 L1 complete, L2 blank + card 2 complete (registered)
  M4 L1, L2, L3 complete                                                   (plain chain)
  M5 L1 complete, L2 control 5 missing and card 2 declined, then L3 complete (leg after an unfinished leg)
Import groups (answers in brackets): A = M2L1 M3L1 M4L1 M4L2 M4L3 M5L1 M1L1 (M1 question: yes); B = M1C2;
C = M1L2 M5L2 (M5 question: no); D = M5L3 M2L2 (M2 question: yes); E = M2C2; F = M3L2 (error, question: yes); G = M3C2.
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

# team -> leg -> (c1 positions or 'blank', c2 positions or None); legs not listed are not read
TEAMS = [
    ('M1', {1: (m5, ALL), 2: (ALL, None)}),
    ('M2', {1: (ALL, None), 2: (m5, ALL)}),
    ('M3', {1: (ALL, None), 2: ('blank', ALL)}),
    ('M4', {1: (ALL, None), 2: (ALL, None), 3: (ALL, None)}),
    ('M5', {1: (ALL, None), 2: (m5, 'declined'), 3: (ALL, None)}),
]
GROUPS = {
    'A': [('M2', 1, 1), ('M3', 1, 1), ('M4', 1, 1), ('M4', 2, 1), ('M4', 3, 1), ('M5', 1, 1), ('M1', 1, 1)],
    'B': [('M1', 1, 2)],
    'C': [('M1', 2, 1), ('M5', 2, 1)],
    'D': [('M5', 3, 1), ('M2', 2, 1)],
    'E': [('M2', 2, 2)],
    'F': [('M3', 2, 1)],
    'G': [('M3', 2, 2)],
}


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

# true times: leg n starts when leg n-1 of the team finishes
cards = {}
for i, (tid, legs) in enumerate(TEAMS):
    rng = random.Random(7000 + i)
    prev_fin = START
    for leg in sorted(legs):
        t = prev_fin + 20 if leg > 1 else START + 5 * 60
        ab = []
        for _ in CODES:
            t += rng.randint(150, 420)
            ab.append(t)
        fin = t + rng.randint(60, 200)
        c1, c2 = legs[leg]
        base1 = (START - 60 - (i % 7) * 13) if leg == 1 else prev_fin - 120 - (i % 5) * 7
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
        info[tid]['legs'][leg].update(ab=ab, fin=fin, start=(prev_fin if leg > 1 else START))
        # the leg is finished (for the start of the next one) when the card is complete, or completed by card 2
        merged = c1 != 'blank' and len(c1) == NC or isinstance(c2, list)
        if merged:
            prev_fin = fin
        else:
            prev_fin = fin           # the next leg is generated anyway; the program will not start it
blank = bytearray(188)
struct.pack_into('<I', blank, 0, PKG)
for g, items in GROUPS.items():
    data = b''
    for tid, leg, which in items:
        data += cards[(tid, leg)][which - 1]
    open(os.path.join(ROOT, 'emit_%s.dat' % g), 'wb').write(data + bytes(blank))
json.dump(dict(course=list(CODES), nc=NC, recl=RECL, start=START, teams=info, groups=GROUPS),
          open(os.path.join(ROOT, 'relay_multi.json'), 'w'), indent=1)
lines = ['# Relay emit test, legs 2 and later (class PARN, start 13:00:00, t0 12)', '',
         'Course A: controls 101..110. Import groups in order, one import form run each:', '']
for g, items in GROUPS.items():
    lines.append('* %s: %s' % (g, ', '.join('%sL%dC%d' % x for x in items)))
open(os.path.join(ROOT, 'SCENARIOS_RELAY_MULTI.md'), 'w', encoding='utf-8').write('\n'.join(lines) + '\n')
print('teams', len(TEAMS), 'groups', len(GROUPS))
