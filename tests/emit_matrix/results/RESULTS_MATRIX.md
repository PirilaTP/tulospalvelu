# Emit test matrix - results

Run: HkKisaWin (build of the PR #95 branch), COMAUTORAP not set, KAKSITUNN on, class H75 (10 controls, position 10 = finish control). Scenarios were run from the UI one at a time (emit file import).
Summary: FAIL 7, OBSERVE 5, PASS 26 of 38 scenarios.

Status: T = approved, I = not approved. exp A = expected approved, U = expected not approved.
Splits: every found control checked against its true time of day (+-2 s) and the legs between consecutive found controls; n = number of controls checked.

| Id | Cards | Card 2 | Answer | Exp | Obs | Controls expected | Controls found | Splits (n) | Result time s | Badge2 | Verdict | Finding | Notes / UI observation |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| N01 | single | - | - | A | T ok | 1,2,3,4,5,6,7,8,9,10 | 1,2,3,4,5,6,7,8,9,10 ok | ok (10) | 2932 (true 2931) | - | PASS |  | transfer ok, card shown, result saved (no question) |
| N02 | single | - | - | A | T ok | 1,2,3,4,5,6,7,8,9,10 | 1,2,3,4,5,6,7,8,9,10 +extra99 ok | ok (10) | 2880 (true 2880) | - | PASS |  | queued behind N01 until import form closed, then shown, approved |
| N03 | single | - | ei | U | I ok | 1,2,3,4,6,7,8,9,10 | 1,2,3,4,6,7,8,9,10 ok | ok (9) | 2578 | - | PASS |  | question 'Puuttuvia rasteja' shown, answered No |
| N04 | single | - | ei | U | I ok | 2,3,4,5,6,7,8,9,10 | 2,3,4,5,6,7,8,9,10 ok | ok (9) | 2721 | - | PASS |  | question shown, answered No |
| N05 | single | - | ei | U | I ok | 1,2,3,4,5,6,7,8,9 | 1,2,3,4,5,6,7,8,9 ok | ok (9) | - | - | PASS |  | error 'Kortin 970005 maaliaikaa ei pystytty maaraamaan' (finish time not determined, last control missing) then question shown, answered No |
| N06 | single | - | ei | U | I ok | 1,2,4,5,6,8,10 | 1,2,4,5,6,8,10 ok | ok (7) | 2907 | - | PASS |  | question shown, answered No |
| N07 | single | - | ei | U | I ok | 1,2,3,5,4,6,7,8,9,10 | 1,2,3,4,5,6,7,8,9,10 ok | ok (10) | 2942 | - | PASS |  | question 'Puuttuvia rasteja' shown (order error treated as missing), answered No |
| N08 | single | - | ei | U | I ok | - | - ok | ok (0) | - | - | PASS |  | error 'maaliaikaa ei pystytty maaraamaan' (blank card), then question shown, answered No |
| N09 | single | - | ei | U | I ok | - | - +extra131,174,106 ok | ok (0) | - | - | PASS |  | error 'maaliaikaa ei pystytty maaraamaan' (other-course card), then question shown, answered No |
| D01 | double | registered | - | A | T ok | 1,2,3,4,5,6,7,8,9,10 | no record DIFF | DIFF (0) | 2935 (true 2934) | 1980010 | OBSERVE | F3 | card1 approved (no question); card2 (Badge2 registered) -> error 'Kortin 980010 kilpailijalla 3088 jo tarkastusmerkinta tai vastaavaa rataa ei loytynyt. Syota m |
| D02 | double | not registered | - | A | T ok | 1,2,3,4,5,6,7,8,9,10 | 1,2,3,4,5,6,7,8,9,10 ok | ok (10) | 2595 (true 2595) | not attached | OBSERVE | F3 | NOT RUN in sequence (aborted, run later) |
| D03 | double | registered | kylla | A | T ok | 1,2,3,4,5,6,7,8,9,10 | 1,2,3,4,5,6,7,8,9,10 ok | ok (10) | 2776 (true 2776) | 980012 | PASS |  | question Yes; banner 'Puuttuvat rastit taydennetty toisella kortilta - tulos OK.' |
| D04 | double | not registered | kylla | A | T ok | 1,2,3,4,5,6,7,8,9,10 | 1,2,3,4,5,6,7,8,9,10 ok | ok (10) | 2726 (true 2725) | 990013 | PASS |  | question Yes (banner in screenshot) |
| D05 | double | registered | kylla | A | T ok | 1,2,3,4,5,6,7,8,9,10 | 1,2,3,4,5,6,7,8,9,10 ok | ok (10) | 2207 (true 2207) | 980014 | PASS |  | question Yes (card2 registered, direct merge) |
| D06 | double | not registered | kylla | A | T ok | 1,2,3,4,5,6,7,8,9,10 | 1,2,3,4,5,6,7,8,9,10 ok | ok (10) | 2315 (true 2315) | 990015 | PASS |  |  |
| D07 | double | registered | kylla | A | T ok | 1,2,3,4,5,6,7,8,9,10 | 1,2,3,4,5,6,7,8,9,10 ok | ok (10) | 2415 (true 2414) | 980016 | PASS |  |  |
| D08 | double | registered | kylla | U | I ok | 1,2,3,4,6,7,8,9,10 | 1,2,3,4,6,7,8,9,10 ok | ok (9) | 2576 | 980017 | PASS |  |  |
| D09 | double | not registered | kylla | U | I ok | 1,2,3,4,6,7,8,9,10 | 1,2,3,4,6,7,8,9,10 ok | ok (9) | 3196 | 990018 | PASS |  |  |
| D10 | double | registered | kylla | U | I ok | 1,2,3,4,6,7,8,9,10 | 1,2,3,4,6,7,8,9,10 ok | ok (9) | 2615 | 980019 | PASS |  |  |
| D11 | double | same badge | kylla | U | I ok | 1,2,3,4,6,7,8,9,10 | 1,2,3,4,6,7,8,9,10 ok | ok (9) | 2942 | - | PASS |  |  |
| D12 | double | registered | kylla | U | I ok | 1,2,3,4,6,7,8,9,10 | 1,2,3,4,6,7,8,9,10 ok | ok (9) | 2846 | 980021 | PASS |  |  |
| D13 | double | registered | kylla | A | I DIFF | 1,2,3,4,5,6,7,8,9,10 | 1,2,4,5,6,8,9,10 DIFF | ok (8) | 2984 | 980022 | FAIL | F1 | banner 'Osa puuttuvista rasteista taydennetty toiselta kortilta, rasteja puuttuu...' (partial merge) |
| D14 | double | not registered | kylla | A | I DIFF | 1,2,3,4,5,6,7,8,9,10 | 1,2,4,5,6,8,9,10 DIFF | ok (8) | 2341 | 990023 | FAIL | F1 | banner 'Kortti liitetty kilpailijan toiseksi kortiksi (Badge2). Osa puuttuvista rasteista...' (partial) |
| D15 | double | registered | kylla | U | I ok | 1,2,3,4,5,6,7,8,10 | 1,2,4,5,6,8,10 DIFF | ok (7) | 3298 | 980024 | FAIL | F1 | banner 'Toisella kortilla ei loytynyt puuttuvia rasteja.' (3,7 on card 2 not used) |
| D16 | double | not registered | kylla | U | I ok | 1,2,3,4,5,6,8,10 | 1,2,4,5,6,8,10 DIFF | ok (7) | 2591 | 990025 | FAIL | F1 | banner 'Kortti liitetty kilpailijan toiseksi kortiksi (Badge2). Toiselta kortilta ei...' |
| D17 | double | registered | kylla | U | I ok | 1,2,4,5,6,8,10 | 1,2,4,5,6,8,10 ok | ok (7) | 2473 | 980026 | PASS |  | banner 'Toisella kortilla ei loytynyt puuttuvia rasteja.' |
| D18 | double | registered | kylla | U | T DIFF | 1,2,3,5,4,6,7,8,9,10 | 1,2,3,4,5,6,7,8,9,10 DIFF | DIFF (10) | 3011 (true 3011) | 980027 | OBSERVE | F4 | split errors: c4-334s leg3-4-334s leg4-5+334s banner 'Puuttuvat rastit taydennetty toiselta kortilta - tulos OK.' |
| D19 | double | registered | kylla | A | I DIFF | 1,2,3,4,5,6,7,8,9,10 | 10 DIFF | ok (1) | - | 980028 | OBSERVE | F1 | banner 'Osa puuttuvista rasteista taydennetty toiselta kortilta, rasteja puuttu...' (partial) |
| D20 | double | not registered | kylla | U | I ok | 1,2,3,4,5 | - DIFF | ok (0) | - | 990029 | OBSERVE | F1 | banner 'Kortti liitetty kilpailijan toiseksi kortiksi (Badge2). Toiselta kortilta ei...' |
| D21 | double | registered | kylla | A | T ok | 1,2,3,4,5,6,7,8,9,10 | 1,2,3,4,5,6,7,8,9,10 ok | ok (10) | 2835 (true 2835) | 980030 | PASS |  | banner 'Puuttuvat rastit taydennetty toiselta kortilta - tulos OK.' |
| D22 | double | not registered | kylla | A | T ok | 1,2,3,4,5,6,7,8,9,10 | 1,2,3,4,5,6,7,8,9,10 ok | ok (10) | 0 (true 2757) | 990031 | FAIL | F2 | banner 'Kortti liitetty kilpailijan toiseksi kortiksi (Badge2). Puuttuvat rastit ta...' |
| D23 | double | registered | kylla | A | T ok | 1,2,3,4,5,6,7,8,9,10 | 1,2,3,4,5,6,7,8,9,10 ok | ok (10) | 2866 (true 2866) | 980032 | PASS |  | banner 'Puuttuvat rastit taydennetty toiselta kortilta - tulos OK.' |
| D24 | double | not registered | kylla | A | T ok | 1,2,3,4,5,6,7,8,9,10 | 1,2,3,4,5,6,7,8,9,10 ok | ok (10) | 2715 (true 2715) | 990033 | PASS |  | banner 'Kortti liitetty kilpailijan toiseksi kortiksi (Badge2). Puuttuvat rastit ta...' |
| D25 | double | registered | kylla | A | T ok | 1,2,3,4,5,6,7,8,9,10 | 1,2,3,4,5,6,7,8,9,10 ok | ok (10) | 2619 (true 2618) | 980034 | PASS |  | banner 'Puuttuvat rastit taydennetty toiselta kortilta - tulos OK.' |
| D26 | double | not registered | kylla | A | T ok | 1,2,3,4,5,6,7,8,9,10 | 1,2,3,4,5,6,7,8,9,10 ok | ok (10) | 2701 (true 2701) | 990035 | PASS |  | banner 'Kortti liitetty kilpailijan toiseksi kortiksi (Badge2). Puuttuvat rastit ta...' |
| D27 | double | registered | kylla | A | I DIFF | 1,2,3,4,5,6,7,8,9,10 | 1,3,4,6,7,8,9,10 DIFF | ok (8) | 2972 | 980036 | FAIL | F1 | banner 'Osa puuttuvista rasteista taydennetty toiselta kortilta, rasteja puuttu...' (partial) |
| D28 | double | registered | kylla | A | I DIFF | 1,2,3,4,5,6,7,8,9,10 | 1,2,4,5,6,7,8,9,10 DIFF | ok (9) | 3408 | 980037 | FAIL | F1 | banner 'Osa puuttuvista rasteista taydennetty toiselta kortilta, rasteja puuttu...' (partial) |
| D29 | double | not registered | kylla | U | I ok | 1,2,4,5,6,7,8,9,10 | 1,2,4,5,6,7,8,9,10 ok | ok (9) | 2868 | 990038 | PASS |  | banner 'Kortti liitetty kilpailijan toiseksi kortiksi (Badge2). Toiselta kortilta ei...' |

## Findings

* **F1** (D13, D14, D15, D16, D19, D20, D27, D28): Second card fills only the LAST missing control when two or more are missing (D13, D14, D27, D28), and nothing when the last gap is not on card 2 (D15, D16), or from a blank card 1 only the finish control (D19, D20). Cause: emitmerge_taydenna accepts an insertion only if tarkista_oik()'s "correct controls" count rises; that count only counts the unbroken chain at the END of the course, so an earlier gap never raises it, and the loop runs once in ascending order. The merge function itself completes these cards (tested with the real header and a prefix counter).
* **F2** (D22): Second card supplies the finish control (D22): competitor becomes approved (T) but the result time is 0. The finish time is determined only when card 1 is processed (e_maali); the merge does not set it. Same state as N05 (finish punch missing, "maaliaikaa ei pystytty maaraamaan") but with status T.
* **F3** (D01, D02): A second card read after an already approved result is not merged: it is read onto a vacant place (D01, D02), the Emit-muutokset form opens by itself, and in D01 the registered Badge2 and the emit record of the card were changed to badge+1000000 (1980010).
* **F4** (D18): Card 1 with controls 4 and 5 swapped plus a correct card 2 (D18) ends approved: the merged record holds control 5 twice (once in the wrong place). Observation only.

Other UI observations (not about the verdict): a card with a missing finish control gives the error "Kortin NNN maaliaikaa ei pystytty maaraamaan" before the question (N05, N08, N09, D19, D20, D22); an unregistered card 2 always opens the Emit-muutokset form where the choice must be saved ("Tallenna kilpailijan valinta") and is then attached as Badge2 even when it adds nothing (D09, D16, D20, D29); the same badge read twice gives "Sama kortti luettu jo - ei kaytetty" and the question again (D11); closing the import form with no file loaded gives an access violation in BORUNDMM.DLL (found while testing, not part of the matrix).
