#!/usr/bin/env python3
"""Emit test matrix: normal (single card) and double (two cards) reading, approved and unapproved.

Usage: python gen_emit_matrix.py <clean KILP.DAT> <competition folder>

The competition folder must contain radat1.xml with the ORIGINAL H75 course (10 controls, no butterfly)
and KilpSrj.xml. The script
  * picks 39 competitors of class H75 that have a start time and no badge (competitors without a
    start time are not recognised by badge in the GUI),
  * gives each a Badge (and, where wanted, a registered Badge2),
  * writes <folder>/KILP.DAT (patched), <folder>/emit_matrix.dat (188-byte emit records, scenario
    after scenario, card 1 then card 2), <folder>/matrix.json (scenario table, expectations and the
    true punch times used by verify_emit_matrix.py) and <folder>/SCENARIOS_MATRIX.md.

Record layout: see ../butterfly/gen_butterfly.py and TPsource/V52/Hk/HkDef.h (emittp). Times: em.time
and em.maali are 1/10 s of the day, the control times are whole seconds of the card's own clock.
"""
import json
import os
import random
import re
import struct
import sys

SRC = os.path.abspath(sys.argv[1])
ROOT = os.path.abspath(sys.argv[2])
RECL, NPV, PVSZ, PV0 = 1352, 4, 248, 360
CLASS = 26                       # H75
MAXN = 50
READER = 250
PKG = 30000000
EXTRA = 99
CONTROL_CODES = (77, 151, 170, 155, 146, 84, 80, 56, 100, 444)
OTHER_CODES = (600, 601, 602)    # controls of another course


def load_units():
    r = open(os.path.join(ROOT, 'radat1.xml'), encoding='utf-8-sig').read()
    cm = {}
    for m in re.finditer(r'<Control>(.*?)</Control>', r, re.S):
        t = m.group(1)
        c = int(re.search(r'<ControlCode>(\d+)', t).group(1))
        cm[c] = [int(x) for x in re.findall(r'<UnitCode>(\d+)', t)]
    return cm


UNITS = load_units()
COURSE = [UNITS[c][0] for c in CONTROL_CODES]
OTHER = [UNITS[c][0] for c in OTHER_CODES]
NC = len(COURSE)
ALL = list(range(1, NC + 1))
assert len(set(COURSE)) == NC and EXTRA not in COURSE and not set(COURSE) & set(OTHER)

S = []


def sc(sid, grp, desc, c1, c2=None, exp='A', exp_pos=None, answer=None, kind='', sure=True):
    """c1: punched positions on card 1 (punch order). kind: '' | swap45 | extra | other | blank.
    c2: None or dict(pos, D, gap, reg, other, same). exp: 'A' approved, 'U' not approved after the
    scenario. exp_pos: positions expected in the final emit record (default: computed).
    answer: what the tester answers to the second-card question: 'ei' / 'kylla' / None (no question)."""
    S.append(dict(id=sid, grp=grp, desc=desc, c1=list(c1), c2=c2, exp=exp, exp_pos=exp_pos,
                  answer=answer, kind=kind, sure=sure))


def c2(pos, D=4000, gap=60, reg='reg', other=False, wrong=False):
    return dict(pos=list(pos), D=D, gap=gap, reg=reg, other=other, wrong=wrong)


def without(*miss):
    return [p for p in ALL if p not in miss]


# ---- normal reading: one card ------------------------------------------------------------------
sc('N01', 'N', 'Approved: complete card', ALL, exp='A')
sc('N02', 'N', 'Approved: complete card plus an extra non-course punch', ALL, exp='A', kind='extra')
sc('N03', 'N', 'Unapproved: control 5 missing, second card declined', without(5), exp='U', answer='ei')
sc('N04', 'N', 'Unapproved: first control missing, second card declined', without(1), exp='U', answer='ei')
sc('N05', 'N', 'Unapproved: last control missing, second card declined', without(10), exp='U', answer='ei')
sc('N06', 'N', 'Unapproved: controls 3, 7 and 9 missing, second card declined', without(3, 7, 9), exp='U', answer='ei')
sc('N07', 'N', 'Unapproved: controls 4 and 5 punched in the wrong order', ALL, exp='U', kind='swap45',
   exp_pos=[1, 2, 3, 5, 4, 6, 7, 8, 9, 10], answer='ei')
