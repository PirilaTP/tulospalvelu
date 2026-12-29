#!/usr/bin/env python3
"""Compare two linked ViestiWin stations after the relay emit test (gen_relay_matrix.py).

Usage: python compare_relay_stations.py <reader folder> <peer folder> [--only=R01,R06,...]

For every scenario the table shows, for the reader station (cards were read there) and the peer
(reached only over the link): the finish time of leg 1 (ms after the zero of the clock, -86400000 =
none), the status byte block of the leg, the badges, the number of emit records of the team and the course
positions found in the last record with the first badge (the merged copy after a second card).
Verdict: SAME / DIFF / NOT SENT (peer has no emit record of the team) / NOT RUN (reader has none).
"""
import json
import os
import struct
import sys

args = [a for a in sys.argv[1:] if not a.startswith('--only=')]
only = [a[7:].split(',') for a in sys.argv[1:] if a.startswith('--only=')]
FR, FP = os.path.abspath(args[0]), os.path.abspath(args[1])
RECL, BASE, LEGSZ = 1524, 138, 154
m = json.load(open(os.path.join(FR, 'relay_matrix.json')))
COURSE = m['course']
S = [s for s in m['scenarios'] if s['id'] != 'T1' and (not only or s['id'] in only[0])]


def load(folder):
    kil = open(os.path.join(folder, 'KILP.DAT'), 'rb').read()
    p = os.path.join(folder, 'EMIT.DAT')
    emd = open(p, 'rb').read() if os.path.exists(p) else b''
    recs = []
    for i in range(len(emd) // 188):
        b = emd[i * 188:(i + 1) * 188]
        recs.append((i, struct.unpack('<i', b[4:8])[0], struct.unpack('<hh', b[176:180]),
                     [c for c in b[21:70] if c and c != 250]))
    return kil, recs


def state(kil, recs, s):
    b = kil[s['rec'] * RECL:(s['rec'] + 1) * RECL]
    leg = b[BASE:BASE + LEGSZ]
    badges = struct.unpack('<ii', leg[101:109])
    maali, rank = struct.unpack('<ih', leg[148:154])
    # the relay program stores a badge as 1000000 + the imported number
    ids = set(x + k for x in (s['b1'], s['b2'], s['b2reg']) if x for k in (0, 1000000))
    mine = [r for r in recs if r[1] in ids]
    own = [r for r in mine if r[1] in (s['b1'], s['b1'] + 1000000)]
    last = own[-1][3] if own else []
    pos = sorted(set(COURSE.index(c) + 1 for c in last if c in COURSE))
    return dict(maali=maali, rank=rank, badges='%d/%d' % badges, n=len(mine), pos=pos,
                leg=leg[109:148].hex())


kr, rr = load(FR)
kp, rp = load(FP)
print('| Id | reader finish | peer finish | reader badges | peer badges | reader emit recs | peer emit recs | '
      'reader controls | peer controls | Verdict |')
print('|---|---|---|---|---|---|---|---|---|---|')
same = diff = notsent = 0
for s in S:
    a, b = state(kr, rr, s), state(kp, rp, s)
    if a['n'] == 0:
        v = 'NOT RUN'
    elif b['n'] == 0:
        v = 'NOT SENT'
        notsent += 1
    elif (a['maali'], a['badges'], a['pos'], a['leg']) == (b['maali'], b['badges'], b['pos'], b['leg']) \
            and a['n'] == b['n']:
        v = 'SAME'
        same += 1
    else:
        v = 'DIFF'
        diff += 1
    print('| %s | %d | %d | %s | %s | %d | %d | %s | %s | %s |' % (
        s['id'], a['maali'], b['maali'], a['badges'], b['badges'], a['n'], b['n'],
        ','.join(map(str, a['pos'])) or '-', ','.join(map(str, b['pos'])) or '-', v))
print('\nSAME %d, DIFF %d, NOT SENT %d' % (same, diff, notsent))
