# REST API load test

Simulates end users (commentators, spectators with CIS-like clients) against the REST API of
HkKisaWin or ViestiWin, directly or through the Caddy proxy. Requirements V-KUO-1..7, V-PRX-9
and V-SUO-2 in `doc/rest-api-vaatimukset.md`; status and results in `doc/rest-api-toteutus.md`
9.10. Java scripts run with [JBang](https://www.jbang.dev/) (Java 21, no other dependencies);
the program itself gets no new dependencies.

| File | Purpose |
|---|---|
| `GenerateLoadData.java` | Writes a competition folder: 3000 competitors (HK) or 3000 teams with 3 legs (relay), 10 split points, 100 classes or one class (V-KUO-1). `KILP.DAT` is written in the program's own record format. |
| `LoadTest.java` | The clients and the measurements; writes a Markdown report. |
| `ResultStream.java` | Result stream (V-KUO-2): a timing station that sends split and finish times, corrections and status changes to the program over its own UDP workstation protocol. |
| `run-load.ps1` | One run: data, program, optional Caddy, optional result stream, load, report, clean shutdown. |
| `replay-results.py` | Replay of a finished HK competition (section below): start state without results, the original results sent over UDP in race order, comparison with the original. Python 3.8+, no packages. |
| `run-replay.ps1` | One replay: start state, program, optional Caddy, replay, check; leaves the program running for viewing. |
| `results/` | Local reports, named `<label>-<domain>-<variant>-<profile>[-same][-stream].md`; the stream adds `…-results.md`. Not in version control: the tracked values (requirement V-KUO-9) and the findings of each run are written into `doc/rest-api-toteutus.md`. |

## Run

Needs: JBang, the GUI programs built (`RADStudio10/build-gui.ps1`), the C++Builder runtime
(default path in `run-load.ps1`), for the proxy profile Caddy 2 and Python (`TP_PYTHON`).
Port 8080 (and 8090 for the proxy) must be free. The program window opens on the desktop.

```powershell
cd TPsource\V52\Tests\load
.\run-load.ps1 -Domain hk -Variant many -Profile direct
.\run-load.ps1 -Domain hk -Variant single -Profile direct -SameClass   # worst case
.\run-load.ps1 -Domain relay -Variant many -Profile proxy -Caddy C:\tools\caddy.exe
.\run-load.ps1 -Domain hk -Variant single -Profile direct -SameClass -Stream   # with results
.\run-load.ps1 -Domain hk -Variant single -NoApi                               # stream baseline
```

`-Duration` (default 120 s) and `-Warmup` (10 s) set the length, `-Label` the report name
(default: the git commit). The exit code is 0 when every acceptance limit holds.

## Clients (phases 2 and 3)

| Clients | Request | Rate |
|---|---|---|
| 50 | `classes/{class}/standings` (relay `…/legs/{leg}/…`), each its own class; every third with `splits=all`; `If-None-Match` with the last ETag. `-SameClass`: all on the largest class. | 1/s each |
| 5 | `controls/{code}/passings?since=` | 1/s each |
| 5 | `competitors/{bib}` (relay `teams/{bib}/legs/{leg}`), `If-None-Match` | every 2 s |
| 1 | `competitors?name=` | every 5 s |
| 5 | `safety/summary`; in a relay every other request `safety/changeover` (role safety, key written by the generator) | 1/s each |
| 10 | WebSocket `/api/v1/ws`, each subscribed to one control (the finish and the controls in turn, type `passing`); counts events, gaps and closes | as events come |
| 5 | result list of a random class (relay: class and leg; `-SameClass`: the largest class) as HTML, JSON or PDF (V-KUO-3a) | every 10 s each |
| 1 | `results/iof.xml` of the whole competition | every 60 s |

A document answer counts as cached when its `X-Result-Version` was already returned for the same
path. The report checks the limits of V-KUO-5a with the build and lock times of `status/api`
(`documents`). These are maxima over all classes, so the limits follow the largest class: the PDF
limit is 10 s instead of 5 s when it has over 1000 entries (decision 140), and in a relay with
such a class and `-Stream` the PDF capture may hold the lock 63 ms instead of 50 ms (decision 141).
`-NoDocuments` leaves the document clients out (report `...-nodocs`) for a
comparison. The PDF lists need the printer "Microsoft Print to PDF". Run on mains power: on
battery the times of one run can be several times longer.

Without `-Stream` the data do not change during a run: the read models are built once, and the
run measures answering, JSON and the caches only.

## Result stream (`-Stream`, V-KUO-2)

`GenerateLoadData.java --udp-port 15901` adds `YHTEYS1=UDPI:15901:AUTO` to `laskenta.cfg`: a
receive-only workstation connection. `ResultStream.java` reads the state of the race from
`KILP.DAT` and acts as a finish-line machine on that connection (frame, checksum, ALKUT and
stop-and-wait acknowledgement as in `doc/arkkitehtuuri/tiedonsiirto.md`). The program saves
each packet through its normal receive path, so change hooks, event log and read models see
real saves.

| Schedule | Rate |
|---|---|
| steady | `-StreamRate` (20/s) for the whole run |
| burst (mass finish) | `-BurstRate` (100/s) for `-BurstLength` (60) s, starting 30 s into the measurement |

About 90 % of the saves are new split or finish times, 5 % corrections of an earlier time and
5 % status changes (DNF). HK sends `VAIN_TULOST` packets; the relay sends `VAIN_TULOST` and
`TARKT`. The stream report gives, per phase, the achieved rate, how far it fell behind the
schedule, the acknowledgement delay (send to ACK, retries after NAK included) and the
visibility delay (send until the passing is in `controls/all/passings`, polled every 50 ms)
and the WebSocket delay (send until the passing arrives on a WebSocket subscribed to all passings
and corrections; V-WS-5, limit 500 ms; it includes the UDP transfer and the save, so it is an
upper bound). A run fails when a time save never becomes visible over REST or the WebSocket.

Once everyone has finished, the stream keeps sending corrections of earlier times (and so
changes finish times by a few seconds) until `--duration` ends: that keeps the rate steady for
measurements. For a demonstration give `--stop-when-finished` to `ResultStream.java`: the stream
then ends as soon as nobody is left on the course.

`-NoApi` is the baseline: the same stream without `RESTAPI` and without clients, so that the
acknowledgement delays with and without the API can be compared (V-KUO-4).

The program accepts one packet at a time: the receive thread answers NAK while the single
inbound slot is taken, and `tarkcom` empties the slot after a pause when it finds it empty
(HK 50 ms, relay 15 ms). The achieved rate is therefore limited by the program, not by the
tool; the reports show it.

## Replay of a competition (`run-replay.ps1`)

Plays the results of a real, finished HK competition again into HkKisaWin, so that the race
can be followed through the REST API and its applications (CIS, mobile status) at a chosen
speed: for trying out the applications, demonstrations and manual testing of the API with
real names, classes and time distributions. It is not a measurement; the load test above is.

```powershell
cd TPsource\V52\Tests\load
.\run-replay.ps1 -Source C:\data\my-race -Minutes 10                      # API on 8080
.\run-replay.ps1 -Source C:\data\my-race -Minutes 10 -Proxy -Caddy C:\tools\caddy.exe
.\run-replay.ps1 -Source C:\data\my-race -Minutes 1 -Quiet -Close        # quick check
```

`-Source` is the folder of the finished competition: `KILP.DAT` and `KilpSrj.xml` are needed,
other `*.xml` files (courses) are copied too. The source folder is only read. Needs the GUI
programs built, the C++Builder runtime (`-RuntimePath`), Python 3.8+ (`-Python`, `TP_PYTHON` or
the `py` launcher) and for `-Proxy` Caddy 2. Ports 8080, 15901 (`-UdpPort`) and with `-Proxy`
8090 must be free.

The run:

1. `replay-results.py prepare` writes the start state into `-Folder` (default
   `%LOCALAPPDATA%\tulospalvelu-dev\replay`, recreated on every run): `KILP.DAT` with every split
   and finish time and place cleared, and the status marks T (accepted), K (did not finish) and
   H (disqualified) set back to `-`. Other marks, such as E (did not start), are kept because
   they are not race events. Entries, classes, start times and cards stay as they are.
   `laskenta.cfg` gets `RESTAPI=1`, `YHTEYS1=UDPI:15901:AUTO` (receive only) and, when the
   source has `EMIT.DAT`, `LÄHEMIT1=I` (card readings from that connection), `restapi.xml`
   allows `public` without a key and has two fixed test keys, `replay-cis` (role commentator,
   CIS) and `replay-safety` (role safety, dashboard), and `Init.cfg` opens the competition.
2. HkKisaWin starts in that folder. With `-Proxy` the proxy package runs in Caddy on
   `127.0.0.1:8090`: CIS at `/app/cis/`, mobile status at `/app/mobile-status/`, portal at
   `/portal/`. The API is also on `http://127.0.0.1:8080/api/v1/`.
3. `replay-results.py send` sends the results of `-Source` as `VAIN_TULOST` packets, as a
   finish-line machine would (same protocol as `ResultStream.java`): split and finish times at
   race time start + result, and T 60 s, H 120 s and K 300 s of race time after the
   competitor's last time. Card readings of `EMIT.DAT` (`EMIT<n>.DAT` for stage n) are sent
   as `EMITT` packets, one record each, at their original read time (field `kirjaus`, usually
   10-120 s after the finish), as a card reading station would; `--no-emit` leaves them out.
   The race is compressed into `-Minutes`; the log shows each save with its race clock
   (t0 = 12 h, `--t0`).
4. `replay-results.py check` compares the times and status marks of the program's `KILP.DAT`
   with `-Source`, and that every card reading (card, bib) of the source is in the program's
   `EMIT.DAT`; the exit code is 0 when they are equal.

The program and Caddy are left running for viewing; close HkKisaWin from its window (or give
`-Close`). `-Stage` selects the stage of a multi-stage competition (the program must have the
same stage active).

The steps can also be run separately, for example to replay into a program started by hand:

```powershell
python replay-results.py prepare --src C:\data\my-race --out C:\temp\replay
# start HkKisaWin in C:\temp\replay (Init.cfg opens the competition)
python replay-results.py send --src C:\data\my-race --minutes 10
python replay-results.py check --src C:\data\my-race --out C:\temp\replay
```

If the program does not acknowledge a save within `--limit` seconds (default 10), `send`
starts a new connection (ALKUT) and sends it again; if that fails too, it stops and prints
the `--skip` value that continues from that save. Only HK data are supported (a relay
`KilpSrj.xml` is rejected). Times on the API use the competition date; estimates
that compare with the computer clock (running time of competitors on the course) therefore
do not match the replayed race clock.

## Acceptance (V-KUO-5)

`standings` 95th percentile below 200 ms, `safety/summary` below 300 ms, no errors, the lock
held in one read model build (class models and the competition model) at most 20 ms (from
`/api/v1/status/api`, operations key written by the generator), and every WebSocket client
subscribed and not closed by the server. With `-Stream` the stream report adds the WebSocket
delay (95 % below 500 ms). Memory and CPU of the program process are reported but not judged.
