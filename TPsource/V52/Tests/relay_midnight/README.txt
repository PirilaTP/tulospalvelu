Relay midnight test (SportIdent emit records, 12 cases)
========================================================
Purpose: the relay advance calculation (haeennakko in Juk/VEmit.cpp) and the shared SI
interpretation must give the same splits when a leg starts before midnight and the cards are
read after midnight.

Data set (derived from the 12-case relay emit set of the earlier "si_rl" test):
  - KilpSrj.xml: both classes start 23:40:00 (13:00:00 in the daytime set).
  - EMIT.DAT: 12 emit records (188 bytes, package 30000000 = SportIdent), finish/read times
    shifted +10 h 40 min so that the cards are read 00:38 - 01:15; punch times relative to
    the card are unchanged; kirjaus = -864000 (not processed yet).
  - KILP.DAT, radat.xml: unchanged relay teams and course (controls 101..110).
  - L2.cfg: LUKIJA1=8 (a missing reader gives a harmless COM8 error), AUTORAP, no LISTA path.

Expected: every split and leg time equals the daytime run; only the clock times move.
  expected_midnight.json - exact splits (seconds from the leg start) per case C01..C12.
  shown_from_form.json   - values read from ViestiWin 5.22 (PR #45 build) for all 12 cards.
  check_form_values.py   - compares the two (result: 12 of 12 exact).
  check_midnight.py      - same check against an HTML results report ("Kortti R02 ..." rows).

How to run: copy this folder, put ViestiWin.exe in it, start it there, Tulospalvelu, open
L2.cfg, answer J to "12 Emit-tietuetta", open Tulospalvelu > Sportident-luenta (the form
processes the 12 records), browse them with Ctrl+PgUp and read the column "Korj. (s)".
Case C01 is the trailing record; case C06 has the physical codes of controls 4 and 5 swapped.
