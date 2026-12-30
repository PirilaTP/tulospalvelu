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
| `app/<name>/` | Web applications, one directory each: `cis` (commentator: standings, passings live over WebSocket, competitors, search; Finnish UI), `dashboard` (Competition Status Dashboard: safety picture, role safety; Finnish UI; optional IP restriction in the Caddyfile), `awards` (prize ceremony: result list link per class and whether the top 3 / top 10 are known; role public; Finnish UI), `penalties` (biathlon shooting range: misses of each shooting by bib, individual competition or relay leg; role entry with the operation penalties; Finnish UI), `penalty-laps` (penalty loop: laps skied by bib, one at a time or several in one entry, and a list of misses and laps by competitor; role entry with the operation penalty_laps; individual competition: laps are kept in the API computer's local lap log only, relay: in the leg record; Finnish UI), `dns` (start: mark competitors not started by bib, one at a time or as a list, and undo; role entry with the operation dns; Finnish UI; can be shared over Cloudflare Tunnel or ngrok through a restricted listener, docs-site/docs/rest-api/etakaytto.md), `badge` (card change by bib; names the holder of a card in use; role entry with the operation badge; Finnish UI), `stream-overlay` (1920x1080 video overlay of an online control: competition time, then the latest passings with the gap to the first and the running time from the first; adjustable delay to match the video; settings in the query string, a setup page builds the address; role commentator; Finnish UI) and `mobile-status` (the example for new applications) |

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

Result pages of the program's automatic output file are served under `/results/` when the
environment variable `TULOSPALVELU_RESULTS_DIR` points to the folder the program writes them to
(a folder of its own, never the competition folder). Only HTML, XML, CSS and image files are
served, and there is no directory listing: `/results/` shows `index.html` of that folder.

The full deployment guide (Finnish), including Caddy as a Windows service and the firewall check
before the competition: `doc/api/deploy/README.md` in the source repository.

Caddy checks the program every 10 seconds (`/api/health`). If Caddy starts before the program, or
the program restarts, `/api/...` answers `503` until the next successful check, at most about
10 seconds. The applications retry by themselves.

Keep the users' network separate from the timing network: only Caddy may be reachable from the
users' network (requirement V-SEC-6).

## Where the API runs and what to know

- Run the API on its own computer, not on the main timing computer and not on a timing
  workstation (requirement V-SEC-6, K2). Nothing in the program prevents starting it elsewhere:
  the separation rests on this instruction and on the network setup.
- Without a `<server>` setting the API listens on 127.0.0.1 only, and a request without a key
  gets only the role `public` (K33). Opening it wider is a choice in `restapi.xml`; the program
  then writes `warning open_api ...` to `restapi.log` at start-up.
- In this version the API shows the program's own data: `source.mode` is always `local` and
  `last_update` is always the current time. If the connection from the main computer is lost,
  the answers do not show it (V-API-10). Check the connection in the program itself.
- `restapi.log` is limited to 10 MB plus one backup (`restapi.log.1`); the size, the path and
  the number of 4xx lines per minute are settings of `<log>` (`doc/api/deploy/restapi.xml`).

## Update

Unpack the new package over the old directory. Your own `Caddyfile` changes must be made again
(compare with the new file). Applications that you installed yourself (directories under `app/`
that are not in the package) are not touched.

## Add an application

Copy its directory to `app/`. See the developer guide at `/developer/#apps`.
