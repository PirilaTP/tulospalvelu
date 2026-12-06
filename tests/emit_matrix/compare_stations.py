#!/usr/bin/env python3
"""Compare two stations (two HkKisaWin instances linked over UDP) after an emit test.

Usage: python compare_stations.py <folder A> <folder B> [--only=D03,N01,...]

Both folders hold the same competition made by gen_emit_matrix.py (matrix.json) and each program has
its own KILP.DAT and EMIT1.DAT. For every scenario the table shows what station A (the one the cards
were read on) and station B (reached only over the link) have:
  status   competitor status character in KILP.DAT (T approved, I not approved, others as in the program)
  result   result time in seconds
  badges   Badge1/Badge2 of the competitor
  emit     the emit records of the competitor's cards in EMIT1.DAT: number of records and the course
           positions found in the last one with Badge1 (the merged copy after a second card)
A row is SAME when A and B agree on all of them, DIFF when they do not, and NOT SENT when B still has the
initial state of the scenario (nothing arrived).
"""
import json
import os
import struct
import sys

args = [a for a in sys.argv[1:] if not a.startswith('--only=')]
only = [a[7:].split(',') for a in sys.argv[1:] if a.startswith('--only=')]
FA, FB = os.path.abspath(args[0]), os.path.abspath(args[1])
RECL, PV0 = 1352, 360
m = json.load(open(os.path.join(FA, 'matrix.json')))
COURSE = m['course']
S = [s for s in m['scenarios'] if s['id'] != 'T1' and (not only or s['id'] in only[0])]


def load(folder):
    kil = open(os.path.join(folder, 'KILP.DAT'), 'rb').read()
    p = os.path.join(folder, 'EMIT1.DAT')
    emd = open(p, 'rb').read() if os.path.exists(p) else b''
    recs = []
    for i in range(len(emd) // 188):
        b = emd[i * 188:(i + 1) * 188]
        badge = struct.unpack('<i', b[4:8])[0]
        codes = list(b[20:70])
        bib = struct.unpack('<5h', b[170:180])[3]
        recs.append((i, badge, bib, [c for c in codes[1:] if c and c != 250]))
    return kil, recs


def state(kil, recs, s):
    b = kil[s['rec'] * RECL:(s['rec'] + 1) * RECL]
    st = b[PV0 + 128:PV0 + 130].decode('utf-16le')
    badge = struct.unpack('<ii', b[PV0 + 68:PV0 + 76])
    res = struct.unpack('<i', b[PV0 + 160:PV0 + 164])[0] // 1000
    badges = set(x for x in (s['b1'], s['b2'], s['b2reg']) if x)
    mine = [r for r in recs if r[1] in badges or r[2] == s['bib']]
    own = [r for r in mine if r[1] == s['b1']]
    last = own[-1][3] if own else []
    pos = sorted(set(COURSE.index(c) + 1 for c in last if c in COURSE))
    return dict(status=st, result=res, badges='%d/%d' % badge, n=len(mine), pos=pos)


ka, ra = load(FA)
kb, rb = load(FB)
print('| Id | A status | B status | A result | B result | A badges | B badges | A emit recs | B emit recs | A controls | B controls | Verdict |')
print('|---|---|---|---|---|---|---|---|---|---|---|---|')
same = diff = notsent = 0
for s in S:
    a, b = state(ka, ra, s), state(kb, rb, s)
    fresh = b['n'] == 0 and b['status'] in ('\0', ' ', '-', 'I', '') and b['result'] == 0
    if a['n'] == 0:
        v = 'NOT RUN ON A'
    elif b['n'] == 0:
        v = 'NOT SENT'
        notsent += 1
    elif (a['status'], a['result'], a['badges'], a['pos']) == (b['status'], b['result'], b['badges'], b['pos']) and a['n'] == b['n']:
        v = 'SAME'
        same += 1
    else:
        v = 'DIFF'
        diff += 1
    print('| %s | %s | %s | %d | %d | %s | %s | %d | %d | %s | %s | %s |' % (
        s['id'], repr(a['status']), repr(b['status']), a['result'], b['result'], a['badges'], b['badges'],
        a['n'], b['n'], ','.join(map(str, a['pos'])) or '-', ','.join(map(str, b['pos'])) or '-', v))
print('\nSAME %d, DIFF %d, NOT SENT %d' % (same, diff, notsent))
