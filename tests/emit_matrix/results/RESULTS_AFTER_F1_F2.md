# Emit test matrix - results

Run: HkKisaWin (build of the PR #95 branch), COMAUTORAP not set, KAKSITUNN on, class H75 (10 controls, position 10 = finish control). Scenarios were run from the UI one at a time (emit file import).
Summary: PASS 11 of 11 scenarios.

Status: T = approved, I = not approved. exp A = expected approved, U = expected not approved.
Splits: every found control checked against its true time of day (+-2 s) and the legs between consecutive found controls; n = number of controls checked.

| Id | Cards | Card 2 | Answer | Exp | Obs | Controls expected | Controls found | Splits (n) | Result time s | Badge2 | Verdict | Finding | Notes / UI observation |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| D03 | double | registered | kylla | A | T ok | 1,2,3,4,5,6,7,8,9,10 | 1,2,3,4,5,6,7,8,9,10 ok | ok (10) | 2776 (true 2776) | 980012 | PASS |  | banner 'Puuttuvat rastit taydennetty toiselta kortilta - tulos OK.' (regression ok) |
| D12 | double | registered | kylla | U | I ok | 1,2,3,4,6,7,8,9,10 | 1,2,3,4,6,7,8,9,10 ok | ok (9) | 2846 | 980021 | PASS |  | banner 'Toisella kortilla ei loytynyt puuttuvia rasteja.' (wrong order still rejected) |
| D13 | double | registered | kylla | A | T ok | 1,2,3,4,5,6,7,8,9,10 | 1,2,3,4,5,6,7,8,9,10 ok | ok (10) | 2984 (true 2983) | 980022 | PASS | F1 | question Yes -> banner 'Puuttuvat rastit taydennetty toiselta kortilta - tulos OK.' (before fix: partial) |
| D14 | double | not registered | kylla | A | T ok | 1,2,3,4,5,6,7,8,9,10 | 1,2,3,4,5,6,7,8,9,10 ok | ok (10) | 2341 (true 2341) | 990023 | PASS | F1 | banner 'Kortti liitetty kilpailijan toiseksi kortiksi (Badge2). Puuttuvat rastit ta...' (before fix: partial) |
| D15 | double | registered | kylla | U | I ok | 1,2,3,4,5,6,7,8,10 | 1,2,3,4,5,6,7,8,10 ok | ok (9) | 3298 | 980024 | PASS | F1 | banner 'Osa puuttuvista rasteista taydennetty toiselta kortilta, rasteja puuttuu...' (before fix: no controls found) |
| D16 | double | not registered | kylla | U | I ok | 1,2,3,4,5,6,8,10 | 1,2,3,4,5,6,8,10 ok | ok (8) | 2591 | 990025 | PASS | F1 | banner 'Kortti liitetty kilpailijan toiseksi kortiksi (Badge2). Osa puuttuvista rasteista...' |
| D19 | double | registered | kylla | A | T ok | 1,2,3,4,5,6,7,8,9,10 | 1,2,3,4,5,6,7,8,9,10 ok | ok (10) | 2856 (true 2855) | 980028 | PASS | F1 |  |
| D20 | double | not registered | kylla | U | I ok | 1,2,3,4,5 | 1,2,3,4,5 ok | ok (5) | - | 990029 | PASS | F1 | banner 'Kortti liitetty kilpailijan toiseksi kortiksi (Badge2). Osa/Puuttuvat rastit...' |
| D22 | double | not registered | kylla | A | T ok | 1,2,3,4,5,6,7,8,9,10 | 1,2,3,4,5,6,7,8,9,10 ok | ok (10) | 2757 (true 2757) | 990031 | PASS | F2 | banner 'Kortti liitetty kilpailijan toiseksi kortiksi (Badge2). Puuttuvat rastit ta...' |
| D27 | double | registered | kylla | A | T ok | 1,2,3,4,5,6,7,8,9,10 | 1,2,3,4,5,6,7,8,9,10 ok | ok (10) | 2972 (true 2972) | 980036 | PASS | F1 |  |
| D28 | double | registered | kylla | A | T ok | 1,2,3,4,5,6,7,8,9,10 | 1,2,3,4,5,6,7,8,9,10 ok | ok (10) | 3408 (true 3407) | 980037 | PASS | F1 | banner 'Puuttuvat rastit taydennetty toiselta kortilta - tulos OK.' (before fix: partial) |

## Findings

* **F1** (D13, D14, D15, D16, D19, D20, D27, D28): Second card fills only the LAST missing control when two or more are missing (D13, D14, D27, D28), and nothing when the last gap is not on card 2 (D15, D16), or from a blank card 1 only the finish control (D19, D20). Cause: emitmerge_taydenna accepts an insertion only if tarkista_oik()'s "correct controls" count rises; that count only counts the unbroken chain at the END of the course, so an earlier gap never raises it, and the loop runs once in ascending order. The merge function itself completes these cards (tested with the real header and a prefix counter).
* **F2** (D22): Second card supplies the finish control (D22): competitor becomes approved (T) but the result time is 0. The finish time is determined only when card 1 is processed (e_maali); the merge does not set it. Same state as N05 (finish punch missing, "maaliaikaa ei pystytty maaraamaan") but with status T.
* **F3** (D01, D02): A second card read after an already approved result is not merged: it is read onto a vacant place (D01, D02), the Emit-muutokset form opens by itself, and in D01 the registered Badge2 and the emit record of the card were changed to badge+1000000 (1980010).
* **F4** (D18): Card 1 with controls 4 and 5 swapped plus a correct card 2 (D18) ends approved: the merged record holds control 5 twice (once in the wrong place). Observation only.

Other UI observations (not about the verdict): a card with a missing finish control gives the error "Kortin NNN maaliaikaa ei pystytty maaraamaan" before the question (N05, N08, N09, D19, D20, D22); an unregistered card 2 always opens the Emit-muutokset form where the choice must be saved ("Tallenna kilpailijan valinta") and is then attached as Badge2 even when it adds nothing (D09, D16, D20, D29); the same badge read twice gives "Sama kortti luettu jo - ei kaytetty" and the question again (D11); closing the import form with no file loaded gives an access violation in BORUNDMM.DLL (found while testing, not part of the matrix).
