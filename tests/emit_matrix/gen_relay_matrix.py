#!/usr/bin/env python3
"""Relay emit test: normal (one card) and double (second badge) reading on leg 1 of 12 teams.

Usage: python gen_relay_matrix.py <relay folder with KILP.DAT, KilpSrj.xml (para3abc)> <out folder> [start hour [t0 hours]]

ViestiWin keeps times relative to t0 = 12:00: pass 12 as the last argument so that the card read time and the
finish time of the emit records are written as clock - t0 (the printed reports are then exact). The start hour
must also be put into the class StartTime of KilpSrj.xml. Default: start 11, t0 0 (as the first two-station run).

The base competition is the small relay competition "para3abc" (class PARN, leg 1 starts at the class
start (11:00:00 or the hour given as third argument)). The script
  * writes radat.xml with course A of 10 controls (codes 101..110),
  * writes KILP.DAT with 12 teams (bib 101..112, class PARN) cloned from team 102; leg 1 of team i gets
    Badge 970001+i and, where wanted, a registered Badge2 (980001+i),
  * writes emit_relay.dat (188-byte emit records, scenario after scenario, card 1 then card 2),
    relay_matrix.json and SCENARIOS_RELAY.md.
Record layouts: relay record, see doc/arkkitehtuuri/tiedostomuodot.md (base 138 bytes + 154 per leg,
leg badge[2] at leg offset 101); emit record as HK (emittp), kilpno at 176, osuus at 178.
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
EXTRA = 99
START = (int(sys.argv[3]) if len(sys.argv) > 3 else 11) * 3600      # class start hour (third argument)
T0H = int(sys.argv[4]) if len(sys.argv) > 4 else 0                   # hours subtracted from the card read time and finish time (fourth argument)
CODES = tuple(range(101, 111))
OTHER = (601, 602, 603)
NC = len(CODES)
ALL = list(range(1, NC + 1))


def without(*miss):
    return [p for p in ALL if p not in miss]


S = []


def sc(sid, desc, c1, c2=None, exp='A', answer=None, kind=''):
    S.append(dict(id=sid, desc=desc, c1=list(c1), c2=c2, exp=exp, answer=answer, kind=kind))


def c2(pos, D=4000, gap=60, reg='reg', other=False):
    return dict(pos=list(pos), D=D, gap=gap, reg=reg, other=other)


m5 = without(5)
m379 = without(3, 7, 9)
sc('R01', 'One card, complete', ALL, exp='A')
sc('R02', 'One card, complete plus an extra non-course punch', ALL, exp='A', kind='extra')
sc('R03', 'One card, control 5 missing, second card declined', m5, exp='U', answer='ei')
sc('R04', 'One card, first control missing, second card declined', without(1), exp='U', answer='ei')
sc('R05', 'One card, blank, second card declined', [], exp='U', kind='blank', answer='ei')
sc('R06', 'Control 5 missing, card 2 complete, Badge2 registered', m5, c2(ALL), 'A', answer='kylla')
sc('R07', 'Control 5 missing, card 2 complete, card 2 not registered', m5, c2(ALL, reg='unreg'), 'A',
   answer='kylla')
sc('R08', 'Control 5 missing, card 2 has only control 5', m5, c2([5]), 'A', answer='kylla')
sc('R09', 'Controls 3,7,9 missing, card 2 complete', m379, c2(ALL), 'A', answer='kylla')
sc('R10', 'Controls 3,7,9 missing, card 2 has 3 and 7 only', m379, c2([3, 7]), 'U', answer='kylla')
sc('R11', 'First control missing, card 2 complete, not registered', without(1), c2(ALL, reg='unreg'), 'A',
   answer='kylla')
sc('R12', 'Card 1 blank, card 2 complete', [], c2(ALL), 'A', kind='blank', answer='kylla')
sc('T1', 'Trailing record: stays unprocessed (the reader thread needs one record after a card)', ALL)

raw = open(os.path.join(SRC, 'KILP.DAT'), 'rb').read()
head = raw[:RECL]
tmpl = raw[2 * RECL:3 * RECL]            # team 102 (clean)
teams = [s for s in S if s['id'] != 'T1']
out = bytearray(head)
for i, s in enumerate(teams):
    b = bytearray(tmpl)
    bib = 101 + i
    struct.pack_into('<h', b, 2, bib)
    b[8:8 + 51] = (b'Seura%02d' % (i + 1)).ljust(51, b'\0')
    b[71:71 + 8] = (b'Team%02d' % (i + 1)).ljust(8, b'\0')
    nm = b'R%02d|Kortti' % (i + 1)
    b[BASE:BASE + 41] = nm.ljust(41, b'\0')
    reg = s['c2']['reg'] if s['c2'] else None
    s['bib'] = bib
    s['rec'] = len(out) // RECL
    s['b1'] = 970001 + i
    s['b2'] = {'reg': 980001 + i, 'unreg': 990001 + i, None: 0}[reg]
    s['b2reg'] = 980001 + i if reg == 'reg' else 0
    struct.pack_into('<ii', b, BASE + BADGE_OFF, s['b1'], s['b2reg'])
    for leg in range(NLEG):                      # course A through the leg's dispersion code
        b[BASE + leg * LEGSZ + 92:BASE + leg * LEGSZ + 101] = b'A'.ljust(9, bytes(1))
    for leg in range(NLEG):                      # no finish time, no rank (TMAALI0 = -24 h in ms)
        struct.pack_into('<ih', b, BASE + leg * LEGSZ + 148, -86400000, 0)
    out += b
struct.pack_into('<i', out, 6, len(out) // RECL)      # number of records in the header
open(os.path.join(ROOT, 'KILP.DAT'), 'wb').write(out)
shutil.copy(os.path.join(SRC, 'KilpSrj.xml'), os.path.join(ROOT, 'KilpSrj.xml'))

xml = ['﻿<?xml version="1.0" encoding="UTF-8" standalone="yes"?>',
       '<CourseData createTime="2026-12-06T10:00:00+02:00" creator="gen_relay_matrix">',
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


def build(i, s):
    rng = random.Random(9000 + i)
    t = START + 5 * 60
    ab = []
    for _ in CODES:
        t += rng.randint(150, 420)
        ab.append(t)
    fin = t + rng.randint(60, 200)
    base1 = START - 60 - (i % 7) * 13
    T1 = (fin + 240 + (i * 37) % 500) * 10
    maali = fin * 10
    pun1 = []
    if s['kind'] != 'blank':
        pun1 = [(CODES[p - 1], ab[p - 1] + (1 if i % 3 == 0 else 0)) for p in s['c1']]
    if s['kind'] == 'extra':
        pun1.append((EXTRA, (ab[2] + ab[3]) // 2))
    rec1 = make_record(s['b1'], T1, maali, pun1, T1 // 10 - base1, base1)
    rec2 = None
    if s['c2']:
        c = s['c2']
        base2 = base1 - c['D']
        T2 = T1 + 10 * c['gap']
        pun2 = [(CODES[p - 1], ab[p - 1] + (1 if (i + p) % 2 else 0)) for p in c['pos']]
        rec2 = make_record(s['b2'], T2, maali, pun2, T2 // 10 - base2, base2)
    s['ab'], s['fin'], s['base1'] = ab, fin, base1
    return rec1, rec2


emit = b''
for i, s in enumerate(S):
    if s['id'] == 'T1':
        s['bib'] = 101
        s['b1'] = 970001
        s['b2'] = 0
        s['b2reg'] = 0
        s['rec'] = 1
        s['c2'] = None
        s['kind'] = ''
        s['c1'] = ALL
    r1, r2 = build(i, s)
    s['row1'] = len(emit) // 188
    emit += r1
    if r2:
        s['row2'] = len(emit) // 188
        emit += r2
open(os.path.join(ROOT, 'emit_relay.dat'), 'wb').write(emit)

for s in S:
    pos = set() if s['kind'] == 'blank' else set(s['c1'])
    if s['c2'] and not s['c2']['other']:
        pos |= set(s['c2']['pos'])
    s['exp_pos'] = sorted(pos)
for s in S:
    s['start'] = START
json.dump(dict(course=list(CODES), nc=NC, recl=RECL, scenarios=S), open(os.path.join(ROOT, 'relay_matrix.json'), 'w'),
          indent=1)

lines = ['# Relay emit test matrix (leg 1 of 12 teams, class PARN, start 11:00:00)', '',
         'Course A: controls %s. Rows are 1-based rows of emit_relay.dat for the file import form.' %
         ' '.join(map(str, CODES)), '',
         '| Id | Bib | Badge | Badge2 reg. | Card 2 badge | Card 1 | Card 2 | Rows | Answer | Expected | Description |',
         '|---|---|---|---|---|---|---|---|---|---|---|']
for s in S:
    p1 = 'blank' if s['kind'] == 'blank' else ','.join(map(str, s['c1']))
    if s['kind'] == 'extra':
        p1 += ' +99'
    p2 = (','.join(map(str, s['c2']['pos'])) or 'blank') if s['c2'] else '-'
    rows = '%d-%d' % (s['row1'] + 1, s['row2'] + 1) if s.get('row2') is not None else '%d' % (s['row1'] + 1)
    lines.append('| %s | %d | %d | %s | %s | %s | %s | %s | %s | %s | %s |' % (
        s['id'], s['bib'], s['b1'], s['b2reg'] or 'no', s['b2'] or '-', p1, p2, rows, s['answer'] or '-',
        'approved' if s['exp'] == 'A' else 'not approved', s['desc']))
open(os.path.join(ROOT, 'SCENARIOS_RELAY.md'), 'w', encoding='utf-8').write('\n'.join(lines) + '\n')
print('teams', len(teams), 'records', len(emit) // 188)
