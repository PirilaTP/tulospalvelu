# REST API contract test

Checks the responses of a running HkKisaWin or ViestiWin against `doc/api/gen/openapi.json` and
`asyncapi.json`, directly and through the Caddy proxy. Requirements V-TST-2 and V-PRX-9 in
`doc/rest-api-vaatimukset.md`; status and results in `doc/rest-api-toteutus.md` 12.12.2.

| File | Purpose |
|---|---|
| `contract.py` | The checks against one base URL (Python 3.8+ with the locked description tools, `doc/api/tools/requirements.lock`). |
| `run-contract.ps1` | One run: test data (`Tests/load/GenerateLoadData.java`), program, Caddy, `contract.py` in both profiles, clean shutdown. |
| `results/` | Local reports `<label>-<domain>-<profile>.md`; not in version control. |

## Run

Needs: JBang, the GUI programs built (`RADStudio10/build-gui.ps1`), the C++Builder runtime,
Python (`TP_PYTHON`) with the locked tools, Caddy 2 and the printer "Microsoft Print to PDF".
Ports 8080 and 8090 must be free. The program window opens on the desktop.

```powershell
cd TPsource\V52\Tests\contract
.\run-contract.ps1 -Domain hk -Caddy C:\tools\caddy.exe
.\run-contract.ps1 -Domain relay -Caddy C:\tools\caddy.exe
.\run-contract.ps1 -Domain hk -NoProxy
```

The exit code is 0 when every check passed. `contract.py` can also be run against a program that
is already running:

```powershell
python -I contract.py --base http://127.0.0.1:8080 --domain hk --safety-key K --ops-key K
```

Data entry (phase 5) is checked only with `--entry-key K` (a key with the role `entry`). It changes
the competition: DNS is marked and reopened, a start time is moved by 10 s and back, a card is
changed and back, a shooting penalty is set and back, and in a relay the runner of a leg is
renamed and back, through the program's own save path.
The run returns every competitor it touched to its first state; a competitor without a card
keeps the test card (the API cannot remove a card). `run-contract.ps1` generates the test
competition with 4 shootings per class or leg (HK: a biathlon competition) and writes
`entry.enabled`, `entry.source = primary`, `entry.operations = dns,start_time,badge,penalties,runner`
and such a key into its `restapi.xml`. Do not use it against a real competition.

## Checks

- The program serves the same `openapi.json` as `doc/api/gen/` (the validated one), and
  `/api/docs` is the page generated from the descriptions.
- Every response: documented status code and media type; JSON bodies against the schema;
  fields the description does not list are warnings.
- Errors: 401 without a key, 403 with the wrong role, 404 unknown class, 400 invalid parameter
  and operation of the other competition type, 304 with `If-None-Match`.
- WebSocket: upgrade, `hello` and `subscribed` against `asyncapi.json`.
- Data entry with `--entry-key`: DNS mark, repeat, reopen, 409 on a competitor with a time,
  `If-Match` (412), invalid body (400), force without the right (403), no key (401), wrong role
  (403), unknown bib (404), the batch operation and the audit entry. Start time (individual
  competition): `GET .../start-time` with the record's ETag, 428 without `If-Match`, 412 with a
  wrong or old one, 400 invalid time, 403 wrong role, a change and its undo (422 instead if the
  class is not an interval start), and the audit entry. Card: a new card and the same again
  (`changed` false), 412 with a wrong `If-Match`, 409 `card_in_use` naming the holder when the
  card is set on another competitor or leg, 400, 403 (role, force), back to the old card, and
  the audit entry; 409 `readout_exists` is a warning (the competitor's card has been read).
  Penalties: `GET .../penalties` with the record's ETag, 428 without `If-Match` on the whole
  table, 422 for a wrong length or shooting number, 403 wrong role, one shooting changed without
  `If-Match`, the table restored, and the audit entry. Without shootings only the 422 answers
  are checked (a warning).
  Runner (relay): 400 empty body, 422 too long and unsupported character, 403 wrong role, a
  new name with a Finnish letter, club and license, the same again (`changed` false), 412 with a
  wrong `If-Match`, back to the old values, and the audit entry.
- Every operation of the competition type answers with success at least once; known gaps
  (`KNOWN_GAPS` in `contract.py`) are warnings.

## Two programs: API computer and main computer

`run-replica.ps1` checks data entry on an API computer that is a copy of the main computer
(requirements V-VKA-1..5, V-SYO-23). Both programs run on this computer, linked by the program's
own UDP data transfer:

```powershell
.\run-replica.ps1 -Domain hk
.\run-replica.ps1 -Domain relay
```

The competition is generated once and copied to `%LOCALAPPDATA%\tulospalvelu-dev\replica\<domain>\`
`primary` (API on 8081, `entry.source = primary`, `KONE=PK`, `YHTEYS1=UDP:15911:127.0.0.1:15912`)
and `replica` (API on 8080, `entry.source = replica`, `KONE=RK`, `YHTEYS1=UDP:15912:127.0.0.1:15911`).
`replica.py` runs four phases:

- `sync`, both running: `ping` answers `connected: true`; a penalty and a DNS mark (relay: also a
  runner's first name) made on the replica appear on the primary, and a penalty made on the
  primary appears on the replica; the delays are printed; the replica's audit log has the entries.
- `down`, the primary closed: the first entry is taken (nothing waited, decision 151) and queued;
  `max_stale_s` + 2 s later the next one is refused with 503 `stale_replica`, `ping` answers
  `connected: false`, and the refused value was not stored.
- `up`, the primary started again (the script answers yes to its question about keeping
  `COMFILE`): the queued entry arrives on the primary, the link is in use again, and a new entry
  goes through.
- `undo`: everything back, checked on both computers.

Needs JBang, the GUI programs, the C++Builder runtime and Python 3 (standard library only).
