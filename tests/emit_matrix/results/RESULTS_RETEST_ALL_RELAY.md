# Retest of the relay matrix R01-R12 with the current build (two ViestiWin stations)

Class PARN, start 13:00 (t0 12), course A of 10 controls. Cards read on station B (import form), station A compared
with `compare_relay_stations.py`. R01-R05 imported in one file (answers No), R06-R12 as `[card 1, card 2]` with
answer Yes; an unregistered Badge2 (R07, R11) attached with "Tallenna kilpailijan valinta".

| Scenario | Case | Banner / result | Peer |
|---|---|---|---|
| R01, R02 | complete (R02 + extra punch) | approved | SAME |
| R03, R04 | control 5 / control 1 missing, declined | not approved | SAME |
| R05 | blank card, declined | error "Maalikarkea ei pystytty maarittamaan" once, then question; not approved | DIFF (see below) |
| R06 | 5 missing, card 2 complete (registered) | "Puuttuvat rastit taydennetty - tulos OK" | SAME |
| R07 | same, Badge2 not registered | attached as Badge2, "Puuttuvat rastit taydennetty" | SAME |
| R08 | card 2 only control 5 | "tulos OK" | SAME |
| R09 | 3,7,9 missing, card 2 complete | "tulos OK" | SAME |
| R10 | 3,7,9 missing, card 2 has 3 and 7 | "Osa puuttuvista rasteista taydennetty", not approved | SAME |
| R11 | first control missing, card 2 complete, not registered | attached, completed | SAME |
| R12 | card 1 blank, card 2 complete | error once, question, "tulos OK, Maalialka ..." | SAME |

* R05 DIFF: the reader holds one extra emit record for card 1970005 with competitor 0 (an unassigned copy made by
  the blank-card error path); the peer holds only the assigned record. The competitor record and result are equal.
  Harmless, not forwarded; not checked against the older build.
* No garbage message box and no repetition of the error box (the badge-0 record fix in `ViestiWin/UnitEmit.cpp`).
