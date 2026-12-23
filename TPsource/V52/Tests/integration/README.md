# Integration tests: workstations in Docker containers

Several HkMaali workstations, each in a container of its own, run a competition
together and exchange data over UDP, as the machines of a competition office do.
A test is a user story: something is done on one workstation as a user does it,
with keys, and checked on another, from its screen or from its `KILP.DAT`.

```sh
cd TPsource/V52
python3 -I -m unittest discover -s Tests/integration -v
```

Needs Docker and Python 3 (standard library). The first run builds the image
`tulospalvelu-it:dev` from this source tree (`Dockerfile`; build context
`TPsource/V52`, filtered by `TPsource/V52/.dockerignore`), about a minute; later
runs reuse its layers. `TP_IT_IMAGE` and `TP_IT_TIMEOUT` (seconds, default 20)
override the image name and the wait for a screen text.

## Stories (`test_two_workstations.py`)

Two workstations, A and B, on the spring 2025 competition
(`Tests/data/hk/kevat2025`, 1 493 competitors, start times, everyone open):

| Test | Story |
|---|---|
| `test_new_competitor_and_card_change` | A adds a competitor (K)orjaukset, L)isää); B gets the record. B changes the emit card number (K)orjaa); A gets it. |
| `test_finish_time` | A records a finish time (L)askenta); B gets the result. |
| `test_catch_up_after_restart` | B is closed; A changes a card number; B gets it after it is started again. |

## Writing a test (`screens.py`)

A test says what the user does, in the program's own words, and what another
workstation should then have:

```python
kilpno = self.a.main_menu().corrections().add(
    Sukunimi='Mäkelä', Etunimi='Säde', Seura='Rasti-Jyry', Seuralyh='Jyry',
    Maa='FIN', Sarja='D21A')
self.b.eventually(kilpno, surname='Mäkelä', club='Rasti-Jyry')
```

- Each class in `screens.py` is one screen of HkMaali: it waits until the screen is
  shown (its title) and has a method per thing the user does there.
- Form fields are named by their labels on the screen. A form moves between
  fields with Enter in a fixed order (`COMPETITOR_FIELDS`). On the way, the active
  field is checked from the screen, where the program marks it with underscores;
  if the form has changed, the test fails and says which field it expected.
- `eventually(kilpno, badge=...)` waits until a workstation's `KILP.DAT` has the
  competitor with those values (attributes of `kilpdat.Competitor`).

To add a user action, add a method to the screen where the user does it, or a
new screen class; the test then uses it in one line.

## How it works (`workstation.py`)

- **One container per workstation.** A `Network` is a Docker network of its own
  for one test. Each `Workstation` gets a copy of the competition and a
  `laskenta.cfg` with one UDP connection per peer (`yhteysN=udp:...`, `lähemitN`).
  The containers are removed after the test.
- **Fixed addresses.** Peers are named by IP address in `laskenta.cfg`. HkMaali
  resolves a peer's name only once, when it starts (`com/WinUDP.cpp`,
  `openportUDP`), and Docker's name service knows only containers that are
  running. A workstation started before its peer would never find the peer by
  name. The same holds outside the tests: a peer's name must resolve when the
  program starts.
- **Keys and screen.** The program runs with the stdio console back end
  (`posix/README.md`). Keys go to its standard input (`docker start -ai`); its
  screen is the file `TP_CONSOLE_DUMP`, read with `docker exec`. `expect` waits
  for a text on the screen and `wait_for` for a condition. No test step waits a
  fixed time for a result.
- **What was stored.** `kilpdat.py` reads competitors from `KILP.DAT` (names,
  club, card, status, result).
- **No bind mounts.** Files go in with `docker cp` and out with `docker exec`, so
  the tests also run where the Docker daemon is on another host (Docker in Docker,
  CI).

## More workstations

Give each workstation its peers: `Workstation(net, 'c', COMPETITION, peers=['a'])`,
with `'c'` among A's peers. Each connection uses a port of its own.
