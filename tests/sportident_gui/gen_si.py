#!/usr/bin/env python3
"""Make SportIdent-flagged emit records for the GUI import test (no reader needed).

Usage: python gen_si.py <competition folder> [ctrl]

The folder must hold matrix.json made by gen_emit_matrix.py (the emit test matrix of PR #95,
tests/emit_matrix): it gives the competitors, their start times and the true punch times.
The records get package 30000000 (EMITPKG_SPORTIDENT), so the program treats them as SportIdent
cards (ON_SPORTIDENT_EM). With the argument "ctrl" the package is 10000000 (plain Emit): the control
group that shows which results the SportIdent code changes.

Writes si_only.dat (or si_ctrl.dat) and si_expect.json (or si_ctrl_expect.json) into the folder.
Each scenario is one card of a competitor of the matrix, complete, with repeated punches:
  S1 (D13) control 5 twice in a row            expected: approved, result unchanged
  S2 (D14) finish control twice in a row       expected: approved, result from the FIRST finish punch
  S3 (D15) control 5 three times in a row      expected: approved, result unchanged
  S4 (D16) control 6 again 40 s later          expected: approved, result unchanged
A trailing record (the reader thread needs one record after a card) ends the file.
"""
import json
import os
import struct
import sys

ROOT = os.path.abspath(sys.argv[1])
CTRL = len(sys.argv) > 2 and sys.argv[2] == 'ctrl'
PKG = 10000000 if CTRL else 30000000
READER = 250

m = json.load(open(os.path.join(ROOT, 'matrix.json')))
S = {s['id']: s for s in m['scenarios']}
COURSE = m['course']


def make_record(badge, T, maali, punches, L, base):
    code = [0] * 50
    tm = [0] * 50
    rows = sorted(((c, a - base) for c, a in punches), key=lambda x: x[1])
    k = 1
    for c, t in rows:
        code[k] = c
        tm[k] = max(1, min(65535, int(t)))
        k += 1
    code[k] = READER
    tm[k] = max(1, min(65535, int(L)))
    return struct.pack('<IiHhii', PKG, badge, 0, 0, maali, T) + bytes(code) + struct.pack('<50H', *tm) + \
        struct.pack('<5h', 0, 0, 0, 0, 0) + struct.pack('<ii', badge, T + 12)


def card(sid, extra):
    s = S[sid]
    ab = s['ab']
    pun = [(COURSE[p], ab[p]) for p in range(10)]
    for pos, dt in extra:               # (0-based position, seconds after its first punch)
        pun.append((COURSE[pos], ab[pos] + dt))
    # matrix.json holds T1 and maali in seconds, the record in tenths of a second
    return make_record(s['b1'], s['T1'] * 10, s['maali'] * 10, pun, s['T1'] - s['base1'], s['base1']), s


SC = [('D13', [(4, 25)]),
      ('D14', [(9, 20)]),
      ('D15', [(4, 20), (4, 40)]),
      ('D16', [(5, 40)])]
out = b''
exp = []
for sid, ex in SC:
    r, s = card(sid, ex)
    out += r
    exp.append(dict(id=sid, rec=s['rec'], bib=s['bib'], b1=s['b1'], start=s['start'],
                    result=s['ab'][9] - s['start']))
# trailing record: the last record of the matrix file, stays unprocessed
dat = open(os.path.join(ROOT, 'emit_matrix.dat'), 'rb').read()
out += dat[67 * 188:68 * 188]
name = 'si_ctrl' if CTRL else 'si_only'
open(os.path.join(ROOT, name + '.dat'), 'wb').write(out)
json.dump(exp, open(os.path.join(ROOT, name + '_expect.json'), 'w'))
print(len(out) // 188, 'records', name + '.dat')
