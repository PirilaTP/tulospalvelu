# Emit split-time report printing (leimausraportti), HkKisaWin and ViestiWin

The report of the emit form ("Tulosta leimausraportti") was printed to Microsoft Print to PDF (no paper printer),
the PDFs were read with PyMuPDF (word positions, rebuilt into rows) and every row was compared with the true punch
times of the scenario (`verify_split_print.py`). Columns of the report: control no., control code, emit code,
Time (m.ss since the start) and Leg time (m.ss). Tolerance +-2 s. One row per punched control; the rows of controls
that were not punched (on any card used) must have no time; for a not approved card the row number is in
parentheses and the rows follow the punch order.

## HkKisaWin (station B of the two-station test, build with the F1/F2 fixes)

### D01 - Complete card (approved); card 2 of an approved card goes to a vacant place

```
pos  time      true      leg       true leg  ok
1    5.12      311       5.12      311       ok
2    11.24     683       6.12      372       ok
3    17.14     1033      5.50      350       ok
4    21.59     1318      4.45      285       ok
5    24.32     1471      2.33      153       ok
6    30.30     1829      5.58      358       ok
7    36.23     2182      5.53      353       ok
8    41.43     2502      5.20      320       ok
9    45.14     2713      3.31      211       ok
10   48.55     2934      3.41      221       ok
hk D01: PASS
```

### D03 - Control 5 missing + card 2 complete (merged)

```
pos  time      true      leg       true leg  ok
1    5.32      332       5.32      332       ok
2    9.50      590       4.18      258       ok
3    13.54     834       4.04      244       ok
4    18.03     1083      4.09      249       ok
5    24.59     1500      6.56      417       ok
6    31.04     1864      6.05      364       ok
7    33.45     2025      2.41      161       ok
8    36.22     2182      2.37      157       ok
9    41.51     2511      5.29      329       ok
10   46.16     2776      4.25      265       ok
hk D03: PASS
```

### D05 - Control 5 missing + card 2 only control 5 (merged)

```
pos  time      true      leg       true leg  ok
1    2.49      169       2.49      169       ok
2    8.34      514       5.45      345       ok
3    11.54     714       3.20      200       ok
4    16.04     964       4.10      250       ok
5    18.41     1121      2.37      157       ok
6    21.26     1286      2.45      165       ok
7    25.19     1519      3.53      233       ok
8    28.02     1682      2.43      163       ok
9    32.10     1930      4.08      248       ok
10   36.47     2207      4.37      277       ok
hk D05: PASS
```

### D07 - Control 5 missing + card 2 controls 5,6 (merged)

```
pos  time      true      leg       true leg  ok
1    4.37      276       4.37      276       ok
2    8.42      521       4.05      245       ok
3    13.26     805       4.44      284       ok
4    18.39     1118      5.13      313       ok
5    21.47     1307      3.08      189       ok
6    24.55     1494      3.08      187       ok
7    30.17     1816      5.22      322       ok
8    33.21     2000      3.04      184       ok
9    36.42     2201      3.21      201       ok
10   40.15     2414      3.33      213       ok
hk D07: PASS
```

### D13 - Controls 3,7,9 missing + card 2 complete (merged)

```
pos  time      true      leg       true leg  ok
1    6.18      377       6.18      377       ok
2    11.49     708       5.31      331       ok
3    15.20     920       3.31      212       ok
4    22.11     1330      6.51      410       ok
5    27.13     1632      5.02      302       ok
6    30.36     1835      3.23      203       ok
7    34.12     2052      3.36      217       ok
8    36.55     2214      2.43      162       ok
9    43.43     2623      6.48      409       ok
10   49.44     2983      6.01      360       ok
hk D13: PASS
```

### N06 - Controls 3,7,9 missing, not approved (second card declined)

```
pos  time      true      leg       true leg  ok
1    5.58      358       5.58      358       ok
2    12.56     776       6.58      418       ok
4    24.42     1482      11.46     706       ok
5    27.41     1661      2.59      179       ok
6    30.14     1814      2.33      153       ok
8    38.32     2312      8.18      498       ok
10   48.27     2907      9.55      595       ok
hk N06: PASS
```

### N07 - Controls 4,5 punched in the wrong order, not approved

```
pos  time      true      leg       true leg  ok
1    5.33      332       5.33      332       ok
2    8.16      495       2.43      163       ok
3    14.06     845       5.50      350       ok
5    16.39     998       2.33      153       ok
4    20.17     1216      3.38      218       ok
6    27.05     1624      6.48      408       ok
7    33.57     2036      6.52      412       ok
8    40.06     2405      6.09      369       ok
9    44.35     2674      4.29      269       ok
10   49.02     2941      4.27      267       ok
hk N07: PASS
```


## ViestiWin (station B of the relay test, build with the position index and F2 port)

### R01 - Complete card, approved

```
pos  time      true      leg       true leg  ok
1    11.27     626       11.27     626       leg ok, time +61 s
2    16.48     947       5.21      321       leg ok, time +61 s
3    19.34     1113      2.46      166       leg ok, time +61 s
4    23.19     1338      3.45      225       leg ok, time +61 s
5    29.30     1709      6.11      371       leg ok, time +61 s
6    35.56     2095      6.26      386       leg ok, time +61 s
7    39.54     2333      3.58      238       leg ok, time +61 s
8    46.16     2715      6.22      382       leg ok, time +61 s
9    51.50     3049      5.34      334       leg ok, time +61 s
10   58.35     3454      6.45      405       leg ok, time +61 s
relay R01: PASS (leg times right; the "Time" column is shifted by a constant +61 s)
```

