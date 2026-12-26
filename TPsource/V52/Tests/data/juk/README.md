# Test data of the relay (Viesti)

## Competition

`smviesti2026/` is a relay competition for running the programs, made from the
public IOF XML 3.0 start list and result list of the Finnish relay
championships of 2026 (`startlist_2026_smvie_iof.xml` and
`results_2026_smvie_iof.xml` at https://online.tulospalvelu.fi/tulokset-new/xml/)
with `Tests/tools/make_relay_competition.py` (seed 1):

| | |
|---|---|
| Classes | 22 (H21, D21, H20 … D70), all with 3 legs |
| Teams | 653, as before the start: no times, every leg open (status `-`) |
| Runners | 1 859; 100 legs have no runner yet, as in the original start list (runner order not given) |
| Intermediate points | 2 per leg: controls every course variant of the leg visits |

Files:
- `KilpSrj.xml`: classes, legs, leg lengths (from the result list's courses),
  intermediate points with their control codes and estimated distances, class
  start times.
- `KILP.DAT`: the teams (relay record, 636 bytes: 3 legs, 2 intermediate points).
- `leg_results.csv`: what happened in the real race, per bib and leg, without
  names: status (OK, DidNotStart, DidNotFinish, Disqualified), leg time and the
  times at the two intermediate points, in seconds. For simulating the race.

What the tool changed:
- **Names:** first and last names are drawn from common Finnish names, by the
  sex the class implies, and no original pair remains.
- **Cards:** emit card numbers are new and unique.
- **Event:** the event title and code are replaced (`TESTIVIESTI`).

Clubs, team names and numbers, bibs, classes, runner order, start times and
courses are as in the original. The data is pseudonymised, not anonymous: a team
can be matched with the published start list, which holds the same people.

Opened with ViestiMaali (Linux build, `TPsource/V52/Makefile`): the main menu
shows 1 959 legs registered (653 × 3), and a team's corrections screen shows the
class, club, team number, class start and the three runners with their cards.

Copy the directory to a working directory before running a program on it; the
programs write to these files.

## Other files

The other files here (`h002_*.srj`, `h042_*.xml`) are inputs of single tests.
