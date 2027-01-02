"""python -I -m tulospalvelu_mcp --config <file> [--check] (doc/rest-api-toteutus.md 15.10.1)."""

from __future__ import annotations

import argparse
import json
import logging
import os
import sys

import anyio

from . import __version__
from .config import ConfigError, Settings, load
from .server import StartupError, build_server, make_api, startup

log = logging.getLogger("tulospalvelu_mcp")


def setup_logging(settings: Settings) -> None:
    # Never stdout: with the stdio transport it carries the MCP messages.
    handler: logging.Handler
    if settings.log.file:
        handler = logging.FileHandler(settings.log.file, encoding="utf-8")
    else:
        handler = logging.StreamHandler(sys.stderr)
    handler.setFormatter(logging.Formatter("%(asctime)s %(levelname)s %(name)s: %(message)s"))
    root = logging.getLogger()
    root.handlers[:] = [handler]
    root.setLevel(getattr(logging, settings.log.level.upper()))
    # The HTTP client logs full URLs at info; keep it quieter.
    logging.getLogger("httpx2").setLevel(logging.WARNING)


async def run_check(settings: Settings) -> int:
    api, warnings = make_api(settings)
    try:
        st = await startup(api, settings)
    finally:
        await api.aclose()
    st.warnings[:0] = warnings
    sys.stdout.write(json.dumps(st.summary(), ensure_ascii=False, indent=2) + "\n")
    wanted = set(settings.tools.groups)
    return 0 if wanted <= set(st.groups) else 3


async def run_stdio(settings: Settings) -> int:
    from mcp.server.stdio import stdio_server

    api, warnings = make_api(settings)
    try:
        st = await startup(api, settings)
        for w in warnings + st.warnings:
            log.warning("%s", w)
        log.info("tulospalvelu-mcp %s: %s %s, roles %s, %d tools", __version__, st.application, st.app_version,
                 ",".join(sorted(st.roles)), len(st.tools))
        server = build_server(api, settings, st)
        async with stdio_server() as (read_stream, write_stream):
            await server.run(read_stream, write_stream, server.create_initialization_options())
    finally:
        await api.aclose()
    return 0


def main(argv: list[str] | None = None) -> int:
    ap = argparse.ArgumentParser(prog="tulospalvelu-mcp", description="MCP server of the timekeeping REST API.")
    ap.add_argument("--config", help="settings file (default: environment variable TULOSPALVELU_MCP_CONFIG)")
    ap.add_argument("--check", action="store_true", help="check the settings, connection and key, then exit")
    ap.add_argument("--version", action="version", version="tulospalvelu-mcp " + __version__)
    a = ap.parse_args(argv)
    path = a.config or os.environ.get("TULOSPALVELU_MCP_CONFIG", "")
    if not path:
        sys.stderr.write("tulospalvelu-mcp: give --config or set TULOSPALVELU_MCP_CONFIG\n")
        return 2
    try:
        settings = load(path)
        setup_logging(settings)
        return anyio.run(run_check if a.check else run_stdio, settings)
    except (ConfigError, StartupError) as e:
        sys.stderr.write("tulospalvelu-mcp: %s\n" % e)
        logging.getLogger("tulospalvelu_mcp").error("%s", e)
        return 2


if __name__ == "__main__":
    sys.exit(main())
