# Retest of the whole HK matrix with the current build (10 s tolerance, D18 conflict rule, quiet attach)

Fresh identical competition on two linked HkKisaWin stations (generated with `gen_emit_matrix.py`), cards read on
station B (import form), station A compared with `compare_stations.py`, verdicts from `verify_emit_matrix.py`.
N01-N09 were imported in one file (answers No), each D scenario as `[card 1, card 2]` (answer Yes; an unregistered
card 2 attached with "Tallenna kilpailijan valinta").

| Group | Scenarios | Result |
|---|---|---|
| Single card | N01-N09 | 9/9 PASS, 9/9 SAME on both stations |
| Registered Badge2 | D05, D07, D08, D10, D12, D13, D15, D17, D18, D19, D21, D23, D25, D27, D28 | 15/15 PASS, all SAME |
| Unregistered Badge2 | D04, D06, D09, D11, D14, D16, D20, D22, D24, D26, D29 | 11/11 PASS; 10 SAME, D11 DIFF (see below) |
| Approved first card | D01, D02 | OBSERVE (design): D01 quiet attach (peer has the result and both badges, not the emit record of card 2); D02 card 2 of an approved competitor with an unregistered Badge2 goes to a vacant place |
| Not run | D03 | competitor 3090 of this data set is rejected before any merge ("Kortin 970012 kilpailijalla 3090 jo tarkastusmerkinta tai vastaavaa rataa ei loytynyt"), data problem; the same structure is covered by D05 and D07 |

* D18 (conflict) ends not approved and unmerged with the new rule ("Toiselta kortilta ei loytynyt puuttuvia rasteja"),
  D23-D26 (clock shifts 0, +20000 s, -500 s, +30 min) all merge with the 10 s same-visit tolerance.
* D11 DIFF: the duplicate read of the same card is kept on the reader only (not forwarded), as designed.
* Fix 4: the blank-card error (D19, D20, D22, N05, N08, N09) appears once per card, no repetition.
* Not retested here: the relay R01-R12 (the access request for the ViestiWin stations timed out).

## D01 and D11 now send their records to the other stations

* D01 (card 2 of an approved competitor, Badge2 registered): the quiet attach in `Hk/HkIV.cpp` now also sends the
  card 2 record (`laheta_em`). Two stations: 2 emit records on both, result and badges equal, SAME.
* D11 (the same card read again): `lue_toinen_badge` returns -3, the caller keeps the record on the competitor
  (kilpno stays) and sends it; nothing is merged. Two stations: 2 records on both, SAME.
* Verified on fresh data with the rebuilt HkKisaWin (D01, D11 only; the other scenarios were not rerun after this change).
