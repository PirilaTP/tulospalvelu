## Test results (emit test matrix)

A test kit in `tests/emit_matrix/` runs normal (single card) and double (second badge) reading on the same
competition, with approved and not approved results, from the HkKisaWin UI with `COMAUTORAP` not set.
38 scenarios were run one at a time through the emit file import (class H75, 10 controls, control 444 is the
finish). The verifier reads the final `KILP.DAT` and `EMIT1.DAT` and checks the status (T/I), the controls in
the final emit record, the corrected time of day of every control and the legs between them (+-2 s), the
result time and Badge2.

### First run (before the fixes): 26 pass, 7 fail, 5 observation only

Every control found had the correct time and leg time in all scenarios, including card 2 clocks 0 s,
+20000 s and -500 s from card 1. The failures were two defects in the second card merge:

* **F1** - with two or more controls missing only the last gap was filled (D13, D14, D27, D28), nothing was
  added when the last gap was not on card 2 (D15, D16), and a blank card 1 got only the finish control
  (D19, D20). The merge keeps a punch only if the number of correct controls rises, and `tarkista_oik` counts
  only the unbroken chain at the end of the course.
* **F2** - when the second card supplied the finish control (D22) the competitor became approved with result
  time 0, because the finish time was only set when card 1 was read.

Observations (not fixed here): a second card read after an already approved result is not merged but read onto
a vacant place and opens the Emit-muutokset form (D01, D02); card 1 with controls 4 and 5 swapped plus a correct
card 2 ends approved with control 5 stored twice (D18).

Won't fix (out of scope): card 2 read on another reader station is not merged.

Won't fix (out of scope): only one wait at a time (HK-029, HK-045, V-020). In a busy finish, an incomplete card of
competitor B read during the wait for A's second card is not asked about, and B stays not approved. Unchanged
since the first round.

### Fixes (556e14e)

* `emitmerge_jarjestetyt` (longest common subsequence of the course and the punches) in `emitmerge.h`; the Hk
  and Juk adapters use the larger of it and the `tarkista_oik` count. A punch in the wrong order does not raise
  it, so it is still rejected.
* `lue_toinen_badge` (Hk) sets the finish time from the merged record when the course finishes on a control and
  the competitor has none (as `e_maali`, without asking).
* Unit tests: several missing controls, partial fill, blank card 1, wrong order, and the old behaviour for
  comparison (198 checks pass).

### Rerun with the fixed build: 11 of 11 pass

D13, D14, D27, D28 complete and are approved; D15, D16 get the controls card 2 has; D19 completes (and the
finish time is set); D20 gets card 2's controls; D22 is approved with result time 2757 s (true value 2757 s);
D03 (one gap) still completes and D12 (wrong order) is still rejected.

### Two linked stations (UDP on 127.0.0.1)

Two HkKisaWin stations were linked with `YHTEYS1=UDP:...` and `LAHEMIT1` (A listens on 15951, B on 15952),
both with `KAKSITUNN` and the default duplicate filter. Cards were read on B and the files of the peer A were
compared (`tests/emit_matrix/compare_stations.py`).

* Single card (N01-N04): status, result time, badges, emit record and controls on A equal B.
* Second card (D03): the competitor record reached A (approved, same result, both badges), but the **merged emit
  record** (card 1 completed with card 2) did not: A had card 1 and card 2 only, so its emit data still lacked
  the missing control.
* **F3** - cause: the merged record has the badge and read time of card 1, so `addem` on the receiving station
  treats it as a duplicate (`estaemittoisto`, default on). The exception `emit_taydennys` compared it only with
  the competitor's latest emit record, which on A is card 2, so the exception did not apply. Confirmed by running
  D05 with the filter off (`SALLIEMITTOISTO`): the merged record then arrived.
* Fix (457da4d): an index of the position of the latest received record per competitor (and leg), card and read
  time (`std::map`, HK and relay); `emit_taydennys` uses it to find card 1. The record found is checked before
  use, so a stale entry is harmless. A first version scanned back 1000 records; it was replaced by the index
  because the cap was arbitrary.
* Rerun with the fixed build on A and the filter on: D07 (two controls on card 2) and D13 (three controls missing,
  card 2 complete) - the merged record arrived on A and `EMIT1.DAT` of A equals B for the competitor.

Not covered: D04 (unregistered card 2) and
the other D scenarios were not repeated on two stations; the competitor record of D07 and D13 on A was not
checked. Card 970005 (N05) made B repeat the "maalikarkea ei pystytty maarittamaan" error dialog after every OK
when all 68 rows were imported at once; it was not isolated whether this is a program fault or an effect of the
batch import. In the relay the same error was followed by the second-card question after OK, so it is probably
not a loop; it was not repeated on HK.

### Relay (ViestiWin), two linked stations

