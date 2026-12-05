# Emit test matrix: normal and double reading (issue #95)

Test data and a verifier for reading one emit card (normal) and two cards (second badge) on the
same competitor, with approved and not approved results. The run is done from the UI of
HkKisaWin (emit file import) with `COMAUTORAP` NOT set (no automatic report, no print dialog).

Files

* `gen_emit_matrix.py <clean KILP.DAT> <folder>` - picks 39 competitors of class H75 that have a start
  time, gives them badges and writes `KILP.DAT`, `emit_matrix.dat` (68 records), `matrix.json`
  (expectations and the true punch times) and `SCENARIOS_MATRIX.md` into the competition folder.
  The folder needs `radat1.xml` with the ORIGINAL H75 course (10 controls; control 444 = position 10 =
  the finish control), `KilpSrj.xml` and `L1.cfg` with `KAKSITUNN` (no `COMAUTORAP`).
* `verify_emit_matrix.py <folder> [ui_log.txt]` - after the run: reads the final `KILP.DAT` and
  `EMIT1.DAT` and writes `RESULTS_MATRIX.md` and `results_matrix.csv`. It checks status (T/I), the
  controls in the final emit record, every control's corrected time and the legs between them
  (+-2 s), the result time and Badge2.
* `results/` - the table of the run made with the PR #95 build (see "Findings" in it).

Scenarios (38 + trailing record T1)

* N01-N09 single card: approved (complete, extra punch), not approved (one missing: middle, first,
  last; several missing; order error; blank; other course) - second card declined.
* D01-D02 card 1 approved, then a second card (observation only).
* D03-D12 control 5 missing: card 2 complete / only the missing control / neighbours / no help /
  blank / other course / same card again / wrong order, Badge2 registered and not registered.
* D13-D17, D27 several missing; D18 order error + card 2; D19-D20 blank card 1; D21-D22 first / last
  control missing; D23-D26 card 2 clock 0 s, +20000 s, -500 s, read 30 min later; D28-D29 both cards
  not approved.

How the UI run goes (one scenario at a time)

1. Start `HkKisaWin.exe` in the folder, "Avaa kilpailu tulospalveluun" (not esivalmistelu), pick
   `L1.cfg`. Tulospalvelu - Emit-luenta. Tick "Nayta uusi tieto" (else cards queue behind the red
   button).
2. Toiminnot - "Lue tietoja tiedostosta" - "Avaa tiedosto" - `emit_matrix.dat`. Set "Ensimm." and
   "Viimeinen siirrettava rivi" to the scenario's rows (card 1 row and card 2 row, see
   `SCENARIOS_MATRIX.md` / `matrix.json` row1,row2 + 1) - "Toteuta siirto" - OK - "Sulje". The import
   form is modal: queued cards are only processed after it is closed, and closing it with no file loaded
   gives an access violation.
3. Card 1 not approved: "Puuttuvia rasteja" question. Answer Kylla to read card 2 (it is the next
   record), Ei to decline. A card 2 that is not registered opens the Emit-muutokset form: press
   "Tallenna kilpailijan valinta" to attach it as Badge2 and merge.
4. Stop the program (Exit - Yes) and run the verifier.

The file dialog sometimes does not accept the first Return or Open click; repeat it.

Results

* `results/RESULTS_MATRIX.md` - first run (38 scenarios), before the F1/F2 fixes: 26 pass, 7 fail.
* `results/RESULTS_AFTER_F1_F2.md` - rerun of the failed scenarios and two regression checks
  (D03, D12) with the fixed build: 11 of 11 pass (`verify_emit_matrix.py <folder> --only=...`).

UI automation note: the second-card question box ("Puuttuvia rasteja") is centred over the active
form. When the question appears while the import form is still open (before "Valmis" is dismissed) it
sits about 17 px lower and to the right than when the import form is closed, so clicks aimed at the
usual place miss the Yes / No buttons and the question seems to come back after every answer. It is
not a loop in the program (checked with a trace build): after "Valmis" is dismissed and the import form
closed, card 2 is merged. Look at the box before clicking, or close the import form first.