sc('N08', 'N', 'Unapproved: blank card (no punches)', [], exp='U', kind='blank', answer='ei')
sc('N09', 'N', 'Unapproved: punches of another course only', [], exp='U', kind='other', exp_pos=[], answer='ei')

# ---- double reading: card 1 approved --------------------------------------------------------------
sc('D01', 'DA', 'Card 1 approved, then a complete card 2 (Badge2 registered)', ALL, c2(ALL), exp='A')
sc('D02', 'DA', 'Card 1 approved, then a blank card 2 (not registered)', ALL, c2([], reg='unreg'), exp='A')

# ---- double reading: card 1 has control 5 missing ----------------------------------------------
m5 = without(5)
sc('D03', 'D1', 'Card 2 complete, Badge2 registered', m5, c2(ALL), 'A', answer='kylla')
sc('D04', 'D1', 'Card 2 complete, card 2 badge not registered', m5, c2(ALL, reg='unreg'), 'A', answer='kylla')
sc('D05', 'D1', 'Card 2 has only the missing control', m5, c2([5]), 'A', answer='kylla')
sc('D06', 'D1', 'Card 2 = missing control and both neighbours, not registered', m5, c2([4, 5, 6], reg='unreg'),
   'A', answer='kylla')
sc('D07', 'D1', 'Card 2 = missing control and the next one', m5, c2([5, 6]), 'A', answer='kylla')
sc('D08', 'D1', 'Card 2 has neighbours only (3,4,6), not the missing control', m5, c2([3, 4, 6]), 'U',
   answer='kylla')
sc('D09', 'D1', 'Card 2 blank, not registered', m5, c2([], reg='unreg'), 'U', answer='kylla')
sc('D10', 'D1', 'Card 2 has controls of another course only', m5, c2([], other=True), 'U', answer='kylla')
sc('D11', 'D1', 'Card 1 read a second time (same badge, same content)', m5,
   c2(m5, D=0, gap=30, reg='same'), 'U', answer='kylla')
sc('D12', 'D1', 'Card 2 punched 4,6,5 (5 after 6: wrong order)', m5, c2([4, 6, 5], wrong=True), 'U',
   exp_pos=m5, answer='kylla', sure=False)

# ---- double reading: several controls missing ------------------------------------------------------
m379 = without(3, 7, 9)
sc('D13', 'D3', 'Controls 3,7,9 missing, card 2 complete', m379, c2(ALL), 'A', answer='kylla')
sc('D14', 'D3', 'Controls 3,7,9 missing, card 2 has exactly those, not registered', m379,
   c2([3, 7, 9], reg='unreg'), 'A', answer='kylla')
sc('D15', 'D3', 'Controls 3,7,9 missing, card 2 has 3 and 7 only', m379, c2([3, 7]), 'U', answer='kylla')
sc('D16', 'D3', 'Controls 3,7,9 missing, card 2 has 3 only, not registered', m379, c2([3], reg='unreg'), 'U',
   answer='kylla')
sc('D17', 'D3', 'Controls 3,7,9 missing, card 2 has 1,2 only (nothing useful)', m379, c2([1, 2]), 'U',
   answer='kylla')
sc('D18', 'DO', 'Card 1 has 4 and 5 swapped, card 2 complete and in order', ALL, c2(ALL), 'U',
   kind='swap45', exp_pos=[1, 2, 3, 5, 4, 6, 7, 8, 9, 10], answer='kylla', sure=False)
sc('D19', 'DB', 'Card 1 blank, card 2 complete', [], c2(ALL), 'A', kind='blank', answer='kylla', sure=False)
sc('D20', 'DB', 'Card 1 blank, card 2 has 1..5 only, not registered', [], c2([1, 2, 3, 4, 5], reg='unreg'),
   'U', kind='blank', answer='kylla', sure=False)
sc('D21', 'D1', 'First control missing, card 2 complete', without(1), c2(ALL), 'A', answer='kylla')
sc('D22', 'D1', 'Last control missing, card 2 complete, not registered', without(10), c2(ALL, reg='unreg'), 'A',
   answer='kylla')

# ---- clock variants (card 2 clock D seconds ahead of card 1, read gap seconds later) ----------------
sc('D23', 'DC', 'Control 5 missing, card 2 = 4,5,6, equal clocks (D=0)', m5, c2([4, 5, 6], D=0), 'A',
   answer='kylla')
