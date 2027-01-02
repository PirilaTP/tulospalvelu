"""Reads and checks tulospalvelu-mcp.toml (doc/rest-api-toteutus.md 15.10.3).

An unknown key or a value of the wrong type is an error: a typing mistake must
not silently fall back to a default. Keys are never read from this file, only
from the file or environment variable it names.
"""

from __future__ import annotations

import os
import stat
import sys
import tomllib
from dataclasses import dataclass, field
from urllib.parse import urlsplit

# Tool groups (15.3). "events" and "entry" come in later steps of 15.8.
READ_GROUPS = ("competition", "standings", "results", "safety", "operations")
LATER_GROUPS = ("events", "entry")
ENTRY_OPERATIONS = ("dns", "start_time", "badge", "penalties", "penalty_laps", "runner")
EVENT_TYPES = ("passing", "status", "correction", "start_change", "punch", "penalty",
               "competitor_update", "new_leader", "top_n", "vip_passing")


class ConfigError(Exception):
    """The settings are not valid; the message says which key and why."""


@dataclass
class ApiSettings:
    base_url: str = ""
    key_file: str = ""
    key_env: str = ""
    ca_file: str = ""
    timeout_s: float = 10.0
    max_retry_wait_s: float = 30.0
    application: str = "any"


@dataclass
class ServerSettings:
    transport: str = "stdio"
    name: str = "tulospalvelu"
    bind: str = "127.0.0.1"
    allow_remote_bind: bool = False
    port: int = 8765
    path: str = "/mcp"
    tokens_file: str = ""
    allowed_origins: list[str] = field(default_factory=list)


@dataclass
class ToolSettings:
    groups: list[str] = field(default_factory=lambda: ["competition", "standings", "results"])
    exclude: list[str] = field(default_factory=list)
    compact: bool = True
    max_rows: int = 100


@dataclass
class EventSettings:
    enabled: bool = False
    types: list[str] = field(default_factory=lambda: ["passing", "status", "new_leader", "top_n", "vip_passing"])
    classes: list[str] = field(default_factory=list)
    controls: list[str] = field(default_factory=list)
    top_n: int = 3
    buffer: int = 5000
    max_wait_s: float = 25.0


@dataclass
class EntrySettings:
    enabled: bool = False
    key_file: str = ""
    operations: list[str] = field(default_factory=list)
    confirm: str = "elicit"
    require_connected: bool = True


@dataclass
class LogSettings:
    file: str = ""
    level: str = "info"


@dataclass
class Settings:
    api: ApiSettings = field(default_factory=ApiSettings)
    server: ServerSettings = field(default_factory=ServerSettings)
    tools: ToolSettings = field(default_factory=ToolSettings)
    events: EventSettings = field(default_factory=EventSettings)
    entry: EntrySettings = field(default_factory=EntrySettings)
    log: LogSettings = field(default_factory=LogSettings)
    source: str = ""          # path of the settings file (for messages)


_SECTIONS = {"api": ApiSettings, "server": ServerSettings, "tools": ToolSettings,
             "events": EventSettings, "entry": EntrySettings, "log": LogSettings}


def _check_type(section: str, key: str, value, default):
    where = "[%s] %s" % (section, key)
    if isinstance(default, bool):
        if not isinstance(value, bool):
            raise ConfigError("%s: expected true or false" % where)
        return value
    if isinstance(default, float):
        if isinstance(value, bool) or not isinstance(value, (int, float)):
            raise ConfigError("%s: expected a number" % where)
        return float(value)
    if isinstance(default, int):
        if isinstance(value, bool) or not isinstance(value, int):
            raise ConfigError("%s: expected an integer" % where)
        return value
    if isinstance(default, str):
        if not isinstance(value, str):
            raise ConfigError("%s: expected a string" % where)
        return value
    if isinstance(default, list):
        if not isinstance(value, list) or not all(isinstance(x, str) for x in value):
            raise ConfigError("%s: expected a list of strings" % where)
        return list(value)
    raise ConfigError("%s: unsupported value" % where)


def parse(data: dict, source: str = "", base_dir: str = "") -> Settings:
    """Settings from the parsed TOML document; relative paths are taken from base_dir."""
    s = Settings(source=source)
    for name, value in data.items():
        if name not in _SECTIONS:
            raise ConfigError("unknown section [%s]" % name)
        if not isinstance(value, dict):
            raise ConfigError("[%s] must be a table" % name)
        obj = getattr(s, name)
        for key, v in value.items():
            if key not in obj.__dataclass_fields__:
                raise ConfigError("[%s]: unknown key %s" % (name, key))
            setattr(obj, key, _check_type(name, key, v, getattr(obj, key)))
    for obj, key in ((s.api, "key_file"), (s.api, "ca_file"), (s.server, "tokens_file"),
                     (s.entry, "key_file"), (s.log, "file")):
        p = getattr(obj, key)
        if p and base_dir and not os.path.isabs(p):
            setattr(obj, key, os.path.normpath(os.path.join(base_dir, p)))
    validate(s)
    return s


