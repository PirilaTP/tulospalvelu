# Compare a ViestiWin HTML/text results report with expected_midnight.json
# usage: python check_midnight.py report.html
import json, re, html, sys
exp = {c['id']: c for c in json.load(open('expected_midnight.json'))['cases']}
t = html.unescape(' '.join(re.sub(r'<[^>]+>', ' ', open(sys.argv[1], encoding='latin-1').read()).split()))
mm = lambda x: int(x.split(':')[0]) * 60 + int(x.split(':')[1])
ok = bad = 0
seen = set()   # the report lists every card twice (leg list, then team totals): use the first
for m in re.finditer(r'Kortti ([CR]\d\d|T\d)\s+\w\s+(\d+:\d\d)\s+((?:\d+: \d+:\d\d\s*)+)', t):
    cid, tls, sp = m.groups()
    cid = 'C01' if cid == 'T1' else 'C' + cid[1:] if cid[0] == 'R' else cid   # report labels cards R02.. / T1
    if cid not in exp or cid in seen:
        continue
    seen.add(cid)
    got = [(int(c), mm(x)) for c, x in re.findall(r'(\d+): (\d+:\d\d)', sp)]
    want = [tuple(x) for x in exp[cid]['control_splits_s']]
    d = sorted({g[1] - w[1] for g, w in zip(got, want) if g[0] == w[0]})
    print(cid, 'splits shown vs exact (whole seconds):', d or 'no common controls', '(0 = exact)')
    ok += d == [0]; bad += d != [0]
print('exact:', ok, ' not exact:', bad)