sc('D24', 'DC', 'Same, card 2 clock 20000 s ahead', m5, c2([4, 5, 6], D=20000, reg='unreg'), 'A',
   answer='kylla')
sc('D25', 'DC', 'Same, card 2 clock 500 s behind', m5, c2([4, 5, 6], D=-500), 'A', answer='kylla')
sc('D26', 'DC', 'Same, card 2 read 30 min after card 1', m5, c2([4, 5, 6], gap=1800, reg='unreg'), 'A',
   answer='kylla')
sc('D27', 'D3', 'Controls 2,5,8 missing, card 2 complete', without(2, 5, 8), c2(ALL), 'A', answer='kylla')

# ---- both cards unapproved ------------------------------------------------------------------------
sc('D28', 'DX', 'Card 1 misses 3,7; card 2 misses 1,5 (together complete)', without(3, 7),
   c2(without(1, 5)), 'A', answer='kylla')
sc('D29', 'DX', 'Card 1 misses 3; card 2 misses 3 too (nothing new)', without(3), c2(without(3), reg='unreg'),
   'U', answer='kylla')

sc('T1', 'Z', 'Trailing record: stays unprocessed (the reader thread needs one record after a card)',
   ALL, exp='A')

# ---- competitors ------------------------------------------------------------------------------------
raw = bytearray(open(SRC, 'rb').read())
n = len(raw) // RECL
used = set()
cands = []
for r in range(1, n):
    b = raw[r * RECL:(r + 1) * RECL]
    for p in range(NPV):
        o = PV0 + p * PVSZ + 68
        for v in struct.unpack('<ii', b[o:o + 8]):
            used.add(v)
    if struct.unpack('<h', b[:2])[0] != 0 or struct.unpack('<h', b[348:350])[0] != CLASS:
        continue
    sn = b[48:98].decode('utf-16le').split('\0')[0]
    en = b[98:148].decode('utf-16le').split('\0')[0]
    if sn == 'vac' or en.isdigit() or not sn:
        continue
    start = struct.unpack('<i', b[PV0 + 152:PV0 + 156])[0] // 1000
    if start <= 0 or struct.unpack('<ii', b[PV0 + 68:PV0 + 76]) != (0, 0):
        continue
    bib = struct.unpack('<H', b[PV0 + 66:PV0 + 68])[0]
    cands.append((bib, r, sn, en, start))
cands.sort()
assert len(cands) >= len(S), (len(cands), len(S))

for i, s in enumerate(S):
    bib, r, sn, en, start = cands[i]
    s.update(rec=r, name=sn + ' ' + en, bib=bib, start=start)
    s['b1'] = 970001 + i
    reg = s['c2']['reg'] if s['c2'] else None
    s['b2'] = {'reg': 980001 + i, 'unreg': 990001 + i, 'same': s['b1'], None: 0}[reg]
    s['b2reg'] = 980001 + i if reg == 'reg' else 0
    assert not {s['b1'], s['b2'], s['b2reg']} & used - {0}
    s['has2'] = s['c2'] is not None

for s in S:
    base = s['rec'] * RECL
    for p in range(NPV):
        o = base + PV0 + p * PVSZ + 68
        struct.pack_into('<ii', raw, o, s['b1'], s['b2reg'])
open(os.path.join(ROOT, 'KILP.DAT'), 'wb').write(raw)


def make_record(badge, T, maali, punches, L, clock_base):
    code = [0] * MAXN
    tm = [0] * MAXN
    rows = sorted(((c, a - clock_base) for c, a in punches), key=lambda x: x[1])
    k = 1
    for c, t in rows:
        code[k] = c
        tm[k] = max(1, min(65535, int(t)))
        k += 1
    code[k] = READER
    tm[k] = max(1, min(65535, int(L)))
    return struct.pack('<IiHhii', PKG, badge, 0, 0, maali, T) + bytes(code) + \
        struct.pack('<50H', *tm) + struct.pack('<5h', 0, 0, 0, 0, 0) + struct.pack('<ii', badge, T + 12)


