# Compare the splits read from the ViestiWin SportIdent form with the exact expected values.
# usage: python check_form_values.py     (reads expected_midnight.json and shown_from_form.json)
import json
exp = {c['id']: c for c in json.load(open('expected_midnight.json'))['cases']}
shown = json.load(open('shown_from_form.json'))['shown']
ok = bad = 0
for cid, sh in shown.items():
    want = {c: s for c, s in exp[cid]['control_splits_s']}
    if cid == 'C06':   # the physical codes of positions 4 and 5 are swapped in this case
        want[104], want[105] = want[105], want[104]
    d = sorted({v - want[int(c)] for c, v in sh.items() if int(c) in want})
    print(cid, 'deltas (shown - exact):', d)
    ok += d == [0]; bad += d != [0]
print('exact', ok, 'not exact', bad)