def load(path: str) -> Settings:
    try:
        with open(path, "rb") as f:
            data = tomllib.load(f)
    except OSError as e:
        raise ConfigError("cannot read %s: %s" % (path, e.strerror or e)) from None
    except tomllib.TOMLDecodeError as e:
        raise ConfigError("%s: %s" % (path, e)) from None
    return parse(data, path, os.path.dirname(os.path.abspath(path)))


def _in(where: str, value, allowed):
    if value not in allowed:
        raise ConfigError("%s: %r is not one of %s" % (where, value, ", ".join(allowed)))


def validate(s: Settings) -> None:
    a = s.api
    if not a.base_url:
        raise ConfigError("[api] base_url is required")
    u = urlsplit(a.base_url)
    if u.scheme not in ("https", "http") or not u.hostname:
        raise ConfigError("[api] base_url: expected https://host or http://127.0.0.1")
    if u.path not in ("", "/") or u.query or u.fragment:
        raise ConfigError("[api] base_url: no path, query or fragment (the server adds /api/...)")
    if u.scheme == "http" and u.hostname not in ("127.0.0.1", "localhost", "::1"):
        raise ConfigError("[api] base_url: plain http only to this machine; the key would travel unencrypted")
    if bool(a.key_file) == bool(a.key_env):
        raise ConfigError("[api] give exactly one of key_file and key_env")
    if a.timeout_s <= 0 or a.max_retry_wait_s < 0:
        raise ConfigError("[api] timeout_s must be > 0 and max_retry_wait_s >= 0")
    _in("[api] application", a.application, ("any", "HkKisaWin", "ViestiWin"))

    v = s.server
    _in("[server] transport", v.transport, ("stdio", "http"))
    if v.transport == "http":
        raise ConfigError("[server] transport = \"http\" is not implemented yet (doc/rest-api-toteutus.md 15.8/4)")
    if not 1 <= v.port <= 65535:
        raise ConfigError("[server] port: 1..65535")
    if not v.path.startswith("/"):
        raise ConfigError("[server] path must start with /")

    t = s.tools
    for g in t.groups:
        if g in LATER_GROUPS:
            raise ConfigError("[tools] groups: %r is not implemented yet (doc/rest-api-toteutus.md 15.8)" % g)
        _in("[tools] groups", g, READ_GROUPS)
    if not t.groups:
        raise ConfigError("[tools] groups must not be empty")
    if not 1 <= t.max_rows <= 10000:
        raise ConfigError("[tools] max_rows: 1..10000")

    e = s.events
    if e.enabled:
        raise ConfigError("[events] enabled = true is not implemented yet (doc/rest-api-toteutus.md 15.8/2)")
    for x in e.types:
        _in("[events] types", x, EVENT_TYPES)
    if not 1 <= e.top_n <= 50:
        raise ConfigError("[events] top_n: 1..50")

    n = s.entry
    if n.enabled:
        raise ConfigError("[entry] enabled = true is not implemented yet (doc/rest-api-toteutus.md 15.8/3)")
    for x in n.operations:
        _in("[entry] operations", x, ENTRY_OPERATIONS)
    _in("[entry] confirm", n.confirm, ("elicit", "client"))

    _in("[log] level", s.log.level, ("error", "warning", "info", "debug"))


def read_key(path: str = "", env: str = "", what: str = "key") -> tuple[str, list[str]]:
    """The key from a file (one line) or an environment variable, and warnings.

    The key itself is never put into a message.
    """
    warnings: list[str] = []
    if env:
        k = os.environ.get(env, "").strip()
        if not k:
            raise ConfigError("%s: environment variable %s is not set or empty" % (what, env))
        return k, warnings
    try:
        with open(path, encoding="utf-8-sig") as f:
            lines = [x.strip() for x in f.read().splitlines() if x.strip()]
    except OSError as e:
        raise ConfigError("%s: cannot read %s: %s" % (what, path, e.strerror or e)) from None
    if len(lines) != 1:
        raise ConfigError("%s: %s must hold exactly one non-empty line" % (what, path))
    warnings += check_private(path, what)
    return lines[0], warnings


def check_private(path: str, what: str) -> list[str]:
    """POSIX: error if others can read the file. Windows: a warning (ACLs are not checked here)."""
    if sys.platform == "win32":
        return []
    mode = os.stat(path).st_mode
    if mode & (stat.S_IRGRP | stat.S_IROTH | stat.S_IWGRP | stat.S_IWOTH):
        raise ConfigError("%s: %s can be read or written by others (chmod 600)" % (what, path))
    return []
