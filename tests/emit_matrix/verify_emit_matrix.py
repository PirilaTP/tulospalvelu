#!/usr/bin/env python3
"""Verify the emit test matrix after the GUI run and write the result table.

Usage: python verify_emit_matrix.py <competition folder> [ui_log.txt] [--only=D13,D22,...]

Reads <folder>/matrix.json (made by gen_emit_matrix.py), the program's final KILP.DAT and EMIT1.DAT
and, if given, a UI log with one line per scenario ("D03: ..."). Writes RESULTS_MATRIX.md and
results_matrix.csv into the folder and prints the table.

What is checked for every scenario (except the trailing record T1):
  status    competitor status in KILP.DAT: 'T' = approved, 'I' = not approved (expected 'A' / 'U').
  controls  the course positions found in the final emit record of the competitor (the merged copy
            after a second card, else card 1) against the expected positions.
  splits    for every control found: the corrected time of day (card time + card clock offset taken
            from the record's read time and its reader row) against the true time used by the
            generator (tolerance 2 s, the cards carry a 0/1 s jitter) and the leg time between
            consecutive found controls against the true leg time.
  result    competitor result time in KILP.DAT against the true time from the start to the last
            control punch (the finish control, position 10, gives the finish time) - only when the
            competitor is approved.
  badge2    Badge2 in KILP.DAT: the registered one is kept, a not registered card 2 is attached
            after the "Tallenna kilpailijan valinta" step (only when it was saved).
Verdict: PASS (all checks as expected), FAIL (a check differs from a sure expectation), OBSERVE (a
differing check in a scenario marked uncertain or a scenario that is an observation only).
"""
import csv
import json
import os
import struct
import sys

args = [a for a in sys.argv[1:] if not a.startswith('--only=')]
ONLY = [a[7:].split(',') for a in sys.argv[1:] if a.startswith('--only=')]
ROOT = os.path.abspath(args[0])
LOG = args[1] if len(args) > 1 else os.path.join(ROOT, 'ui_log.txt')
RECL, PV0 = 1352, 360
TOL = 2
OBSERVE_ONLY = {'D01', 'D02'}      # card 2 after an approved card 1: no expectation about card 2

m = json.load(open(os.path.join(ROOT, 'matrix.json')))
COURSE = m['course']
NC = m['nc']
S = [s for s in m['scenarios'] if s['id'] != 'T1' and (not ONLY or s['id'] in ONLY[0])]

