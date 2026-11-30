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
| `run-load.ps1` | One run: data, program, optional Caddy, load, report, clean shutdown. |
| `results/` | Reports, named `<label>-<domain>-<variant>-<profile>[-same].md`. |

## Run

Needs: JBang, the GUI programs built (`RADStudio10/build-gui.ps1`), the C++Builder runtime
(default path in `run-load.ps1`), for the proxy profile Caddy 2 and Python (`TP_PYTHON`).
Port 8080 (and 8090 for the proxy) must be free. The program window opens on the desktop.

```powershell
cd TPsource\V52\Tests\load
.\run-load.ps1 -Domain hk -Variant many -Profile direct
.\run-load.ps1 -Domain hk -Variant single -Profile direct -SameClass   # worst case
.\run-load.ps1 -Domain relay -Variant many -Profile proxy -Caddy C:\tools\caddy.exe
```

`-Duration` (default 120 s) and `-Warmup` (10 s) set the length, `-Label` the report name
(default: the git commit). The exit code is 0 when every acceptance limit holds.

## Clients (phase 2)

| Clients | Request | Rate |
|---|---|---|
| 50 | `classes/{class}/standings` (relay `…/legs/{leg}/…`), each its own class; every third with `splits=all`; `If-None-Match` with the last ETag. `-SameClass`: all on the largest class. | 1/s each |
| 5 | `controls/{code}/passings?since=` | 1/s each |
| 5 | `competitors/{bib}` (relay `teams/{bib}/legs/{leg}`), `If-None-Match` | every 2 s |
| 1 | `competitors?name=` | every 5 s |

Not yet: safety (`safety/*`), WebSocket and documents come with phases 3 and 4. The result
stream through the timing connection (V-KUO-2) is not implemented, so the data do not change
during a run: the read models are built once, and the runs measure answering, JSON and the
response cache, not rebuilding under changes.

## Acceptance (V-KUO-5)

`standings` 95th percentile below 200 ms, no errors, and the lock held in one read model build
at most 20 ms (from `/api/v1/status/api`, operations key written by the generator). Memory and
CPU of the program process are reported but not judged.
