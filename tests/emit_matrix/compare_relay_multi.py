#!/usr/bin/env python3
"""Compare two linked ViestiWin stations after the legs 2+ relay test (gen_relay_multi.py).

Usage: python compare_relay_multi.py <reader folder> <peer folder> [relay_multi.json | relay_parallel.json]

For every team and every leg that was read: finish time of the leg on the reader and on the peer (ms after the
zero of the clock, -86400000 = none), the difference to the true finish time of the scenario (the punch time of
the last control; +-2 s), the badges, and whether the whole leg record
(status, times, ...) is equal on both stations. Verdict: SAME / DIFF; OK / BAD for the finish time.
Legs that were never started (the program should not give them a finish) are reported as 'no finish'.
"""
import json
import os
import struct
import sys

FR, FP = os.path.abspath(sys.argv[1]), os.path.abspath(sys.argv[2])
m = json.load(open(os.path.join(FR, sys.argv[3] if len(sys.argv) > 3 else 'relay_multi.json')))
RECL, BASE, LEGSZ = m['recl'], 138, 154
T0 = 12 * 3600


def load(folder):
    return open(os.path.join(folder, 'KILP.DAT'), 'rb').read()


def leg(kil, team, n):
    b = kil[team['rec'] * RECL:(team['rec'] + 1) * RECL]
    blk = b[BASE + (n - 1) * LEGSZ:BASE + n * LEGSZ]
    maali, rank = struct.unpack('<ih', blk[148:154])
    return maali, rank, struct.unpack('<ii', blk[101:109]), blk


kr, kp = load(FR), load(FP)
print('| Team | Leg | reader finish | peer finish | true finish | reader badges | peer badges | finish check | record |')
print('|---|---|---|---|---|---|---|---|---|')
bad = diff = 0
for tid, t in m['teams'].items():
    for n in sorted(map(int, t['legs'])):
        info = t['legs'][str(n)]
        mr, rr, br, blr = leg(kr, t, n)
        mp, rp, bp, blp = leg(kp, t, n)
        true = (info['ab'][-1] - T0) * 1000      # the course finishes on control 110
        declined = info['spec'][1] == 'declined'
        if mr == -86400000:
            chk = 'no finish' + (' (expected: declined)' if declined else '')
            ok = declined
        else:
            ok = abs(mr - true) <= 2500
            chk = ('OK' if ok else 'BAD') + ' (%+d ms)' % (mr - true)
        same = (blr == blp)
        if not ok:
            bad += 1
        if not same:
            diff += 1
        print('| %s | %d | %d | %d | %d | %d/%d | %d/%d | %s | %s |' % (
            tid, n, mr, mp, true, br[0], br[1], bp[0], bp[1], chk, 'SAME' if same else 'DIFF'))
print('\nfinish BAD %d, record DIFF %d' % (bad, diff))