kil = open(os.path.join(ROOT, 'KILP.DAT'), 'rb').read()
emd = open(os.path.join(ROOT, 'EMIT1.DAT'), 'rb').read()
EMIT = []
for i in range(len(emd) // 188):
    b = emd[i * 188:(i + 1) * 188]
    pkg, badge, _x, _y, maali, T = struct.unpack('<IiHhii', b[:20])
    codes = list(b[20:70])
    tm = struct.unpack('<50H', b[70:170])
    bib = struct.unpack('<5h', b[170:180])[3]
    punches = [(codes[j], tm[j]) for j in range(1, 50) if codes[j]]
    EMIT.append(dict(i=i, badge=badge, T=T, maali=maali, bib=bib, punches=punches))

ui = {}
if os.path.exists(LOG):
    for ln in open(LOG, encoding='utf-8', errors='replace'):
        ln = ln.strip()
        if len(ln) > 4 and ln[3] == ':' and ln[:3].isalnum():
            ui.setdefault(ln[:3], []).append(ln[4:].strip())


def kilp(s):
    b = kil[s['rec'] * RECL:(s['rec'] + 1) * RECL]
    return dict(status=b[PV0 + 128:PV0 + 130].decode('utf-16le'),
                badge=struct.unpack('<ii', b[PV0 + 68:PV0 + 76]),
                start=struct.unpack('<i', b[PV0 + 152:PV0 + 156])[0] // 1000,
                result=struct.unpack('<i', b[PV0 + 160:PV0 + 164])[0] // 1000)


def final_record(s):
    """Last emit record of the competitor with Badge1 (merged copy after a second card)."""
    c = [r for r in EMIT if r['bib'] == s['bib'] and r['badge'] == s['b1']]
    return c[-1] if c else None


def analyse(rec):
    """-> (found positions list in file order, extras, abs time by position)"""
    reader = [t for c, t in rec['punches'] if c == 250]
    L = reader[-1] if reader else 0
    base = rec['T'] // 10 - L                    # day time = card time + base
    pos, extra, abs_t = [], [], {}
    for c, t in rec['punches']:
        if c == 250:
            continue
        if c in COURSE:
            p = COURSE.index(c) + 1
            pos.append(p)
            abs_t.setdefault(p, t + base)
        else:
            extra.append(c)
    return pos, extra, abs_t


FINDINGS = {
    # id: (finding tag)
    'D13': 'F1', 'D14': 'F1', 'D15': 'F1', 'D16': 'F1', 'D19': 'F1', 'D20': 'F1', 'D27': 'F1', 'D28': 'F1',
    'D22': 'F2', 'D01': 'F3', 'D02': 'F3', 'D18': 'F4',
}
FINDING_TEXT = [
    ('F1', 'Second card fills only the LAST missing control when two or more are missing (D13, D14, D27, D28), '
           'and nothing when the last gap is not on card 2 (D15, D16), or from a blank card 1 only the finish control '
           '(D19, D20). Cause: emitmerge_taydenna accepts an insertion only if tarkista_oik()\'s "correct controls" '
           'count rises; that count only counts the unbroken chain at the END of the course, so an earlier gap '
           'never raises it, and the loop runs once in ascending order. The merge function itself completes these '
           'cards (tested with the real header and a prefix counter).'),
    ('F2', 'Second card supplies the finish control (D22): competitor becomes approved (T) but the result time is 0. '
           'The finish time is determined only when card 1 is processed (e_maali); the merge does not set it. '
           'Same state as N05 (finish punch missing, "maaliaikaa ei pystytty maaraamaan") but with status T.'),
    ('F3', 'A second card read after an already approved result is not merged: it is read onto a vacant place '
           '(D01, D02), the Emit-muutokset form opens by itself, and in D01 the registered Badge2 and the emit '
           'record of the card were changed to badge+1000000 (1980010).'),
    ('F4', 'Card 1 with controls 4 and 5 swapped plus a correct card 2 (D18) ends approved: the merged record holds '
           'control 5 twice (once in the wrong place). Observation only.'),
]

rows = []
for s in S:
    k = kilp(s)
    rec = final_record(s)
    r = dict(id=s['id'], grp=s['grp'], kind='double' if s['c2'] else 'single', desc=s['desc'],
             exp=s['exp'], obs=k['status'], answer=s['answer'] or '-', c2reg=('-' if not s['c2'] else
             ('registered' if s['c2']['reg'] == 'reg' else 'same badge' if s['c2']['reg'] == 'same'
              else 'not registered')))
    notes = []
    # status ------------------------------------------------------------------------------------
    obs_ok = k['status'] == 'T'
    r['status_ok'] = (s['exp'] == 'A') == obs_ok
    # controls and splits -----------------------------------------------------------------------
    r['exp_pos'] = ','.join(map(str, s['exp_pos'])) or '-'
    if rec is None:
        r['obs_pos'] = 'no record'
        r['pos_ok'] = False
        r['splits_ok'] = False
        r['splits_n'] = 0
    else:
        pos, extra, abs_t = analyse(rec)
        r['obs_pos'] = ','.join(map(str, sorted(set(pos)))) or '-'
        if extra:
            r['obs_pos'] += ' +extra' + ','.join(map(str, extra))
        want = sorted(s['exp_pos'])
        r['pos_ok'] = sorted(set(pos)) == want and len(pos) == len(set(pos))
        bad = []
        n = 0
        prev = None
        for p in sorted(set(pos)):
            true_t = s['ab'][p - 1]
            if s['kind'] == 'swap45' and p in (4, 5):      # codes swapped on card 1, times are not
                true_t = s['ab'][4 if p == 4 else 3]
            d = abs_t[p] - true_t
            n += 1
            if abs(d) > TOL:
                bad.append('c%d%+ds' % (p, d))
            if prev is not None and p == prev + 1:
                leg_o = abs_t[p] - abs_t[prev]
                tt = list(s['ab'])
                if s['kind'] == 'swap45':
                    tt[3], tt[4] = tt[4], tt[3]
                leg_t = tt[p - 1] - tt[prev - 1]
                if abs(leg_o - leg_t) > TOL * 2:
                    bad.append('leg%d-%d%+ds' % (prev, p, leg_o - leg_t))
            prev = p
        r['splits_n'] = n
        r['splits_ok'] = not bad
        if bad:
            notes.append('split errors: ' + ' '.join(bad))
    # result time -------------------------------------------------------------------------------
    true_res = s['ab'][NC - 1] - s['start']
    if obs_ok:
        r['result'] = '%d (true %d)' % (k['result'], true_res)
        r['result_ok'] = abs(k['result'] - true_res) <= TOL
    else:
        r['result'] = '%d' % k['result'] if k['result'] else '-'
        r['result_ok'] = True
    # badge2 ------------------------------------------------------------------------------------
    b2 = k['badge'][1]
    if s['c2'] and s['c2']['reg'] == 'unreg':
        r['badge2'] = str(b2) if b2 else 'not attached'
    elif s['c2'] and s['c2']['reg'] == 'reg':
        r['badge2'] = str(b2)
        r['badge2_ok'] = b2 == s['b2reg']
    else:
        r['badge2'] = str(b2) if b2 else '-'
    r['badge2_ok'] = r.get('badge2_ok', True)
    # verdict -----------------------------------------------------------------------------------
    allok = r['status_ok'] and r['pos_ok'] and r['splits_ok'] and r['result_ok'] and r['badge2_ok']
    if s['id'] in OBSERVE_ONLY:
        r['verdict'] = 'OBSERVE'
    elif allok:
        r['verdict'] = 'PASS'
    else:
        r['verdict'] = 'OBSERVE' if not s['sure'] else 'FAIL'
    r['finding'] = FINDINGS.get(s['id'], '')
    r['notes'] = '; '.join(notes)
    r['ui'] = ' | '.join(ui.get(s['id'], []))
    rows.append(r)

# ---- output -----------------------------------------------------------------------------------
def yn(v):
    return 'ok' if v else 'DIFF'


cols = ['id', 'kind', 'c2reg', 'answer', 'exp', 'obs', 'status_ok', 'exp_pos', 'obs_pos', 'pos_ok',
        'splits_n', 'splits_ok', 'result', 'result_ok', 'badge2', 'verdict', 'finding', 'notes', 'ui', 'desc']
with open(os.path.join(ROOT, 'results_matrix.csv'), 'w', newline='', encoding='utf-8') as f:
    w = csv.writer(f)
    w.writerow(cols)
    for r in rows:
        w.writerow([r.get(c, '') for c in cols])

cnt = {}
for r in rows:
    cnt[r['verdict']] = cnt.get(r['verdict'], 0) + 1
lines = ['# Emit test matrix - results', '',
         'Run: HkKisaWin (build of the PR #95 branch), COMAUTORAP not set, KAKSITUNN on, class H75 (10 controls, '
         'position 10 = finish control). Scenarios were run from the UI one at a time (emit file import).',
         'Summary: ' + ', '.join('%s %d' % (k, v) for k, v in sorted(cnt.items())) + ' of %d scenarios.' % len(rows), '',
         'Status: T = approved, I = not approved. exp A = expected approved, U = expected not approved.',
         'Splits: every found control checked against its true time of day (+-%d s) and the legs between '
         'consecutive found controls; n = number of controls checked.' % TOL, '',
         '| Id | Cards | Card 2 | Answer | Exp | Obs | Controls expected | Controls found | Splits (n) | Result time s | Badge2 | Verdict | Finding | Notes / UI observation |',
         '|---|---|---|---|---|---|---|---|---|---|---|---|---|---|']
for r in rows:
    ob = (r['notes'] + ' ' if r['notes'] else '') + (r['ui'][:160] if r['ui'] else '')
    lines.append('| %s | %s | %s | %s | %s | %s %s | %s | %s %s | %s (%d) | %s | %s | %s | %s | %s |' % (
        r['id'], r['kind'], r['c2reg'], r['answer'], r['exp'], r['obs'], yn(r['status_ok']), r['exp_pos'],
        r['obs_pos'], yn(r['pos_ok']), yn(r['splits_ok']), r['splits_n'], r['result'], r['badge2'],
        r['verdict'], r['finding'], ob.replace('|', '/')))
lines += ['', '## Findings', '']
for tag, txt in FINDING_TEXT:
    ids = ', '.join(i for i, f in FINDINGS.items() if f == tag)
    lines.append('* **%s** (%s): %s' % (tag, ids, txt))
lines += ['', 'Other UI observations (not about the verdict): a card with a missing finish control gives the error '
          '"Kortin NNN maaliaikaa ei pystytty maaraamaan" before the question (N05, N08, N09, D19, D20, D22); an unregistered '
          'card 2 always opens the Emit-muutokset form where the choice must be saved ("Tallenna kilpailijan valinta") and '
          'is then attached as Badge2 even when it adds nothing (D09, D16, D20, D29); the same badge read twice gives '
          '"Sama kortti luettu jo - ei kaytetty" and the question again (D11); closing the import form with no file '
          'loaded gives an access violation in BORUNDMM.DLL (found while testing, not part of the matrix).']
open(os.path.join(ROOT, 'RESULTS_MATRIX.md'), 'w', encoding='utf-8').write('\n'.join(lines) + '\n')
print('\n'.join(lines))
