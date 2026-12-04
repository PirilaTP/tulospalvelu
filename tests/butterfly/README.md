# Butterfly course test data (second badge, issue #95)

Test data for the second badge merge on a course that visits a control twice
(`emitmerge_taydenna` in `TPsource/V52/include/emitmerge.h`). The unit tests for the
matching are in `tests/emitmerge_test.cpp` (`testPerhosrata`); these scripts make data for a
test in HkKisaWin.

Needs a copy of a competition folder with `KILP.DAT`, `radat1.xml`, `KilpSrj.xml` and an
`L1.cfg` (KAKSITUNN, COMAUTORAP=H). Class H75 (index 26) is used. Do this on a copy, not on
real competition data.

1. `python make_butterfly_course.py <folder>` makes the H75 course a butterfly
   (control 151 twice).
2. `python gen_butterfly.py <folder>` picks ten fresh H75 competitors, gives them badges and
   writes `KILP.DAT` (original kept as `KILP_before.DAT`), `emit_butterfly.dat` (18 emit
   records) and `SCENARIOS_BUTTERFLY.md` (what each record should do). Run it on a clean
   `KILP.DAT` again to start over, and delete `EMIT1.DAT` before every run.
3. Start HkKisaWin in the folder, open the emit check form, `Toiminnot - Lue tietoja
   tiedostosta`, open `emit_butterfly.dat` and transfer ONE scenario at a time (card 1 and card
   2 rows only, e.g. rows 2 to 3). Transferring everything at once queues the cards, so the
   second card is not the last record and the merge asks for it to be read again. Answer Yes
   to the second card question.

Only competitors with a start time are used: in a GUI test competitors without a start time
were not recognised by badge (the card was read onto a vacant place).

Printing: with COMAUTORAP=H a report is printed when a scenario ends incomplete (F6, F8). The
print goes to the default printer; with a PDF printer the Save dialog opens inside the card
processing and the file import keeps posting new card messages, which shows as repeated
"Virhe luennassa" boxes. Use a real printer or leave F6 and F8 for last.
