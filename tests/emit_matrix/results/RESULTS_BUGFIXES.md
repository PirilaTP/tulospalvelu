# Bug fixes after the split-time printout tests (PR #95)

Verified in the running programs (HkKisaWin station B, ViestiWin relay_B), new build.

| # | Fix | File | Result |
|---|---|---|---|
| 1 | HK leg-time table: a leg needs both times, later control punched later; otherwise no time and no rank | Hk/HkEmit.cpp | 7/7 competitors pass |
| 2 | Relay printout heading: no garbage place number | Juk/VEmitHtml.cpp | 6/6 headings OK |
| 3 | Relay leg table: blank cell for a leg after a missing control (was measured from the start) | Juk/VEmitHtml.cpp | R03, R10 blank; checker 12/12 PASS |
| 4 | New-card handler: no repeated empty error box when pros_emit returns 0 | cbHk/UnitEmit.cpp | partly verified (old blank-card trigger not reproduced) |
| 5 | Emit file import form: no crash without a file; message "Avaa ensin tiedosto" | cbTp/UnitEmitFile.cpp | opened/closed 3 times, OK |
| 6 | Second card (registered Badge2) of an already accepted competitor is attached quietly, result unchanged | Hk/HkIV.cpp | accepted result kept (T, 4132 s) |
| 7 | D18: card 2 that disagrees with card 1 about a control (4/5 swapped on card 1) was merged, control 5 twice, result approved | include/emitmerge.h (+ `kerrat` in Hk/HkEmit.cpp, Juk/VEmit.cpp) | HkKisaWin: message "Toiselta kortilta ei loytynyt puuttuvia rasteja"; competitor stays not approved (esitys); card 1 record unchanged; card 2 stored as its own record; unit tests 246/246 |
