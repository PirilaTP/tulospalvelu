"""MCP tools made from the OpenAPI description (doc/rest-api-toteutus.md 15.3, 15.10.4)."""

from __future__ import annotations

import copy
import json
import logging
from dataclasses import dataclass, field
from typing import Any
from urllib.parse import quote

import mcp_types as types

from .api import ApiClient, ApiError
from .catalog import FIXED_PARAMS, GROUPS, HIDDEN_PARAMS, ROW_LISTS

log = logging.getLogger("tulospalvelu_mcp.tools")

FULL_PARAM = {
    "type": "boolean",
    "description": "Return the whole answer: no compaction (nulls, empty lists and cut lists are kept).",
}


@dataclass
class ToolSpec:
    name: str                       # = operationId
    group: str
    method: str
    path: str                       # /api/v1/classes/{class}/standings
    roles: list[str]
    path_params: list[str]
    query_params: list[str]
    tool: types.Tool
    fixed: dict[str, str] = field(default_factory=dict)


def _resolve(doc: dict, obj: dict) -> dict:
    ref = obj.get("$ref")
    if not ref:
        return obj
    node: Any = doc
    for part in ref.lstrip("#/").split("/"):
        node = node[part.replace("~1", "/").replace("~0", "~")]
    return node


def _param_schema(p: dict) -> dict:
    s = copy.deepcopy(p.get("schema") or {"type": "string"})
    for k in ("examples", "example", "$ref"):
        s.pop(k, None)
    desc = (p.get("description") or "").strip()
    ex = (p.get("schema") or {}).get("examples")
    if ex:
        desc = (desc + " Examples: " + ", ".join(json.dumps(x, ensure_ascii=False) for x in ex)).strip()
    if desc:
        s["description"] = desc
    return s


def _description(op: dict, roles: list[str]) -> str:
    text = (op.get("summary") or "").strip()
    desc = (op.get("description") or "").strip()
    if desc:
        # The first paragraph is enough; the rest is for humans reading the API docs.
        text += "\n\n" + desc.split("\n\n")[0]
    text += "\n\nREST: role %s. Read only." % " or ".join(roles or ["any"])
    return text


def build_tools(doc: dict, groups: list[str], roles: set[str], exclude: list[str]) -> tuple[list[ToolSpec], list[str]]:
    """Tool specs for the chosen groups that the roles allow, and warnings."""
    ops: dict[str, tuple[str, str, dict, dict]] = {}
    for path, item in doc.get("paths", {}).items():
        for method, op in item.items():
            if method in ("get", "post", "put", "delete", "patch") and op.get("operationId"):
                ops[op["operationId"]] = (method.upper(), path, item, op)
    specs: list[ToolSpec] = []
    warnings: list[str] = []
    for group in groups:
        for op_id in GROUPS[group]:
            if op_id in exclude:
                continue
            if op_id not in ops:
                warnings.append("%s: not in the program's OpenAPI description (older program version?); left out"
                                % op_id)
                continue
            method, path, item, op = ops[op_id]
            op_roles = list(op.get("x-roles") or [])
            if op_roles and not (set(op_roles) & roles):
                continue
            props: dict[str, Any] = {}
            required: list[str] = []
            path_params: list[str] = []
            query_params: list[str] = []
            for raw in list(item.get("parameters", [])) + list(op.get("parameters", [])):
                p = _resolve(doc, raw)
                name, where = p.get("name"), p.get("in")
                if not name or name in HIDDEN_PARAMS or where not in ("path", "query"):
                    continue
                if name in FIXED_PARAMS.get(op_id, {}):
                    continue
                props[name] = _param_schema(p)
                if where == "path":
                    path_params.append(name)
                    required.append(name)
                else:
                    query_params.append(name)
                    if p.get("required"):
                        required.append(name)
            props["full"] = FULL_PARAM
            schema: dict[str, Any] = {"type": "object", "properties": props, "additionalProperties": False}
            if required:
                schema["required"] = required
            tool = types.Tool(
                name=op_id,
                title=(op.get("summary") or op_id).strip().rstrip(".")[:80],
                description=_description(op, op_roles),
                input_schema=schema,
                annotations=types.ToolAnnotations(read_only_hint=True, destructive_hint=False,
                                                  idempotent_hint=True, open_world_hint=False),
            )
            specs.append(ToolSpec(op_id, group, method, path, op_roles, path_params, query_params, tool,
                                  dict(FIXED_PARAMS.get(op_id, {}))))
    return specs, warnings




def compact(data: Any, max_rows: int, top: bool = True) -> Any:
    """Leave out nulls and empty lists or objects; cut the row lists of the top level to max_rows."""
    if isinstance(data, dict):
        out = {}
        notes = {}
        for k, v in data.items():
            v = compact(v, max_rows, False)
            if v is None or v == [] or v == {}:
                continue
            if top and k in ROW_LISTS and isinstance(v, list) and len(v) > max_rows:
                notes[k] = {"shown": max_rows, "total": len(v)}
                v = v[:max_rows]
            out[k] = v
        if notes:
            out["truncated"] = notes
        return out
    if isinstance(data, list):
        return [compact(x, max_rows, False) for x in data]
    return data


async def call_tool(api: ApiClient, spec: ToolSpec, args: dict[str, Any], *, compact_default: bool,
                    max_rows: int) -> types.CallToolResult:
    args = dict(args or {})
    full = bool(args.pop("full", False))
    unknown = [k for k in args if k not in spec.path_params and k not in spec.query_params]
    if unknown:
        return _error("unknown arguments: %s" % ", ".join(sorted(unknown)))
    path = spec.path
    for name in spec.path_params:
        if name not in args or args[name] in (None, ""):
            return _error("missing argument: %s" % name)
        value = str(args.pop(name))
        if value in (".", ".."):
            return _error("argument %s: not a valid value" % name)
        path = path.replace("{%s}" % name, quote(value, safe=""))
    params = {k: v for k, v in args.items() if v is not None}
    params.update(spec.fixed)
    try:
        r = await api.request(spec.method, path, params=params)
    except ApiError as e:
        return _error(str(e))
    if not r.ok:
        return _error(r.error_text())
    data = r.data
    if data is None:
        return _error("HTTP %d: the answer was not JSON" % r.status)
    if compact_default and not full:
        data = compact(data, max_rows)
    text = json.dumps(data, ensure_ascii=False, separators=(",", ":"))
    structured = data if isinstance(data, dict) else {"items": data}
    return types.CallToolResult(content=[types.TextContent(type="text", text=text)], structured_content=structured)


def _error(message: str) -> types.CallToolResult:
    return types.CallToolResult(content=[types.TextContent(type="text", text=message)], is_error=True)