A relay kit was added (`gen_relay_matrix.py`, `compare_relay_stations.py`): 12 scenarios on leg 1 of 12 teams
(class PARN, course A of 10 controls, leg start 11:00:00), two ViestiWin stations linked as above, cards read on B
from the emit file import, files of the peer A compared afterwards.

* One card: complete, complete plus an extra punch, one control missing, first control missing, blank (R01-R05);
  two cards: card 2 completes, card 2 not registered (attached as Badge2 through Emit-muutokset), only the missing
  control, three controls missing, partial fill (3 and 7 only), card 1 blank (R06-R12).
* All 12 scenarios are equal on the reader and the peer: card 1, card 2, the merged emit record, the finish time of
  the leg, badges and controls. Controls in the final record equal the expected set in all 12. The merged record was
  sent with the position index fix; the relay was not run with the earlier build, so this is shown for the fixed
  build only.
* **F2 in the relay** - R12 (card 1 blank, card 2 complete) ended approved with no finish time and result 00.00.00,
  the same defect as F2 in HK, which had been fixed for HK only. Fix (f068f47): `lue_toinen_badge` in
  `Juk/VEmit.cpp` sets the finish time from the merged card when the course finishes on a control (`maalilaji` 4)
  and the leg has none, as `ProsEmitMaali` does for a first card.
* Rerun of R12 with the fix on two stations from clean data: finish time 11:57:48 on reader and peer (true punch
  time of control 10 is 11:57:47, card 2 clock jitter +1 s), leg approved, merged record on both.
* A blank card 1 gives the error "Maalikarkea ei pystytty maarittamaan" before the second-card question; OK leads to
  the question (not a loop). The relay program does not know the HK key `PAIVA=1` in `L1.cfg`.

Not covered in the relay: only R12 was rerun with the F2 build (R01-R11 were run with the build before it), leg 2 and
later legs, parallel legs, other classes, card clock variants, the wrong order case, an already approved first card.
Results: `tests/emit_matrix/results/RESULTS_RELAY_TWO_STATIONS.md`.

Tables: `tests/emit_matrix/results/RESULTS_MATRIX.md` (first run) and `RESULTS_AFTER_F1_F2.md` (rerun). Not covered: see the relay section above.

### Review fixes and the wait file (EMIT1.LSA / EMIT.LSA)

The review fixes (startup check, re-entry of the second-card dialog, Loppuun button over the wait panel, same card
read twice, foreign cards while waiting) were retested in the GUI on HkKisaWin and ViestiWin; see
`tests/emit_matrix/results/RESULTS_RETEST_REVIEW_FIXES.md`.

* **New file.** The wait for a second card (competitor, leg, start time) and the report held back for it (`AUTORAP=H`)
  are kept in a 24-byte file next to the emit file: `EMIT1.LSA` in HK, `EMIT.LSA` in the relay (six 32-bit values,
  magic `0x4C534131`). It is written when the state changes and read at startup; a wait older than 24 hours is
  ignored, and an expired wait ends by the normal 180 s check. A restart during a wait no longer loses card 1.
* **Same card again.** Reading card 1 again no longer ends the wait (HK and relay); the record is still kept and sent.
* **Closing the program (RAP-007, RAP-012).** When the program is closed during a wait, a question asks whether the
  held-back report is printed now. Yes prints it; No keeps it in the wait file for the next start, where it is printed
  when the wait expires or dropped when card 2 completes the result. Console: the same question as a prompt (T/S).
* **Same card 2 on two legs of one team (relay).** A second card that is registered to the same team on another leg
  is attached to the current leg as Badge2 instead of being rejected as a foreign card (VS-013, VS-016). Tested with
  a team with the same card on legs 1 and 3 (card 2 merged on both legs, restart after each leg without a startup dialog).
* **Skipped card in a queue (HK-042, HK and relay).** A queued record can be merged only when it is the last one (the
  merged record is appended to the end of the file). While waiting for a second card, the first and the last queued
  unregistered records swap places once, so the card read first is the one that is offered and merged; the later
  unknown card is not used.
* **Tested:** restart during a wait on HK (D03) and relay (R06) - card 2 merged afterwards; release of a held-back
  report after a restart on HK (field cleared, list file written; the file text was not read); the Loppuun button on
  top of the wait panel in ViestiWin.
* **Not changed:** an unregistered foreign card is still offered as the second card of the waiting competitor, because
  it cannot be told from the real card 2; the operator declines it with "Sulje kaavake" and the wait continues.
* **Also tested:** held-back report released after a restart in ViestiWin; after a restart a card extended with one more
  control is accepted and an identical card is rejected as a duplicate (index of `emit_taydennys`).
* **Not covered:** the console programs (HkMaali, ViestiMaali) were rebuilt but not run end to end (file reader off,
  hardware reader); the shared held-back code was exercised through the GUI programs. The restart test does not isolate
  the `emitkorttipos` index from the direct lookup by competitor.
* No audit register row is changed: none of the registered findings is claimed fixed by this work.
