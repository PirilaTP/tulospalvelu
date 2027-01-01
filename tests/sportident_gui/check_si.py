#!/usr/bin/env python3
"""Check the result of the SportIdent GUI import test.

Usage: python check_si.py <competition folder> [ctrl]

Run it after the program has been closed (KILP.DAT is written at exit). Reads KILP.DAT and EMIT1.DAT
of the folder and the expectations made by gen_si.py: status must be T (approved) and the result
time must match within 2 s. In "ctrl" mode (plain Emit records) a difference is expected for S2.
"""
import json
import os
import struct
import sys

ROOT = os.path.abspath(sys.argv[1])
name = 'si_ctrl' if len(sys.argv) > 2 and sys.argv[2] == 'ctrl' else 'si_only'
RECL, PV0 = 1352, 360       # KILP.DAT record length and the offset of the stage data

exp = json.load(open(os.path.join(ROOT, name + '_expect.json')))
kil = open(os.path.join(ROOT, 'KILP.DAT'), 'rb').read()
bad = 0
for e in exp:
    b = kil[e['rec'] * RECL:(e['rec'] + 1) * RECL]
    st = b[PV0 + 128:PV0 + 130].decode('utf-16le')
    res = struct.unpack('<i', b[PV0 + 160:PV0 + 164])[0] // 1000
    ok = st == 'T' and abs(res - e['result']) <= 2
    bad += 0 if ok else 1
    print(e['id'], e['bib'], 'status', st, 'result', res, 'expected', e['result'], 'OK' if ok else 'DIFF')
emd = open(os.path.join(ROOT, 'EMIT1.DAT'), 'rb').read()
print('emit records', len(emd) // 188)
sys.exit(1 if bad and name == 'si_only' else 0)