### R03 - Control 5 missing, not approved

```
pos  time      true      leg       true leg  ok
1    11.17     591       11.17     591       leg ok, time +86 s
2    16.44     918       5.27      327       leg ok, time +86 s
3    20.27     1141      3.43      223       leg ok, time +86 s
4    26.10     1484      5.43      343       leg ok, time +86 s
6    36.10     2084      10.00     600       leg ok, time +86 s
7    39.12     2266      3.02      182       leg ok, time +86 s
8    45.46     2660      6.34      394       leg ok, time +86 s
9    48.34     2828      2.48      168       leg ok, time +86 s
10   51.20     2994      2.46      166       leg ok, time +86 s
relay R03: PASS (leg times right; the "Time" column is shifted by a constant +86 s)
```

### R09 - Controls 3,7,9 missing + card 2 complete (merged)

```
pos  time      true      leg       true leg  ok
1    12.42     689       12.42     689       leg ok, time +73 s
2    18.49     1056      6.07      367       leg ok, time +73 s
3    25.11     1437      6.22      381       leg ok, time +74 s
4    30.34     1761      5.23      324       leg ok, time +73 s
5    35.12     2039      4.38      278       leg ok, time +73 s
6    39.30     2297      4.18      258       leg ok, time +73 s
7    45.14     2640      5.44      343       leg ok, time +74 s
8    49.56     2923      4.42      283       leg ok, time +73 s
9    52.35     3081      2.39      158       leg ok, time +74 s
10   55.29     3256      2.54      175       leg ok, time +73 s
relay R09: PASS (leg times right; the "Time" column is shifted by a constant +73 s)
```

### R12 - Card 1 blank + card 2 complete (merged; finish time set by the F2 port)

```
pos  time      true      leg       true leg  ok
1    12.33     641       12.33     641       leg ok, time +112 s
2    18.00     967       5.27      326       leg ok, time +113 s
3    23.07     1275      5.07      308       leg ok, time +112 s
4    29.28     1655      6.21      380       leg ok, time +113 s
5    33.00     1868      3.32      213       leg ok, time +112 s
6    36.14     2061      3.14      193       leg ok, time +113 s
7    43.07     2475      6.53      414       leg ok, time +112 s
8    48.13     2780      5.06      305       leg ok, time +113 s
9    53.55     3123      5.42      343       leg ok, time +112 s
10   59.40     3467      5.45      344       leg ok, time +113 s
relay R12: PASS (leg times right; the "Time" column is shifted by a constant +112 s)
```

## Findings

* **HkKisaWin:** all 7 printed reports are right: every printed time and leg time is within 2 s of the true value,
  including the merged records (the report prints the merged record after a second card), the card with controls
  missing (rows of missing controls are left out) and the card with controls 4 and 5 swapped (rows in punch order).
* **ViestiWin, leg times:** the leg times (Rastivali) of all 4 printed reports are right (also across missing
  controls, and for the merged cards).
* **ViestiWin, the "Aika" column and the Tulos line - cause found: test data, not the program.** ViestiWin keeps
  times relative to `t0` = 12:00 (`int t0 = 12` in `Juk/VGlobals.cpp`, no setting for it; class starts, card read
  times and finish times are stored as clock - t0). The relay test kit wrote the card read time and the finish time
  of the emit records as absolute times (right for HkKisaWin, where t0 = 0). In `haeennakko`
  (`Juk/VEmit.cpp`) the start time (t0-relative) and the card read time (absolute) were then in different frames,
  the result came out more than 12 h and the guard `if (enn > 12 h) enn = 0` returned 0: the report printed the time
  since the card clock zero (constant +61, +86, +73, +112 s, the clock offset of each test card, `Nollaus 0`), and
  the result line was 12 h too high (`12.57.35` for 0:57:35). Rerun with the emit records written relative to t0
  (`gen_relay_matrix.py <src> <out> 13 12`: race at 13:00, t0 subtracted from the read and finish times): the form
  shows Maali 13.57.35, Tulos 00.57.35 and the first row -60 s, and the printed report of R01 is exact (every time and
  leg time within 2 s, offset 0). A race that starts at 11:00 and crosses 12:00 gave the same shift as one at
  13:00, so crossing noon is not the cause. The earlier relay results (two-station test, R01-R12) are not affected:
  the merge uses card clocks and time differences, and the finish time is derived from the control times. Not a
  defect of the program; worth knowing: the emit file import of ViestiWin does not convert times, so a file made for
  HkKisaWin cannot be imported as it is.
* **F2 in the relay report:** R12 prints the result 12.57.48 (the finish time was set from card 2), before the port the form showed
  00.00.00 (the report itself was not printed before the port).
* **HkKisaWin loop:** reading a blank card that stays as the last record (970008 here, 970005 earlier) makes the same
  error dialog ("Kortin ... maalikarkea ei pystytty maarittamaan") reappear after every OK until the process is
  killed; in ViestiWin the same error is followed by the second-card question. Not fixed here.

Not covered: the other 30 HK and 8 relay scenarios were not printed; printing of the summary/split lists
(`Valiaikatuloste`), the compact report format (`emitsivu = -1`), English language, a paper printer.
