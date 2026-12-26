## Review of #126 (head `2cb970d9`)

**Not ready to merge:** the proxy end-to-end test fails in CI, and the earlier phases are still open.

### CI failure: "Proxy package"

The other jobs that ran passed (the GUI job is skipped for fork PRs). The failure has two causes, both in `proxy/tools/e2e.py`:

1. **The check depends on the time zone (line 1452).** It expects `lähtö 10:12`, but the runner is on UTC, so the page shows `lähtö 08:12:00 AM`.
2. **The summary then crashes (line 1178).** When the pattern doesn't match, `re.search` returns `None`, which is appended to `results`. `sum(results)` raises `TypeError: unsupported operand type(s) for +: 'int' and 'NoneType'`.

The check came in with `2a1124b5`. The job passed at `d14abbb7` and has failed at `2a1124b5` and `2cb970d9`.

Suggested fix:

- In `check()`, use `results.append(bool(ok))`.
- In `proxy/app/dns/app.js` (`startClock`), show the clock time from the API's ISO string instead of converting it to the browser's time zone. The API already sends local time with its offset (V-API-5), so this makes the test independent of the runner and shows competition time on a phone set to another time zone.

### Findings

1. **The penalty lap counter is not stored** (`cbHk/UnitSakkoKierr.cpp:107`, `:140`, `:233`). The H-183 fix counts skied laps in `asakot[LSAKKO]`, the 7th element. The record field `ampsakot` holds only 6 (`Hk/HkDat.cpp:71`).
   - The count is kept in memory while the program runs.
   - It returns to 0 after a restart, so all penalty laps show as open again.
   - Other workstations never receive it.

   The access violation itself looks fixed. The field size is older than this PR, but the fix now relies on the counter. Please either store it or record the limitation in H-183.
2. **The description is out of date.** It doesn't mention the last five commits: the shooting penalties app, the start and card change apps, internet sharing through a tunnel, and H-183.
3. **Merge order.** #113, #114, #116 and #118 are still open, and this branch contains them.

### Checked, no defects found

- The write functions of the individual competition (`Hk/HkRest.cpp`), and the relay's main write function and penalty entry (`Juk/VRest.cpp`).
- The new web apps insert no data as raw HTML.
- The configuration rejects anonymous access to the `entry` role.
- The documented tunnel setup exposes only the start app and the paths it needs.

### Scope of this review

Only selected parts of phase 5 were read. Phases 1–4, most of the REST server code and the unit tests were not reviewed. Nothing was built, and the register check scripts were not run. The two test faults were reproduced in small snippets; the full end-to-end test was not run.
