# More second-card scenarios on two linked HkKisaWin stations (new build, fresh competition)

Fresh identical competition on both stations (generated with `gen_emit_matrix.py`), cards read on B from the
import form, files of the peer A compared with `compare_stations.py`.

| Id | Case | Reader B | Peer A | Verdict |
|---|---|---|---|---|
| D04 | Control 5 missing, card 2 complete, Badge2 NOT registered (Emit-muutokset, Tallenna) | T, 2726 s, 970013/990013, 3 emit records | same | SAME |
| D19 | Card 1 blank, card 2 complete, Badge2 registered | T, 2856 s, 970028/980028, 3 emit records | same | SAME |
| D01 | Card 1 approved, then card 2 (registered Badge2): quiet attach | T, 2935 s, 970010/980010, 2 emit records | same result and badges, 1 emit record | DIFF (by design) |

* D01: the peer gets the competitor (result, both badges) but not the emit record of card 2, because the quiet
  attach stores card 2 locally and does not send it. Candidate follow-up: send it too if the peer should hold
  every card read.
* Fix 4 (repeated error box): in D19 the exact error "Kortin 970028 maaliaikaa ei pystytty maaraamaan" (blank
  card 1 of a registered competitor) appeared once; after OK the second-card question followed, no repetition.
  Also N08-style (badge already attached to a vacant place) and a fresh unknown blank card: no repetition.
* Not run on two stations: the other D scenarios, and the relay with legs 2+ and parallel legs.

## The next card read belongs to another competitor (HkKisaWin, two stations, 10 s build)

Competitor 1 = D05 (Pelkonen, 3092, card 970014, control 5 missing, Badge2 980014 registered), competitor 2 = N01
(Mustonen, 3077, card 970001, complete). Screenshots: `results/screenshots/other_competitor_1..4_*.png`.

1. Card 970014 read: question "Luetaanko kilpailijan seuraava kortti?" - Yes; the wait button "Peru toisen kortin
   odotus" appears.
2. Card 970001 (competitor 2) read next: message "Kortti kuuluu toiselle kilpailijalle - toista korttia ei
   kaytetty, odotus jatkuu."; competitor 2 is processed normally (T, 00.48.52); the wait button stays.
3. Card 980014 (competitor 1's real second card) read: "Puuttuvat rastit taydennetty toiselta kortilta - tulos OK"
   (T, 00.36.47).
4. `compare_stations.py` N01 SAME, D05 SAME; `verify_emit_matrix.py` N01 PASS, D05 PASS.

Note: an attempt with D03 first hit "Kortin 970012 kilpailijalla 3090 jo tarkastusmerkinta tai vastaavaa rataa ei
loytynyt" and read the card onto a vacant place (competitor 3090 of this data set was already in a state the
program rejects; not investigated), so D05 was used instead.
