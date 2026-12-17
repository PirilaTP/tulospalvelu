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

## Checks

- The program serves the same `openapi.json` as `doc/api/gen/` (the validated one), and
  `/api/docs` is the page generated from the descriptions.
- Every response: documented status code and media type; JSON bodies against the schema;
  fields the description does not list are warnings.
- Errors: 401 without a key, 403 with the wrong role, 404 unknown class, 400 invalid parameter
  and operation of the other competition type, 304 with `If-None-Match`.
- WebSocket: upgrade, `hello` and `subscribed` against `asyncapi.json`.
- Every operation of the competition type answers with success at least once; known gaps
  (`KNOWN_GAPS` in `contract.py`) are warnings.