def build(i, s):
    rng = random.Random(7000 + i)
    t = s['start']
    ab = []                                     # true time of day (s) at each course position
    for _ in COURSE:
        t += rng.randint(150, 420)
        ab.append(t)
    fin = t + rng.randint(60, 200)
    base1 = s['start'] - 60 - (i % 7) * 13      # card 1 clock = day time - base1
    T1 = (fin + 240 + (i * 37) % 500) * 10
    maali = fin * 10
    jit1 = 1 if i % 3 == 0 else 0
    pun1 = []
    if s['kind'] == 'other':
        pun1 = [(OTHER[k], ab[2 + k] + 3) for k in range(3)]
    elif s['kind'] != 'blank':
        pun1 = [(COURSE[p - 1], ab[p - 1] + jit1) for p in s['c1']]
    if s['kind'] == 'swap45':
        pun1 = [(COURSE[4] if c == COURSE[3] else COURSE[3] if c == COURSE[4] else c, a) for c, a in pun1]
    if s['kind'] == 'extra':
        pun1.append((EXTRA, (ab[2] + ab[3]) // 2))
    rec1 = make_record(s['b1'], T1, maali, pun1, T1 // 10 - base1, base1)
    rec2 = None
    if s['c2']:
        c = s['c2']
        base2 = base1 - c['D']
        T2 = T1 + 10 * c['gap']
        if c['other']:
            pun2 = [(OTHER[k], ab[2 + k] + 3) for k in range(3)]
        elif c['wrong']:
            pun2 = [(COURSE[3], ab[3] + 1), (COURSE[5], ab[5] + 1), (COURSE[4], ab[5] + 11)]
        else:
            pun2 = [(COURSE[p - 1], ab[p - 1] + (1 if (i + p) % 2 else 0)) for p in c['pos']]
        rec2 = make_record(s['b2'], T2, maali, pun2, T2 // 10 - base2, base2)
    s['ab'] = ab
    s['fin'] = fin
    s['maali'] = maali // 10
    s['base1'] = base1
    s['T1'] = T1 // 10
    return rec1, rec2


out = b''
for i, s in enumerate(S):
    r1, r2 = build(i, s)
    s['row1'] = len(out) // 188
    out += r1
    if r2:
        s['row2'] = len(out) // 188
        out += r2
open(os.path.join(ROOT, 'emit_matrix.dat'), 'wb').write(out)

# expectations -------------------------------------------------------------------------------------
for s in S:
    if s['exp_pos'] is None:
        pos = set(s['c1'])
        if s['kind'] == 'blank':
            pos = set()
        if s['c2'] and not s['c2']['other']:
            pos |= set(s['c2']['pos'])
        s['exp_pos'] = sorted(pos)
    s['course'] = COURSE

json.dump(dict(course=COURSE, nc=NC, recl=RECL, scenarios=S), open(os.path.join(ROOT, 'matrix.json'), 'w'),
          indent=1)

lines = ['# Emit test matrix (normal and double reading, approved and unapproved)', '',
         'Class H75, original course of %d controls, punch (unit) codes: %s.' % (NC, ' '.join(map(str, COURSE))),
         'Positions are course positions 1..%d. A reader row (250) is always on the card.' % NC,
         'Expected = what the code should do; Answer = the answer to the second-card question.', '',
         '| Id | Bib | Badge | Badge2 reg. | Card 2 badge | Card 1 | Card 2 | D (s) | Answer | Expected end state | Description |',
         '|---|---|---|---|---|---|---|---|---|---|---|']
for s in S:
    p1 = {'blank': 'blank', 'other': 'other course'}.get(s['kind']) or ','.join(map(str, s['c1']))
    if s['kind'] == 'swap45':
        p1 = '1,2,3,5,4,6,7,8,9,10'
    if s['kind'] == 'extra':
        p1 += ' +99'
    if s['c2']:
        c = s['c2']
        p2 = 'other course' if c['other'] else ('4,6,5' if c['wrong'] else (','.join(map(str, c['pos'])) or 'blank'))
        d = c['D']
    else:
        p2, d = '-', '-'
    lines.append('| %s | %d | %d | %s | %s | %s | %s | %s | %s | %s%s | %s |' % (
        s['id'], s['bib'], s['b1'], s['b2reg'] or 'no', s['b2'] or '-', p1, p2, d, s['answer'] or '-',
        'approved' if s['exp'] == 'A' else 'not approved', '' if s['sure'] else ' (uncertain)', s['desc']))
open(os.path.join(ROOT, 'SCENARIOS_MATRIX.md'), 'w', encoding='utf-8').write('\n'.join(lines) + '\n')
print('scenarios', len(S), 'records', len(out) // 188)
