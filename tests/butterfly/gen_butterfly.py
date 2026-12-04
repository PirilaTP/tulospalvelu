#!/usr/bin/env python3
"""Butterfly-course test data for the second badge (issue #95).

Usage: python gen_butterfly.py <competition folder>   (KILP.DAT and radat1.xml with the butterfly
course, see make_butterfly_course.py). Writes KILP.DAT, KILP_before.DAT, emit_butterfly.dat and
SCENARIOS_BUTTERFLY.md into that folder.

Course H75 in ../radat1.xml has been changed to a butterfly course: control 151 is visited
twice (positions 2 and 5):  77 151 170 155 151 146 84 80 56 100 444.

Reads ../KILP.DAT (clean scenario file), picks fresh H75 competitors, gives them badges and
writes ../KILP.DAT (patched, original kept as KILP_before.DAT), emit_butterfly.dat and
SCENARIOS_BUTTERFLY.md. Record layout and time handling as in ../emit_scenarios/emit_gen.py.
"""
import re, struct, random, os, shutil

import sys
HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(sys.argv[1]) if len(sys.argv) > 1 else os.path.join(HERE, "..")
KILP = os.path.join(ROOT, 'KILP.DAT')
RECL, NPV, PVSZ, PV0 = 1352, 4, 248, 360
CLASS = 26
MAXN = 50
READER = 250
PKG = 30000000


def load_units():
    r = open(os.path.join(ROOT, 'radat1.xml'), encoding='utf-8-sig').read()
    cm = {}
    for m in re.finditer(r'<Control>(.*?)</Control>', r, re.S):
        t = m.group(1)
        c = int(re.search(r'<ControlCode>(\d+)', t).group(1))
        cm[c] = [int(x) for x in re.findall(r'<UnitCode>(\d+)', t)]
    return cm


UNITS = load_units()
CODES = (77, 151, 170, 155, 151, 146, 84, 80, 56, 100, 444)
COURSE = [UNITS[c][0] for c in CODES]          # 11 punches, COURSE[1] == COURSE[4]
NC = len(COURSE)
ALL = list(range(1, NC + 1))
assert COURSE[1] == COURSE[4]

S = []


def sc(sid, desc, miss, pos2, D=4000, gap=60, expect='', reg='reg'):
    S.append(dict(id=sid, desc=desc, miss=list(miss), pos2=None if pos2 is None else list(pos2),
                  D=D, gap=gap, reg=reg, expect=expect))


sc('F0', 'Control: complete card, both visits of 151', [], None,
   expect='OK. No second-card question, no report.')
sc('F1', 'Second visit of 151 (pos 5) missing, card 2 complete', [5], ALL,
   expect='Merged OK, no report. (before the fix: stayed rejected, 151 counted as already present)')
sc('F2', 'First visit of 151 (pos 2) missing, card 2 complete', [2], ALL, reg='unreg',
   expect='Merged OK, no report. (before the fix: stayed rejected)')
sc('F3', 'Both visits of 151 (pos 2 and 5) missing, card 2 complete', [2, 5], ALL,
   expect='Merged OK, no report.')
sc('F4', 'Second visit (pos 5) missing, card 2 = 4,5,6 with clock 4000 s ahead', [5], [4, 5, 6], reg='unreg',
   expect='Merged OK, no report. Shift comes from 155 and 146.')
sc('F5', 'First visit (pos 2) missing, card 2 = 1,2,3', [2], [1, 2, 3],
   expect='Merged OK, no report. 151 on card 2 is far in time from card 1 visit at pos 5 -> a different visit.')
sc('F6', 'Second visit (pos 5) missing, card 2 has only pos 5 (a single 151 punch)', [5], [5], reg='unreg',
   expect='LIMIT: cannot be told from the first visit (no other anchor): probably rejected, ONE report after card 2.')
sc('F7', 'Control 155 (pos 4) missing, card 2 complete (151 twice on both cards)', [4], ALL,
   expect='Merged OK, no report. Regression: both 151 visits are matched one to one.')
sc('F8', 'Nothing to add: card 2 misses the same visit (pos 5)', [5], [1, 2, 3, 4, 6, 7, 8, 9, 10, 11],
   expect='Card 2 adds nothing: rejected, ONE report after card 2, and no extra copy record.')
sc('T1', 'Trailing record: stays unprocessed', [], None, expect='Never processed.')

raw = bytearray(open(KILP, 'rb').read())
shutil.copy(KILP, os.path.join(ROOT, 'KILP_before.DAT'))
n = len(raw) // RECL
cands = []
used = set()
for r in range(1, n):
    b = raw[r * RECL:(r + 1) * RECL]
    for p in range(NPV):
        o = PV0 + p * PVSZ + 68
        for v in struct.unpack('<ii', b[o:o + 8]):
            used.add(v)
    if struct.unpack('<h', b[:2])[0] != 0:
        continue
    if struct.unpack('<h', b[348:350])[0] != CLASS:
        continue
    sn = b[48:98].decode('utf-16le').split('\0')[0]
    en = b[98:148].decode('utf-16le').split('\0')[0]
    if sn == 'vac' or en.isdigit() or not sn:
        continue
    bib = struct.unpack('<H', b[PV0 + 66:PV0 + 68])[0]
    start = struct.unpack('<i', b[PV0 + 152:PV0 + 156])[0] // 1000
    cands.append((bib, r, sn, en, start))
