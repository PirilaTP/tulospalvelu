"""The MCP server: start-up check, tools and resources (doc/rest-api-toteutus.md 15.2-15.4, 15.10.4)."""

from __future__ import annotations

import json
import logging
import ssl
from dataclasses import dataclass, field
from typing import Any

import mcp_types as types
from mcp.server import Server

from . import __version__
from .api import ApiClient, ApiError
from .catalog import GROUPS, ROLE_PROBES, SERVER_INSTRUCTIONS, expand_roles
from .config import ConfigError, Settings, read_key
from .tools import ToolSpec, build_tools, call_tool

log = logging.getLogger("tulospalvelu_mcp")

SUPPORTED_API_MAJOR = "1"

# Resources change seldom; they are cached with ETag (15.4).
RESOURCES = (
    ("tulospalvelu://competition", "competition", "Competition: name, date, stages, sport.", "/api/v1/competition"),
    ("tulospalvelu://classes", "classes", "Classes with distances, start types and entry counts.", "/api/v1/classes"),
    ("tulospalvelu://controls", "controls", "Controls and the classes that use them.", "/api/v1/controls"),
    ("tulospalvelu://openapi.json", "openapi", "The REST API description the tools are made from.",
     "/api/v1/openapi.json"),
)


class StartupError(Exception):
    """The server cannot start: wrong program, wrong API version, bad key or no connection."""


@dataclass
class Startup:
    application: str = ""
    app_version: str = ""
    api_version: str = ""
    roles: set[str] = field(default_factory=set)
    groups: list[str] = field(default_factory=list)
    tools: list[ToolSpec] = field(default_factory=list)
    warnings: list[str] = field(default_factory=list)

    def summary(self) -> dict[str, Any]:
        return {"application": self.application, "app_version": self.app_version,
                "api_version": self.api_version, "roles": sorted(self.roles), "groups": self.groups,
                "tools": [t.name for t in self.tools], "warnings": self.warnings}


def make_api(settings: Settings, transport=None) -> tuple[ApiClient, list[str]]:
    key, warnings = read_key(settings.api.key_file, settings.api.key_env, "[api] key")
    verify: Any = True
    if settings.api.ca_file:
        try:
            verify = ssl.create_default_context(cafile=settings.api.ca_file)
        except (OSError, ssl.SSLError) as e:
            raise ConfigError("[api] ca_file: %s" % e) from None
    api = ApiClient(settings.api.base_url, key, timeout_s=settings.api.timeout_s,
                    max_retry_wait_s=settings.api.max_retry_wait_s, verify=verify, transport=transport)
    return api, warnings


async def startup(api: ApiClient, settings: Settings) -> Startup:
    st = Startup()
    try:
        v = await api.get("/api/version")
    except ApiError as e:
        raise StartupError("cannot reach the API at %s: %s" % (settings.api.base_url, e)) from None
    if not v.ok or not isinstance(v.data, dict):
        raise StartupError("/api/version: %s" % v.error_text())
    st.application = str(v.data.get("application") or "")
    st.app_version = str(v.data.get("app_build") or v.data.get("app_version") or "")
    st.api_version = str(v.data.get("api_version") or "")
    if st.api_version.split(".")[0] != SUPPORTED_API_MAJOR:
        raise StartupError("API version %s is not supported (need %s.x)" % (st.api_version, SUPPORTED_API_MAJOR))
    want = settings.api.application
    if want != "any" and st.application != want:
        raise StartupError("the API belongs to %s, the settings say %s" % (st.application or "?", want))

    for role, path in ROLE_PROBES.items():
        try:
            r = await api.get(path)
        except ApiError as e:
            raise StartupError("role check %s: %s" % (role, e)) from None
        if r.status == 401:
            raise StartupError("the API does not accept the key (HTTP 401)")
        if r.status != 403:
            st.roles.add(role)
    st.roles = expand_roles(st.roles)

    o = await api.get("/api/v1/openapi.json", cache=True)
    if not o.ok or not isinstance(o.data, dict):
        raise StartupError("/api/v1/openapi.json: %s" % o.error_text())
    specs, warnings = build_tools(o.data, settings.tools.groups, st.roles, settings.tools.exclude)
    st.warnings += warnings
    for group in settings.tools.groups:
        got = [s for s in specs if s.group == group]
        if not got:
            st.warnings.append("group %s: the key's roles (%s) allow none of its tools; left out"
                               % (group, ", ".join(sorted(st.roles)) or "none"))
        else:
            st.groups.append(group)
            missing = [op for op in GROUPS[group] if op not in {s.name for s in got}
                       and op not in settings.tools.exclude]
            if missing:
                st.warnings.append("group %s: %d tools need another role: %s"
                                   % (group, len(missing), ", ".join(missing)))
    st.tools = specs
    return st


def build_server(api: ApiClient, settings: Settings, st: Startup) -> Server:
    by_name = {s.name: s for s in st.tools}
    instructions = SERVER_INSTRUCTIONS + "\nProgram: %s %s." % (st.application, st.app_version)

    async def list_tools(ctx, params) -> types.ListToolsResult:
        return types.ListToolsResult(tools=[s.tool for s in st.tools])

    async def call(ctx, params: types.CallToolRequestParams) -> types.CallToolResult:
        spec = by_name.get(params.name)
        if spec is None:
            return types.CallToolResult(content=[types.TextContent(type="text", text="unknown tool %s" % params.name)],
                                        is_error=True)
        log.info("tool %s", spec.name)
        return await call_tool(api, spec, dict(params.arguments or {}), compact_default=settings.tools.compact,
                               max_rows=settings.tools.max_rows)

    async def list_resources(ctx, params) -> types.ListResourcesResult:
        return types.ListResourcesResult(resources=[
            types.Resource(uri=uri, name=name, description=desc, mime_type="application/json")
            for uri, name, desc, _ in RESOURCES])

    async def read_resource(ctx, params: types.ReadResourceRequestParams) -> types.ReadResourceResult:
        for uri, _, _, path in RESOURCES:
            if str(params.uri) == uri:
                try:
                    r = await api.get(path, cache=True)
                except ApiError as e:
                    raise ValueError(str(e)) from None
                if not r.ok:
                    raise ValueError(r.error_text())
                text = json.dumps(r.data, ensure_ascii=False, separators=(",", ":"))
                return types.ReadResourceResult(contents=[
                    types.TextResourceContents(uri=uri, mime_type="application/json", text=text)])
        raise ValueError("unknown resource %s" % params.uri)

    return Server(settings.server.name, version=__version__, title="Tulospalvelu",
                  description="Sports timekeeping REST API (HkKisaWin, ViestiWin) as MCP tools.",
                  instructions=instructions, on_list_tools=list_tools, on_call_tool=call,
                  on_list_resources=list_resources, on_read_resource=read_resource)
