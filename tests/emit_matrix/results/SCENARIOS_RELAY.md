# Relay emit test matrix (leg 1 of 12 teams, class PARN, start 11:00:00)

Course A: controls 101 102 103 104 105 106 107 108 109 110. Rows are 1-based rows of emit_relay.dat for the file import form.

| Id | Bib | Badge | Badge2 reg. | Card 2 badge | Card 1 | Card 2 | Rows | Answer | Expected | Description |
|---|---|---|---|---|---|---|---|---|---|---|
| R01 | 101 | 970001 | no | - | 1,2,3,4,5,6,7,8,9,10 | - | 1 | - | approved | One card, complete |
| R02 | 102 | 970002 | no | - | 1,2,3,4,5,6,7,8,9,10 +99 | - | 2 | - | approved | One card, complete plus an extra non-course punch |
| R03 | 103 | 970003 | no | - | 1,2,3,4,6,7,8,9,10 | - | 3 | ei | not approved | One card, control 5 missing, second card declined |
| R04 | 104 | 970004 | no | - | 2,3,4,5,6,7,8,9,10 | - | 4 | ei | not approved | One card, first control missing, second card declined |
| R05 | 105 | 970005 | no | - | blank | - | 5 | ei | not approved | One card, blank, second card declined |
| R06 | 106 | 970006 | 980006 | 980006 | 1,2,3,4,6,7,8,9,10 | 1,2,3,4,5,6,7,8,9,10 | 6-7 | kylla | approved | Control 5 missing, card 2 complete, Badge2 registered |
| R07 | 107 | 970007 | no | 990007 | 1,2,3,4,6,7,8,9,10 | 1,2,3,4,5,6,7,8,9,10 | 8-9 | kylla | approved | Control 5 missing, card 2 complete, card 2 not registered |
| R08 | 108 | 970008 | 980008 | 980008 | 1,2,3,4,6,7,8,9,10 | 5 | 10-11 | kylla | approved | Control 5 missing, card 2 has only control 5 |
| R09 | 109 | 970009 | 980009 | 980009 | 1,2,4,5,6,8,10 | 1,2,3,4,5,6,7,8,9,10 | 12-13 | kylla | approved | Controls 3,7,9 missing, card 2 complete |
| R10 | 110 | 970010 | 980010 | 980010 | 1,2,4,5,6,8,10 | 3,7 | 14-15 | kylla | not approved | Controls 3,7,9 missing, card 2 has 3 and 7 only |
| R11 | 111 | 970011 | no | 990011 | 2,3,4,5,6,7,8,9,10 | 1,2,3,4,5,6,7,8,9,10 | 16-17 | kylla | approved | First control missing, card 2 complete, not registered |
| R12 | 112 | 970012 | 980012 | 980012 | blank | 1,2,3,4,5,6,7,8,9,10 | 18-19 | kylla | approved | Card 1 blank, card 2 complete |
| T1 | 101 | 970001 | no | - | 1,2,3,4,5,6,7,8,9,10 | - | 20 | - | approved | Trailing record: stays unprocessed (the reader thread needs one record after a card) |
