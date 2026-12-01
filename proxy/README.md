# tulospalvelu proxy package

Caddy configuration, application portal, developer guide and web applications for the REST API of
HkKisaWin and ViestiWin (requirements `doc/rest-api-vaatimukset.md` 9.6, V-PRX-19..26).
This package is distributed separately from the programs as `tulospalvelu-proxy-<version>.zip`.
It does not contain Caddy, the programs or any API keys.

| Path | Content |
|---|---|
| `Caddyfile` | Caddy configuration: `/api` to the program, `/portal/`, `/developer/`, `/app/` |
| `portal/` | Application portal, built by Caddy from `app/*/app.json` on every request |
| `developer/` | Developer guide: REST and WebSocket API, access rights, adding an application |
| `app/<name>/` | Web applications, one directory each: `cis` (commentator: standings, passings live over WebSocket, competitors, search; Finnish UI), `dashboard` (Competition Status Dashboard: safety picture, role safety; Finnish UI; optional IP restriction in the Caddyfile) and `mobile-status` (the example for new applications) |

## Install

1. Download Caddy 2 for Windows from <https://caddyserver.com/download> (tested: 2.11.9) and put
   `caddy.exe` in a folder of your choice.
2. Unpack this package on the API machine, e.g. `C:\tulospalvelu-proxy\`.
3. In `Caddyfile`, replace `USER_NETWORK_ADDRESS` with the API machine's address in the user
   network (two places).
4. Start HkKisaWin or ViestiWin with `RESTAPI=1` and a `restapi.xml` that has
   `bind_address="127.0.0.1"`, `port="8080"` and `trusted_proxies="127.0.0.1"`
   (example: `doc/api/deploy/restapi.xml` in the source repository).
5. Start Caddy in the package directory:

   ```
   cd C:\tulospalvelu-proxy
   caddy run --config Caddyfile
   ```

   If Caddy runs somewhere else (e.g. as a Windows service), set the environment variable
   `TULOSPALVELU_PROXY_ROOT=C:\tulospalvelu-proxy`.
6. Open `http://<address>/` in a browser: it opens the portal.

Caddy checks the program every 10 seconds (`/api/health`). If Caddy starts before the program, or
the program restarts, `/api/...` answers `503` until the next successful check, at most about
10 seconds. The applications retry by themselves.

Keep the users' network separate from the timing network: only Caddy may be reachable from the
users' network (requirement V-SEC-6).

## Update

Unpack the new package over the old directory. Your own `Caddyfile` changes must be made again
(compare with the new file). Applications that you installed yourself (directories under `app/`
that are not in the package) are not touched.

## Add an application

Copy its directory to `app/`. See the developer guide at `/developer/#apps`.
