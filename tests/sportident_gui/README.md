# SportIdent GUI test without a reader (HkKisaWin, emit file import)

What it tests: the SportIdent code paths that work on an emit record, run from the GUI of HkKisaWin
with the file import form (no reader, no serial port). Records with `package >= 30000000`
(`EMITPKG_SPORTIDENT`) are treated as SportIdent cards (`ON_SPORTIDENT_EM`): repeated punches of one control
are merged (`tarkista`, `e_maaliaika`) and a clock reset is not interpreted.

What it does NOT test: the serial protocol (`lue_SI`), reading a card from bytes (`tulkSI`, unit tested in
`TPsource/V52/Tests/TulkSITest.cpp`), the SportIdent Center REST client, online control stations (D3), the
"read more than 12 h after the reset" warning and the "more than 48 punches" warning (they sit on the serial path).

## Files

* `gen_si.py <folder> [ctrl]` - writes `si_only.dat` (SportIdent records) or `si_ctrl.dat` (plain Emit records,
  control group) and the expectations.
* `check_si.py <folder> [ctrl]` - after the run, checks status and result time from `KILP.DAT`.

The folder is the competition folder of the emit test matrix of PR #95 (`tests/emit_matrix/gen_emit_matrix.py`):
it needs `matrix.json`, `emit_matrix.dat`, `KILP.DAT` (the clean one), `KilpSrj.xml`, `radat1.xml` and a config
with `KAKSITUNN`, `EMITANALYYSI`, `LUKIJA1=8`. Names of competitors are not stored here.

## Run (one scenario file at a time)

1. Clean `KILP.DAT`, remove `EMIT1.DAT`, `EMIT1.LSA`, `COMFILE1.DAT`.
2. `python gen_si.py <folder>`.
3. HkKisaWin: "Avaa kilpailu tulospalveluun", the config file, Tulospalvelu - Emit-luenta.
4. Toiminnot - "Lue tietoja tiedostosta" - open `si_only.dat` - "Toteuta siirto" - OK - "Sulje" (close the import
   form: queued cards are only processed after it is closed). The error box "maaliaikaa ei pystytty maaraamaan"
   may appear for a card without the finish control.
5. Exit the program (KILP.DAT is written at exit), then `python check_si.py <folder>`.

The single card cases N01-N09 of the matrix (`verify_emit_matrix.py <folder> --only=N01,...,N09`) can be run the
same way: take rows 1-9 and the trailing record (row 68) of `emit_matrix.dat`.

## Results (build 81260bb, 2026-12-11)

| Test | Expected | Result |
|---|---|---|
| N01-N09 (matrix, one card, SportIdent records) | status and controls as in the matrix | 9 of 9 pass |
| S1 control 5 twice in a row | approved, result 2983 s | approved, 2983 s |
| S2 finish control twice in a row | approved, result from the first finish punch 2341 s | approved, 2341 s |
| S3 control 5 three times in a row | approved, result 3298 s | approved, 3298 s |
| S4 control 6 again 40 s later | approved, result 2590 s | approved, 2590 s |
| S2 as plain Emit records (control group) | differs | result 2361 s (the later finish punch, +20 s) |

The control group shows that the SportIdent code changes the result: with Emit records the second finish punch
decides, with SportIdent records the first.