cands.sort()
# skip the competitors that already have badges (the earlier scenario run)
# Bibs the program did not recognise by badge in the GUI test (competitor 3080: card read onto a vacant
# place although the badge is in KILP.DAT; cause not found). Skipped; other candidates may need adding.
SKIP_BIBS = {3080}
free = []
for bib, r, sn, en, start in cands:
    if bib in SKIP_BIBS or start <= 0:
        # start <= 0: the competitor has no start time. In the GUI test such competitors (3080, 3083)
        # were not recognised by badge (card read onto a vacant place); all competitors with a start
        # time were. Only competitors with a start time are used.
        continue
    b = raw[r * RECL:(r + 1) * RECL]
    o = PV0 + 68
    if struct.unpack('<ii', b[o:o + 8]) == (0, 0):
        free.append((bib, r, sn, en, start))
assert len(free) >= len(S), (len(free), len(S))

for i, s in enumerate(S):
    bib, r, sn, en, start = free[i]
    s.update(rec=r, name=sn + ' ' + en, bib=bib, start=start if start > 0 else 36000 + 60 * i)
    s['b1'] = 940001 + i
    s['b2'] = (950001 + i) if s['reg'] == 'reg' else (960001 + i)
    s['b2reg'] = (950001 + i) if s['reg'] == 'reg' else 0
    assert not {s['b1'], s['b2'], s['b2reg']} & used - {0}

for s in S:
    base = s['rec'] * RECL
    for p in range(NPV):
        o = base + PV0 + p * PVSZ + 68
        struct.pack_into('<ii', raw, o, s['b1'], s['b2reg'])
open(KILP, 'wb').write(raw)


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


def cards(i, s):
    rng = random.Random(5000 + i)
    t = s['start']
    ab = []
    for _ in COURSE:
        t += rng.randint(150, 420)
        ab.append(t)
    fin = t + rng.randint(60, 200)
    base1 = s['start'] - 60 - (i % 7) * 13
    T1 = (fin + 240 + (i * 37) % 500) * 10
    maali = fin * 10
    pun1 = [(COURSE[p - 1], ab[p - 1] + (1 if i % 3 == 0 else 0)) for p in ALL if p not in s['miss']]
    rec1 = make_record(s['b1'], T1, maali, pun1, T1 // 10 - base1, base1)
    rec2 = None
    if s['pos2'] is not None:
        base2 = base1 - s['D']
        T2 = T1 + 10 * s['gap']
        pun2 = [(COURSE[p - 1], ab[p - 1] + (1 if (i + p) % 2 else 0)) for p in s['pos2']]
        rec2 = make_record(s['b2'], T2, maali, pun2, T2 // 10 - base2, base2)
    return rec1, rec2


out = b''
for i, s in enumerate(S):
    r1, r2 = cards(i, s)
    out += r1 + (r2 or b'')
open(os.path.join(ROOT, 'emit_butterfly.dat'), 'wb').write(out)

lines = ['# Butterfly course test (issue #95, second badge merge)', '',
         'Class H75 course changed to a butterfly: control codes ' + ' '.join(map(str, CODES)) +
         ' (151 is visited twice, positions 2 and 5). Unit codes: ' + ' '.join(map(str, COURSE)) + '.',
         'Positions are course positions 1..%d. Reader row (250) is always there.' % NC,
         'Expectations are from reading the code and from the unit tests, not from running the program.', '',
         '| Id | Bib | Badge | Badge2 reg. | Card 2 badge | Card 1 positions | Card 2 positions | D (s) | Expected |',
         '|---|---|---|---|---|---|---|---|---|']
for s in S:
    p1 = ','.join(str(p) for p in ALL if p not in s['miss'])
    p2 = '-' if s['pos2'] is None else ','.join(map(str, s['pos2']))
    lines.append('| %s | %d | %d | %s | %s | %s | %s | %s | %s |' % (
        s['id'], s['bib'], s['b1'], s['b2reg'] or 'no', s['b2'] if s['pos2'] is not None else '-',
        p1, p2, s['D'] if s['pos2'] is not None else '-', s['expect']))
lines += ['', 'Use: start HkKisaWin.exe in this folder (L1.cfg: KAKSITUNN, COMAUTORAP=H), open the emit check form,',
          '"Lue tietoja tiedostosta", pick gen\\emit_butterfly.dat. Answer Kyllae to every second-card question.',
          'The last record (T1) stays unprocessed on purpose. Restore the clean competitor file with KILP_before.DAT.']
open(os.path.join(ROOT, 'SCENARIOS_BUTTERFLY.md'), 'w', encoding='utf-8').write('\n'.join(lines) + '\n')
print('records', len(out) // 188, 'competitors', len(S))
