#!/usr/bin/env python3
"""Manual check against a running test competition (doc/rest-api-toteutus.md 15.8/1).

Starts the MCP server as a subprocess over stdio, as an MCP client does, lists
its tools and resources and calls a few tools. Not part of the unit tests: it
needs HkKisaWin or ViestiWin with the REST API and Caddy running.

Usage: python -I mcp/tests/live_check.py --config <tulospalvelu-mcp.toml> [--class M] [--control 31]
"""

from __future__ import annotations

import argparse
import json
import sys

import anyio
from mcp import Client, StdioServerParameters


def short(result, n=600) -> str:
    text = result.content[0].text if result.content else ""
    return ("ERROR " if result.is_error else "") + (text if len(text) <= n else text[:n] + " ...")


async def main(a) -> int:
    params = StdioServerParameters(command=sys.executable, args=["-I", "-m", "tulospalvelu_mcp", "--config", a.config])
    failures = 0
    async with Client(params) as c:
        tools = (await c.list_tools()).tools
        print("tools (%d): %s" % (len(tools), ", ".join(t.name for t in tools)))
        res = (await c.list_resources()).resources
        print("resources: %s" % ", ".join(str(r.uri) for r in res))
        comp = await c.read_resource("tulospalvelu://competition")
        print("competition:", comp.contents[0].text[:200])
        names = {t.name for t in tools}
        calls = [
            ("getClasses", {}),
            ("getClassStandings", {"class": a.klass, "order": "smart"}),
            ("getClassStandings", {"class": a.klass, "point": a.control}),
            ("getControlExpected", {"code": int(a.control), "window_s": 600}),
            ("getControlBest", {"code": int(a.control)}),
            ("compareCompetitors", {"bibs": a.compare}),
            ("getControlBest", {"code": 99999}),
            ("getSafetySummary", {}),
        ]
        for name, args in calls:
            if name not in names:
                print("\n## %s: not offered with this key" % name)
                continue
            r = await c.call_tool(name, args)
            print("\n## %s %s\n%s" % (name, json.dumps(args, ensure_ascii=False), short(r)))
            if r.is_error and not (name == "getControlBest" and args["code"] == 99999):
                failures += 1
    print("\nfailures: %d" % failures)
    return 1 if failures else 0


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("--config", required=True)
    ap.add_argument("--class", dest="klass", default="M")
    ap.add_argument("--control", default="31")
    ap.add_argument("--compare", default="101,102")
    sys.exit(anyio.run(main, ap.parse_args()))
