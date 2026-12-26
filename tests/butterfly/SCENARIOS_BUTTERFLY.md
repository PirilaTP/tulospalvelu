# Butterfly course test (issue #95, second badge merge)

Class H75 course changed to a butterfly: control codes 77 151 170 155 151 146 84 80 56 100 444 (151 is visited twice, positions 2 and 5). Unit codes: 119 165 172 71 165 75 95 36 45 195 124.
Positions are course positions 1..11. Reader row (250) is always there.
Expectations are from reading the code and from the unit tests, not from running the program.

| Id | Bib | Badge | Badge2 reg. | Card 2 badge | Card 1 positions | Card 2 positions | D (s) | Expected |
|---|---|---|---|---|---|---|---|---|
| F0 | 3077 | 940001 | 950001 | - | 1,2,3,4,5,6,7,8,9,10,11 | - | - | OK. No second-card question, no report. |
| F1 | 3078 | 940002 | 950002 | 950002 | 1,2,3,4,6,7,8,9,10,11 | 1,2,3,4,5,6,7,8,9,10,11 | 4000 | Merged OK, no report. (before the fix: stayed rejected, 151 counted as already present) |
| F2 | 3079 | 940003 | no | 960003 | 1,3,4,5,6,7,8,9,10,11 | 1,2,3,4,5,6,7,8,9,10,11 | 4000 | Merged OK, no report. (before the fix: stayed rejected) |
| F3 | 3081 | 940004 | 950004 | 950004 | 1,3,4,6,7,8,9,10,11 | 1,2,3,4,5,6,7,8,9,10,11 | 4000 | Merged OK, no report. |
| F4 | 3082 | 940005 | no | 960005 | 1,2,3,4,6,7,8,9,10,11 | 4,5,6 | 4000 | Merged OK, no report. Shift comes from 155 and 146. |
| F5 | 3084 | 940006 | 950006 | 950006 | 1,3,4,5,6,7,8,9,10,11 | 1,2,3 | 4000 | Merged OK, no report. 151 on card 2 is far in time from card 1 visit at pos 5 -> a different visit. |
| F6 | 3085 | 940007 | no | 960007 | 1,2,3,4,6,7,8,9,10,11 | 5 | 4000 | LIMIT: cannot be told from the first visit (no other anchor): probably rejected, ONE report after card 2. |
| F7 | 3086 | 940008 | 950008 | 950008 | 1,2,3,5,6,7,8,9,10,11 | 1,2,3,4,5,6,7,8,9,10,11 | 4000 | Merged OK, no report. Regression: both 151 visits are matched one to one. |
| F8 | 3087 | 940009 | 950009 | 950009 | 1,2,3,4,6,7,8,9,10,11 | 1,2,3,4,6,7,8,9,10,11 | 4000 | Card 2 adds nothing: rejected, ONE report after card 2, and no extra copy record. |
| T1 | 3088 | 940010 | 950010 | - | 1,2,3,4,5,6,7,8,9,10,11 | - | - | Never processed. |

Use: start HkKisaWin.exe in this folder (L1.cfg: KAKSITUNN, COMAUTORAP=H), open the emit check form,
"Lue tietoja tiedostosta", pick gen\emit_butterfly.dat. Answer Kyllae to every second-card question.
The last record (T1) stays unprocessed on purpose. Restore the clean competitor file with KILP_before.DAT.
