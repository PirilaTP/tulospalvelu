# tulospalvelu MCP server

MCP (Model Context Protocol) server for the REST API of HkKisaWin and ViestiWin. An AI assistant
(for example Claude or a VS Code agent) uses the competition data through it as tools: standings,
passings at a control, expected arrivals, comparisons and result lists. Plan and decisions:
`doc/rest-api-toteutus.md` chapter 15.

The server is a client of the REST API, through the Caddy reverse proxy like the other
applications. It keeps no data of its own and computes no ranks or times.

**State (version 0.1.0, step 1 of 15.8):** read-only tools, resources, the stdio transport and
`--check`. Not yet: the event tool over WebSocket (step 2), data entry (step 3) and the Streamable
HTTP transport (step 4). Settings for them are refused with a message.

| Path | Content |
|---|---|
| `tulospalvelu_mcp/` | the server: `config` (settings), `api` (HTTP client), `catalog` (which operations are tools), `tools` (tools from the OpenAPI description), `server` (start-up check, tools, resources) |
| `tulospalvelu-mcp.example.toml` | example settings with comments |
| `requirements.lock` | exact versions of all dependencies with hashes |
| `tests/test_server.py` | unit tests against a fake API (no program needed) |
| `tests/live_check.py` | manual check against a running test competition |
| `tools/lukitse.py` | writes `requirements.lock` |

## Install

Python 3.11 or newer.

```
python -m venv C:\tulospalvelu-mcp\venv
C:\tulospalvelu-mcp\venv\Scripts\python -m pip install --require-hashes -r mcp\requirements.lock
C:\tulospalvelu-mcp\venv\Scripts\python -m pip install --no-deps .\mcp
```

## API keys

Add a key of its own for every MCP use to `restapi.xml` (15.10.2). `client_id` starts with `mcp-`,
`expires` is always set and the role is the smallest that is needed:

```xml
<key client_id="mcp-kuuluttaja" description="MCP: kuuluttajan avustaja"
     sha256="..." roles="commentator" expires="2027-06-30"/>
```

Put the key itself in a file of one line (for example `C:\tulospalvelu-mcp\lukuavain.txt`) that
only you can read. The key is never written in the settings file, in the MCP client's settings,
in answers or in logs.

## Settings

Copy `tulospalvelu-mcp.example.toml` to `tulospalvelu-mcp.toml` and set at least `[api] base_url`
and `key_file`. Check before the competition:

```
C:\tulospalvelu-mcp\venv\Scripts\python -I -m tulospalvelu_mcp --config C:\tulospalvelu-mcp\tulospalvelu-mcp.toml --check
```

`--check` prints the program, its version, the key's roles, the tool groups and the tools, and
returns 0 only when every group in `[tools] groups` could be used.

## MCP client

For clients that start the server themselves over stdio (Claude Desktop and Claude Code use this
form; VS Code uses the key `servers`):

```json
{
  "mcpServers": {
    "tulospalvelu": {
      "command": "C:/tulospalvelu-mcp/venv/Scripts/python.exe",
      "args": ["-I", "-m", "tulospalvelu_mcp", "--config", "C:/tulospalvelu-mcp/tulospalvelu-mcp.toml"]
    }
  }
}
```

Do not put the key in the client's settings (not in `env` either).

## Data protection

The assistant sees what the key's role allows (publicity rules V-JUL-2, V-JUL-3 apply). Names,
clubs and other texts go to the AI service the assistant uses; the organiser must know which
service that is (15.7).

## Tests

```
python -I -m unittest discover -s mcp/tests
python -I mcp/tests/live_check.py --config <tulospalvelu-mcp.toml>
```

The unit tests make the tools from the repository's own `doc/api/gen/openapi.json` and need the
dependencies of `requirements.lock`.
