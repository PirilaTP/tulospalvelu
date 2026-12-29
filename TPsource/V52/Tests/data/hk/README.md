# Test data of the individual competition (HK)

## Competitions

Two competitions for running the programs, made from the data of real
competitions with `Tests/tools/anonymize_competition.py` (seed 1):

| Directory | What | Competitors |
|---|---|---|
| `kevat2025/` | A Finnish orienteering event of spring 2025 before the start: 52 classes, start times set, everyone open (status `-`). | 1 493 |
| `demo/` | Pekka Pirilä's demo competition after the race: results, splits and 18 emit card readings (`EMIT.DAT`). | 20 |

Both have `KILP.DAT`, `KilpSrj.xml` and `radat1.xml` (courses); `demo/` also has
`EMIT.DAT` and the club list `seurat.csv`.

What the tool changed:
- **Names:** first and last names are drawn from common Finnish names, by the sex the class implies, and no original pair remains.
- **Numbers:** licence and emit card numbers are new and unique. Card numbers change the same way in `KILP.DAT` and `EMIT.DAT`.
- **Event:** the event title and code are replaced.

Clubs, countries, classes, bibs, start times, results and courses are as in the
original. Workstation settings are not included; a test writes the
`laskenta.cfg` it needs.

The data is pseudonymised, not anonymous: because the club, class, bib and start
time of a row are the original ones, a row of `kevat2025/` can be matched to the
real person by anyone who has that event's published start list. The data holds
nothing about a person beyond what such a start list holds (no birth years,
addresses or contact details).

Copy a directory to a working directory before running a program on it; the
programs write to these files.

## Other files

The other files here (`h041_*.xml`, `run1_kilpsrj.xml`) are inputs of single tests.
