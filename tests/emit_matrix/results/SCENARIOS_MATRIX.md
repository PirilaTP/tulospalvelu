# Emit test matrix (normal and double reading, approved and unapproved)

Class H75, original course of 10 controls, punch (unit) codes: 119 165 172 71 75 95 36 45 195 124.
Positions are course positions 1..10. A reader row (250) is always on the card.
Expected = what the code should do; Answer = the answer to the second-card question.

| Id | Bib | Badge | Badge2 reg. | Card 2 badge | Card 1 | Card 2 | D (s) | Answer | Expected end state | Description |
|---|---|---|---|---|---|---|---|---|---|---|
| N01 | 3077 | 970001 | no | - | 1,2,3,4,5,6,7,8,9,10 | - | - | - | approved | Approved: complete card |
| N02 | 3078 | 970002 | no | - | 1,2,3,4,5,6,7,8,9,10 +99 | - | - | - | approved | Approved: complete card plus an extra non-course punch |
| N03 | 3079 | 970003 | no | - | 1,2,3,4,6,7,8,9,10 | - | - | ei | not approved | Unapproved: control 5 missing, second card declined |
| N04 | 3081 | 970004 | no | - | 2,3,4,5,6,7,8,9,10 | - | - | ei | not approved | Unapproved: first control missing, second card declined |
| N05 | 3082 | 970005 | no | - | 1,2,3,4,5,6,7,8,9 | - | - | ei | not approved | Unapproved: last control missing, second card declined |
| N06 | 3084 | 970006 | no | - | 1,2,4,5,6,8,10 | - | - | ei | not approved | Unapproved: controls 3, 7 and 9 missing, second card declined |
| N07 | 3085 | 970007 | no | - | 1,2,3,5,4,6,7,8,9,10 | - | - | ei | not approved | Unapproved: controls 4 and 5 punched in the wrong order |
| N08 | 3086 | 970008 | no | - | blank | - | - | ei | not approved | Unapproved: blank card (no punches) |
| N09 | 3087 | 970009 | no | - | other course | - | - | ei | not approved | Unapproved: punches of another course only |
| D01 | 3088 | 970010 | 980010 | 980010 | 1,2,3,4,5,6,7,8,9,10 | 1,2,3,4,5,6,7,8,9,10 | 4000 | - | approved | Card 1 approved, then a complete card 2 (Badge2 registered) |
| D02 | 3089 | 970011 | no | 990011 | 1,2,3,4,5,6,7,8,9,10 | blank | 4000 | - | approved | Card 1 approved, then a blank card 2 (not registered) |
| D03 | 3090 | 970012 | 980012 | 980012 | 1,2,3,4,6,7,8,9,10 | 1,2,3,4,5,6,7,8,9,10 | 4000 | kylla | approved | Card 2 complete, Badge2 registered |
| D04 | 3091 | 970013 | no | 990013 | 1,2,3,4,6,7,8,9,10 | 1,2,3,4,5,6,7,8,9,10 | 4000 | kylla | approved | Card 2 complete, card 2 badge not registered |
| D05 | 3092 | 970014 | 980014 | 980014 | 1,2,3,4,6,7,8,9,10 | 5 | 4000 | kylla | approved | Card 2 has only the missing control |
| D06 | 3093 | 970015 | no | 990015 | 1,2,3,4,6,7,8,9,10 | 4,5,6 | 4000 | kylla | approved | Card 2 = missing control and both neighbours, not registered |
| D07 | 3094 | 970016 | 980016 | 980016 | 1,2,3,4,6,7,8,9,10 | 5,6 | 4000 | kylla | approved | Card 2 = missing control and the next one |
| D08 | 3095 | 970017 | 980017 | 980017 | 1,2,3,4,6,7,8,9,10 | 3,4,6 | 4000 | kylla | not approved | Card 2 has neighbours only (3,4,6), not the missing control |
| D09 | 3096 | 970018 | no | 990018 | 1,2,3,4,6,7,8,9,10 | blank | 4000 | kylla | not approved | Card 2 blank, not registered |
| D10 | 3097 | 970019 | 980019 | 980019 | 1,2,3,4,6,7,8,9,10 | other course | 4000 | kylla | not approved | Card 2 has controls of another course only |
| D11 | 3098 | 970020 | no | 970020 | 1,2,3,4,6,7,8,9,10 | 1,2,3,4,6,7,8,9,10 | 0 | kylla | not approved | Card 1 read a second time (same badge, same content) |
| D12 | 3099 | 970021 | 980021 | 980021 | 1,2,3,4,6,7,8,9,10 | 4,6,5 | 4000 | kylla | not approved (uncertain) | Card 2 punched 4,6,5 (5 after 6: wrong order) |
| D13 | 3100 | 970022 | 980022 | 980022 | 1,2,4,5,6,8,10 | 1,2,3,4,5,6,7,8,9,10 | 4000 | kylla | approved | Controls 3,7,9 missing, card 2 complete |
| D14 | 3101 | 970023 | no | 990023 | 1,2,4,5,6,8,10 | 3,7,9 | 4000 | kylla | approved | Controls 3,7,9 missing, card 2 has exactly those, not registered |
| D15 | 3102 | 970024 | 980024 | 980024 | 1,2,4,5,6,8,10 | 3,7 | 4000 | kylla | not approved | Controls 3,7,9 missing, card 2 has 3 and 7 only |
| D16 | 3103 | 970025 | no | 990025 | 1,2,4,5,6,8,10 | 3 | 4000 | kylla | not approved | Controls 3,7,9 missing, card 2 has 3 only, not registered |
| D17 | 3104 | 970026 | 980026 | 980026 | 1,2,4,5,6,8,10 | 1,2 | 4000 | kylla | not approved | Controls 3,7,9 missing, card 2 has 1,2 only (nothing useful) |
| D18 | 3105 | 970027 | 980027 | 980027 | 1,2,3,5,4,6,7,8,9,10 | 1,2,3,4,5,6,7,8,9,10 | 4000 | kylla | not approved (uncertain) | Card 1 has 4 and 5 swapped, card 2 complete and in order |
| D19 | 3106 | 970028 | 980028 | 980028 | blank | 1,2,3,4,5,6,7,8,9,10 | 4000 | kylla | approved (uncertain) | Card 1 blank, card 2 complete |
| D20 | 3107 | 970029 | no | 990029 | blank | 1,2,3,4,5 | 4000 | kylla | not approved (uncertain) | Card 1 blank, card 2 has 1..5 only, not registered |
| D21 | 3108 | 970030 | 980030 | 980030 | 2,3,4,5,6,7,8,9,10 | 1,2,3,4,5,6,7,8,9,10 | 4000 | kylla | approved | First control missing, card 2 complete |
| D22 | 3109 | 970031 | no | 990031 | 1,2,3,4,5,6,7,8,9 | 1,2,3,4,5,6,7,8,9,10 | 4000 | kylla | approved | Last control missing, card 2 complete, not registered |
| D23 | 3110 | 970032 | 980032 | 980032 | 1,2,3,4,6,7,8,9,10 | 4,5,6 | 0 | kylla | approved | Control 5 missing, card 2 = 4,5,6, equal clocks (D=0) |
| D24 | 3111 | 970033 | no | 990033 | 1,2,3,4,6,7,8,9,10 | 4,5,6 | 20000 | kylla | approved | Same, card 2 clock 20000 s ahead |
| D25 | 3112 | 970034 | 980034 | 980034 | 1,2,3,4,6,7,8,9,10 | 4,5,6 | -500 | kylla | approved | Same, card 2 clock 500 s behind |
| D26 | 3113 | 970035 | no | 990035 | 1,2,3,4,6,7,8,9,10 | 4,5,6 | 4000 | kylla | approved | Same, card 2 read 30 min after card 1 |
| D27 | 3114 | 970036 | 980036 | 980036 | 1,3,4,6,7,9,10 | 1,2,3,4,5,6,7,8,9,10 | 4000 | kylla | approved | Controls 2,5,8 missing, card 2 complete |
| D28 | 3115 | 970037 | 980037 | 980037 | 1,2,4,5,6,8,9,10 | 2,3,4,6,7,8,9,10 | 4000 | kylla | approved | Card 1 misses 3,7; card 2 misses 1,5 (together complete) |
| D29 | 3116 | 970038 | no | 990038 | 1,2,4,5,6,7,8,9,10 | 1,2,4,5,6,7,8,9,10 | 4000 | kylla | not approved | Card 1 misses 3; card 2 misses 3 too (nothing new) |
| T1 | 3117 | 970039 | no | - | 1,2,3,4,5,6,7,8,9,10 | - | - | - | approved | Trailing record: stays unprocessed (the reader thread needs one record after a card) |
