# Emit split times printout: Tulosteet - Tiedostotulostus - Emit-valiajat (HkKisaWin and ViestiWin)

The printout is made from the main window: **Tulosteet - Kirjoitin ja tiedostotulosteet** (HkKisaWin) /
**Tulosteet - Laadi tulosteita** (ViestiWin), tab *Tiedostotulostus*, file type HTML, *Tulostettava tieto* =
**Emit-valiajat**. Table choices: *Ajat rasteittain* (time from the start to each control), *Rastivalien ajat* (leg
times), *Molemmat eri taulukkoon* (HK) / *Molemmat* (relay). Emit analysis (`EMITANALYYSI` in `L1.cfg`) must be on.
The HTML files are in `results/emit_split_printouts/`; they were checked with `verify_emit_splits_html.py` (HK) and
`verify_emit_splits_relay.py` (relay) against the true punch times of the scenarios (+-2 s).

## HkKisaWin (class H75, 7 competitors read in the run: D01, D03, D05, D07, D13, N06, N07)

The table has one row per competitor (place, name) and for every control the **rank at the control and the time**,
then the result. The finish control is left out (`Jata pois viimeinen leima`).

### Ajat rasteittain
```
D05   Pelkonen Alpo      PASS 
D07   Peltola Oke        PASS 
D03   Pajula Keijo       PASS 
N06   Nousiainen Pekka   PASS 
D01   Ovaska Ari         PASS 
N07   Nylund Henrik      PASS 
D13   Rautanen Kyysti    PASS 
7 competitors, all PASS
```
### Rastivalien ajat
```
D05   Pelkonen Alpo      FAIL rank5:3. not in 2..2
D07   Peltola Oke        FAIL rank5:5. not in 4..4
D03   Pajula Keijo       FAIL rank5:7. not in 6..6
N06   Nousiainen Pekka   FAIL rank5:4. not in 3..3
D01   Ovaska Ari         FAIL rank5:2. not in 1..1
N07   Nylund Henrik      PASS 
D13   Rautanen Kyysti    FAIL rank5:6. not in 5..5
7 competitors, 6 FAIL
```
### Molemmat eri taulukkoon (one file, two tables)
```
D05   Pelkonen Alpo      PASS 
D07   Peltola Oke        PASS 
D03   Pajula Keijo       PASS 
N06   Nousiainen Pekka   PASS 
D01   Ovaska Ari         PASS 
N07   Nylund Henrik      PASS 
D13   Rautanen Kyysti    PASS 
7 competitors, all PASS
D05   Pelkonen Alpo      FAIL rank5:3. not in 2..2
D07   Peltola Oke        FAIL rank5:5. not in 4..4
D03   Pajula Keijo       FAIL rank5:7. not in 6..6
N06   Nousiainen Pekka   FAIL rank5:4. not in 3..3
D01   Ovaska Ari         FAIL rank5:2. not in 1..1
N07   Nylund Henrik      PASS 
D13   Rautanen Kyysti    FAIL rank5:6. not in 5..5
7 competitors, 6 FAIL
--- table 1 of 2
--- table 2 of 2
```

## ViestiWin (class PARN, 6 teams read in the run: R01, R03, R06, R09, R10, R12; leg 1)

One table per team with the time to each control (or the leg time). The ordering is *1. osuus*, the filter had to be
*Avoimet* (teams that have not finished; with *Lopettaneet* or *Hyvaksytyt* the file has only the class heading).

### Aika rastille
```
R06  106  cum PASS
R03  103  cum PASS
R09  109  cum PASS
R01  101  cum PASS
R12  112  cum PASS
R10  110  cum PASS
6 tables, all PASS, 0 notes
```
### Rastivalin aika
```
R06  106  leg PASS
R03  103  leg PASS NOTE leg after missing control [6] is measured from the start
R09  109  leg PASS
R01  101  leg PASS
R12  112  leg PASS
R10  110  leg PASS NOTE leg after missing control [10] is measured from the start
6 tables, all PASS, 2 notes
```
### Molemmat
```
R06  106  cum PASS
R03  103  cum PASS
R09  109  cum PASS
R01  101  cum PASS
R12  112  cum PASS
R10  110  cum PASS
R06  106  leg PASS
R03  103  leg PASS NOTE leg after missing control [6] is measured from the start
R09  109  leg PASS
R01  101  leg PASS
R12  112  leg PASS
R10  110  leg PASS NOTE leg after missing control [10] is measured from the start
12 tables, all PASS, 2 notes
```

## Findings

* **HkKisaWin:** the cumulative table is right for all 7 competitors: every time within 2 s of the true time, the
  controls that were not punched (N06: 3, 7, 9) have no time, the rank at each control is right (tolerance for ties
  within the 2 s rounding window), the swapped card (N07) shows the times of the controls as punched. "Both in
  separate tables" gives the two tables in one file and both pass.
* **HkKisaWin, leg table - rank error:** after the swapped card N07 (control 5 punched before control 4) the program
  prints a leg time `-` for control 5 but **rank 1** for it, so every other competitor's rank on leg 5 is one too low
  (e.g. Ovaska 2. with 2:33 where he is the fastest valid time, Pelkonen 3., ...). A leg without a valid time must not
  get a rank. The other 9 legs of the table are right; leg times are `-` where either end is missing (N06) and
  right otherwise.
* **ViestiWin:** all 6 teams pass in the cumulative table (every time within 2 s, no time for controls not punched),
  also in the leg table and in the file with both tables (12 tables).
* **ViestiWin, leg after a missing control:** the leg time of a control whose previous control has no time is
  printed from the start (R03 control 6: 34:44, R10 control 10), where HkKisaWin prints `-`. Misleading, not a
  calculation error: the program subtracts the time of the previous control, which is 0 when missing.
* **ViestiWin, team heading:** for a team without a final result the heading shows a garbage place number
  (`12548212. 106 Seura06-1`): `sj1` in `EmitHtmlTulos` (`Juk/VEmitHtml.cpp`) is used uninitialised when the team has
  no result yet. A finished team has a result and is not affected.
* **ViestiWin, filter:** the emit split printout lists only teams that pass the *Tulostettavien rajaus*; teams that
  have run only leg 1 are listed only with *Avoimet*. The relay printout has no rank column in this mode (the ranked
  per-leg table, `EmitHtmlOsuus`, is used only when the spread results option is on); it was not tested.
* The relay data of this run is in the t0-relative form (see `RESULTS_SPLIT_PRINT.md`); the HK data is the same as in
  the two-station test.

Not covered: *Molemmat samaan taulukkoon* (HK), the ranked per-leg relay table, class lists with finished teams, the
paper printer, English language.
