# Relay emit test: two linked ViestiWin stations (UDP on 127.0.0.1)

Two ViestiWin stations (build of 457da4d: position index in `emit_taydennys`) linked with
`YHTEYS1=UDP:15961/127.0.0.1:15962` (and the mirror) and `LAHEMIT1`, `KAKSITUNN`, `EMIT`. Cards were read on
station B from `emit_relay.dat` (12 scenarios, leg 1 of 12 teams of class PARN, course A of 10 controls,
leg start 11:00:00) through the emit file import; the files of the peer A were compared afterwards
(`compare_relay_stations.py C:/Temp/relay_B C:/Temp/relay_A`). The relay program shows times relative to
t0 = 12:00:00.

| Id | reader finish | peer finish | reader badges | peer badges | reader emit recs | peer emit recs | reader controls | peer controls | Verdict |
|---|---|---|---|---|---|---|---|---|---|
| R01 | 43055000 | 43055000 | 1970001/0 | 1970001/0 | 1 | 1 | 1,2,3,4,5,6,7,8,9,10 | 1,2,3,4,5,6,7,8,9,10 | SAME |
| R02 | 42619000 | 42619000 | 1970002/0 | 1970002/0 | 1 | 1 | 1,2,3,4,5,6,7,8,9,10 | 1,2,3,4,5,6,7,8,9,10 | SAME |
| R03 | 42594000 | 42594000 | 1970003/0 | 1970003/0 | 1 | 1 | 1,2,3,4,6,7,8,9,10 | 1,2,3,4,6,7,8,9,10 | SAME |
| R04 | 42857000 | 42857000 | 1970004/0 | 1970004/0 | 1 | 1 | 2,3,4,5,6,7,8,9,10 | 2,3,4,5,6,7,8,9,10 | SAME |
| R05 | -86400000 | -86400000 | 1970005/0 | 1970005/0 | 1 | 1 | - | - | SAME |
| R06 | 42513000 | 42513000 | 1970006/980006 | 1970006/980006 | 3 | 3 | 1,2,3,4,5,6,7,8,9,10 | 1,2,3,4,5,6,7,8,9,10 | SAME |
| R07 | 42720000 | 42720000 | 1970007/990007 | 1970007/990007 | 3 | 3 | 1,2,3,4,5,6,7,8,9,10 | 1,2,3,4,5,6,7,8,9,10 | SAME |
| R08 | 42578000 | 42578000 | 1970008/980008 | 1970008/980008 | 3 | 3 | 1,2,3,4,5,6,7,8,9,10 | 1,2,3,4,5,6,7,8,9,10 | SAME |
| R09 | 42856000 | 42856000 | 1970009/980009 | 1970009/980009 | 3 | 3 | 1,2,3,4,5,6,7,8,9,10 | 1,2,3,4,5,6,7,8,9,10 | SAME |
| R10 | 43153000 | 43153000 | 1970010/980010 | 1970010/980010 | 3 | 3 | 1,2,3,4,5,6,7,8,10 | 1,2,3,4,5,6,7,8,10 | SAME |
| R11 | 42558000 | 42558000 | 1970011/990011 | 1970011/990011 | 3 | 3 | 1,2,3,4,5,6,7,8,9,10 | 1,2,3,4,5,6,7,8,9,10 | SAME |
| R12 | -86400000 | -86400000 | 1970012/980012 | 1970012/980012 | 3 | 3 | 1,2,3,4,5,6,7,8,9,10 | 1,2,3,4,5,6,7,8,9,10 | SAME |

SAME 12, DIFF 0, NOT SENT 0

Status on the reader (seen in the form): R01 approved; R02 approved (extra punch 99 flagged); R03 not approved; R04 not approved; R05 not approved (finish control error, then question); R06 approved; R07 approved (card 2 attached as Badge2 via Emit-muutokset); R08 approved; R09 approved; R10 not approved (3 and 7 filled, 9 missing); R11 approved (card 2 attached as Badge2); R12 approved, but NO finish time and result 00.00.00

Controls in the final emit record equal the expected set in all 12 scenarios.

## Findings

* The link carries card 1, card 2, the merged record and the finish time of the leg to the peer in all 12
  scenarios (SAME 12). The merged record needs the position index fix (emit_taydennys, 457da4d); a run of the
  relay with the earlier build was not made, so for the relay this is shown for the fixed build only.
* R12 (card 1 blank, card 2 complete), before the F2 port: the leg is approved (Tark.) but has no finish time and the result is
  00.00.00 on both stations. The same defect as F2 of the HK program; F2 was fixed for HK only
  (`lue_toinen_badge` in `Hk/HkEmit.cpp`), not for `Juk/VEmit.cpp`. Card 1 blank gives the error
  "Maalikarkea ei pystytty maarittamaan" before the second-card question; OK leads to the question.
* The error above also appears for R05 (blank, one card); it is not a loop, the question follows.
* The relay program does not know the HK key `PAIVA=1` in `L1.cfg` ("Tuntematon parametri").

## R12 rerun with the F2 port (relay)

`lue_toinen_badge` in `Juk/VEmit.cpp` now sets the finish time of the leg from the merged card, when the course
finishes on a control (`maalilaji` 4) and the leg has none (as `ProsEmitMaali`, without asking). Rerun on two
stations from clean data (reader B, peer A), rows 18-19 of `emit_relay.dat`:

| Id | reader finish | peer finish | reader badges | peer badges | emit recs (reader/peer) | controls | Verdict |
|---|---|---|---|---|---|---|---|
| R12 | 43068000 | 43068000 | 1970012/980012 | 1970012/980012 | 3 / 3 | 1-10 / 1-10 | SAME |

Message on the reader: "Puuttuvat rastit taydennetty toiselta kortilta - tulos OK. Maaliaika maaritetty toisen
kortin maalileimasta." The finish time 11:57:48 is the time of control 10 on card 2 (true punch time 11:57:47,
card 2 clock jitter +1 s). Only R12 was rerun; R01-R11 were not repeated with this build.

Not covered: leg 2 and later legs, parallel legs, other classes, card clock variants, the wrong order case,
the case of an already approved first card, the relay before the fix.
