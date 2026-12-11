# Relay: legs 2+ and parallel legs on two linked ViestiWin stations

Class PARN (start 13:00:00, t0 12), course A of 10 controls, cards read on station B from the import form, peer A
reached over the link. Generators: `gen_relay_multi.py` (sequential legs), `gen_relay_parallel.py` (parallel legs,
`KilpSrj.xml` with leg 3 run by three parallel runners 3A/3B/3C and leg 4 starting at the first finish of leg 3);
checker `compare_relay_multi.py`. Build with the fix below.

## Sequential legs (5 teams, 12 leg cards, 4 second cards)

| Team | Case | Result |
|---|---|---|
| M1 | Leg 1 control 5 missing, card 2 completes (registered Badge2), then leg 2 complete | merged, "tulos OK"; leg 2 starts at the merged finish of leg 1 |
| M2 | Leg 1 complete; leg 2 control 5 missing, card 2 completes | merged, "tulos OK" |
| M3 | Leg 1 complete; leg 2 BLANK card 1 (error "Maalikarkea ei pystytty maarittamaan", then question), card 2 completes | merged, finish time set from card 2 |
| M4 | Legs 1, 2, 3 complete | plain chain |
| M5 | Leg 2 control 5 missing, second card declined, then leg 3 complete | leg 2 stays not approved (`I`); leg 3 card is accepted anyway |

Checker: all 12 leg finish times equal the true punch time of control 110 (+0 ms) on the reader AND the peer, and
every whole leg record (status, times, badges) is identical on both stations (12 SAME, 0 DIFF).

## Parallel legs (2 teams, 6 record legs each: 1, 2, 3A, 3B, 3C, 4)

| Team | Case | Result |
|---|---|---|
| P1 | 3B (fastest) control 5 missing, card 2 completes it; 3A and 3C complete; then leg 4 | 3B merged, approved ("Ensimmaeinen maalissa" notice shown for 3B); leg 4 starts at 14:59:02 = the merged finish of 3B (first finish) |
| P2 | Everything complete (control) | plain |

Checker: all 12 leg finish times exact, reader = peer on all 12 leg records.

## Bug found and fixed (ViestiWin)

`ViestiWin/UnitEmit.cpp` `NewCardHandler`: for a record with badge 0 (the trailing empty record of an import, or any
empty read) the handler showed `MessageBoxW(msgtxt, "Virhe luennassa")` with an UNINITIALISED buffer (garbage text)
and returned without consuming the record, so the box came back on every new-card message (the relay twin of fix 4
in HkKisaWin). Now such a record is skipped like `ProsEmit` does; only a negative badge shows a message (with text).
Verified: after the fix no box appears after the import and the second-card question comes directly.

## Not covered

* Leg status letter per leg was read from the UI ("Tark." after the merge); the raw byte was not decoded.
* Parallel classes with "OnlyFirstFinishCounts" and the PARE class (first decides) were not run; no declined second
  card in the parallel run; leg 4 was read only after 3B was merged (the order leg 4 before the merge was not run).
* Quiet attach of a second card to an approved leg in the relay (HK has it, relay uses the old behaviour).

## Rerun of the sequential legs (legs 2+) with the 10 s build

Same five teams and seven import groups on fresh data with the build that has the 10 s same-visit tolerance: all five
cases behaved as before (M1 leg 1 merged "tulos OK", M2 leg 2 merged, M3 leg 2 blank card: error once, question,
merged; M4 chain; M5 leg 2 declined). `compare_relay_multi.py`: all 12 leg finish times +0 ms from the true value on
the reader and the peer, 12 of 12 leg records SAME, 0 DIFF.

## Rerun of the parallel legs with the 10 s build

Same two teams and three import groups on fresh data: P1 3B (control 5 missing) was completed by card 2 ("tulos OK"),
leg 4 (record leg 6) started at 14:59:02 = the merged finish of 3B. `compare_relay_multi.py ... relay_parallel.json`:
all 12 leg finish times +0 ms, 12 of 12 leg records SAME, 0 DIFF.
