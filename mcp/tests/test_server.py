"""Unit tests of tulospalvelu_mcp without a running program.

A fake API (httpx2.MockTransport) answers with the repository's own OpenAPI
description (doc/api/gen/openapi.json), so the tools are made from the real
description. Run: python -I -m unittest discover -s mcp/tests (from the repository root).
"""

from __future__ import annotations

import json
import os
import sys
import tempfile
import unittest

import anyio
import httpx2

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(os.path.dirname(HERE))
sys.path.insert(0, os.path.dirname(HERE))

from mcp import Client  # noqa: E402

from tulospalvelu_mcp import config  # noqa: E402
from tulospalvelu_mcp.api import ApiClient  # noqa: E402
from tulospalvelu_mcp.catalog import GROUPS  # noqa: E402
from tulospalvelu_mcp.server import StartupError, build_server, startup  # noqa: E402
from tulospalvelu_mcp.tools import compact  # noqa: E402

with open(os.path.join(REPO, "doc", "api", "gen", "openapi.json"), encoding="utf-8") as f:
    OPENAPI = json.load(f)

KEY = "test-key-not-real"


class FakeApi:
    """Answers like the REST API for a key with the given roles."""

    def __init__(self, roles=("public", "commentator"), application="HkKisaWin", api_version="1.0.0"):
        self.roles = set(roles)
        self.application = application
        self.api_version = api_version
        self.requests: list[httpx2.Request] = []
        self.retry_once = False

    def handler(self, request: httpx2.Request) -> httpx2.Response:
        self.requests.append(request)
        if request.headers.get("x-api-key") != KEY:
            return httpx2.Response(401, json={"error": "unauthorized", "message": "no key"})
        p = request.url.path
        if p == "/api/version":
            return httpx2.Response(200, json={"application": self.application, "app_build": "5.22.003",
                                              "api_version": self.api_version})
        if p == "/api/v1/openapi.json":
            if request.headers.get("if-none-match") == '"o1"':
                return httpx2.Response(304)
            return httpx2.Response(200, json=OPENAPI, headers={"ETag": '"o1"'})
        need = {"/api/v1/competition": "public", "/api/v1/safety/summary": "safety",
                "/api/v1/status/api": "operations"}.get(p)
        if p.startswith("/api/v1/controls/") and p.endswith("/passings"):
            need = "commentator"
        if p.startswith("/api/v1/controls/") and p.endswith("/best"):
            need = "commentator"
        if need and need not in self.roles:
            return httpx2.Response(403, json={"error": "forbidden", "message": "role"})
        if p == "/api/v1/controls/0/passings":
            return httpx2.Response(404, json={"error": "control_not_found", "message": "no such control"})
        if p == "/api/v1/competition":
            return httpx2.Response(200, json={"name": "Testikisa", "sport": "biathlon", "note": None},
                                   headers={"ETag": '"c1"'})
        if p.startswith("/api/v1/classes/") and p.endswith("/standings"):
            if self.retry_once:
                self.retry_once = False
                return httpx2.Response(429, json={"error": "rate_limited", "message": "slow down"},
                                       headers={"Retry-After": "0"})
            rows = [{"rank": i + 1, "bib": 100 + i, "name": "Nimi %d" % i, "expected": None, "splits": []}
                    for i in range(5)]
            return httpx2.Response(200, json={"class": {"name": "M"}, "count": 5, "rows": rows,
                                              "query": dict(request.url.params)})
        if p == "/api/v1/controls/99/best":
            return httpx2.Response(404, json={"error": "control_not_found", "message": "No visible split point"})
        return httpx2.Response(404, json={"error": "not_found", "message": p})


def settings_for(**tools) -> config.Settings:
    data = {"api": {"base_url": "https://tulospalvelu.test", "key_env": "TP_MCP_TEST_KEY"}}
    if tools:
        data["tools"] = tools
    return config.parse(data)


def api_for(fake: FakeApi) -> ApiClient:
    return ApiClient("https://tulospalvelu.test", KEY, transport=httpx2.MockTransport(fake.handler),
                     max_retry_wait_s=5)


class ConfigTests(unittest.TestCase):
    def test_defaults_and_paths(self):
        s = config.parse({"api": {"base_url": "https://x.lan", "key_file": "avain.txt"}}, "t.toml", "/srv/mcp")
        self.assertEqual(s.tools.groups, ["competition", "standings", "results"])
        self.assertTrue(s.tools.compact)
        self.assertEqual(os.path.normpath("/srv/mcp/avain.txt"), s.api.key_file)

    def test_errors(self):
        base = {"base_url": "https://x.lan", "key_env": "K"}
        bad = [
            ({"api": dict(base, key_file="a")}, "exactly one"),
            ({"api": {"key_env": "K"}}, "base_url is required"),
            ({"api": dict(base, base_url="http://x.lan")}, "plain http"),
            ({"api": dict(base, base_url="https://x.lan/api")}, "no path"),
            ({"api": dict(base, timeout_s="10")}, "expected a number"),
            ({"api": dict(base, tokenfile="x")}, "unknown key"),
            ({"api": base, "tool": {}}, "unknown section"),
            ({"api": base, "tools": {"groups": ["events"]}}, "not implemented yet"),
            ({"api": base, "tools": {"groups": ["cis"]}}, "is not one of"),
            ({"api": base, "entry": {"enabled": True}}, "not implemented yet"),
            ({"api": base, "server": {"transport": "http"}}, "not implemented yet"),
            ({"api": base, "log": {"level": "verbose"}}, "is not one of"),
        ]
        for data, text in bad:
            with self.subTest(data=data):
                with self.assertRaises(config.ConfigError) as cm:
                    config.parse(data)
                self.assertIn(text, str(cm.exception))

    def test_local_http_allowed(self):
        config.parse({"api": {"base_url": "http://127.0.0.1:8080", "key_env": "K"}})

    def test_read_key(self):
        with tempfile.TemporaryDirectory() as d:
            p = os.path.join(d, "k.txt")
            with open(p, "w", encoding="utf-8") as f:
                f.write("\n  salainen  \n")
            if sys.platform != "win32":
                os.chmod(p, 0o600)
            self.assertEqual("salainen", config.read_key(p)[0])
            with open(p, "w", encoding="utf-8") as f:
                f.write("a\nb\n")
            with self.assertRaises(config.ConfigError) as cm:
                config.read_key(p)
            self.assertNotIn("a\nb", str(cm.exception))
        os.environ["TP_MCP_TEST_EMPTY"] = ""
        with self.assertRaises(config.ConfigError):
            config.read_key(env="TP_MCP_TEST_EMPTY")

    def test_example_file_parses(self):
        p = os.path.join(os.path.dirname(HERE), "tulospalvelu-mcp.example.toml")
        s = config.load(p)
        self.assertEqual("stdio", s.server.transport)


class StartupTests(unittest.TestCase):
    def run_startup(self, fake, **tools):
        async def go():
            api = api_for(fake)
            try:
                return await startup(api, settings_for(**tools))
            finally:
                await api.aclose()
        return anyio.run(go)

    def test_commentator_key(self):
        st = self.run_startup(FakeApi())
        self.assertEqual({"public", "commentator"}, st.roles)
        names = {t.name for t in st.tools}
        self.assertEqual(set(GROUPS["competition"] + GROUPS["standings"] + GROUPS["results"]), names)
        self.assertEqual(["competition", "standings", "results"], st.groups)
        for t in st.tools:
            self.assertTrue(t.tool.annotations.read_only_hint, t.name)
            self.assertIn("full", t.tool.input_schema["properties"])
            self.assertNotIn("key", t.tool.input_schema["properties"])

    def test_public_key_drops_commentator_tools(self):
        st = self.run_startup(FakeApi(roles=("public",)))
        names = {t.name for t in st.tools}
        self.assertIn("getClassStandings", names)
        self.assertNotIn("getControlPassings", names)
        self.assertTrue(any("need another role" in w for w in st.warnings))

    def test_safety_group(self):
        st = self.run_startup(FakeApi(roles=("safety",)), groups=["safety", "operations"])
        self.assertEqual({"public", "commentator", "safety"}, st.roles)
        self.assertEqual(["safety"], st.groups)
        summary = next(t for t in st.tools if t.name == "getSafetySummary")
        self.assertNotIn("format", summary.tool.input_schema["properties"])
        self.assertEqual({"format": "json"}, summary.fixed)
        self.assertTrue(any("group operations" in w for w in st.warnings))

    def test_refusals(self):
        for fake, text in ((FakeApi(api_version="2.0.0"), "not supported"),):
            with self.assertRaises(StartupError) as cm:
                self.run_startup(fake)
            self.assertIn(text, str(cm.exception))

        async def wrong_key():
            api = ApiClient("https://tulospalvelu.test", "wrong", transport=httpx2.MockTransport(FakeApi().handler))
            try:
                await startup(api, settings_for())
            finally:
                await api.aclose()
        with self.assertRaises(StartupError) as cm:
            anyio.run(wrong_key)
        self.assertIn("401", str(cm.exception))

        async def wrong_app():
            api = api_for(FakeApi(application="ViestiWin"))
            s = settings_for()
            s.api.application = "HkKisaWin"
            try:
                await startup(api, s)
            finally:
                await api.aclose()
        with self.assertRaises(StartupError):
            anyio.run(wrong_app)

    def test_missing_operation_is_a_warning(self):
        saved = OPENAPI["paths"].pop("/api/v1/competitors/compare")
        try:
            st = self.run_startup(FakeApi())
        finally:
            OPENAPI["paths"]["/api/v1/competitors/compare"] = saved
        self.assertNotIn("compareCompetitors", {t.name for t in st.tools})
        self.assertTrue(any("compareCompetitors" in w for w in st.warnings))


class CompactTests(unittest.TestCase):
    def test_compact(self):
        d = {"a": None, "b": [], "c": {"x": None}, "rows": [{"n": i, "z": None} for i in range(4)], "k": 0}
        self.assertEqual({"rows": [{"n": 0}, {"n": 1}], "k": 0, "truncated": {"rows": {"shown": 2, "total": 4}}},
                         compact(d, 2))


class McpTests(unittest.TestCase):
    """The server through the SDK's in-process client."""

    def run_client(self, fake, body, **tools):
        async def go():
            api = api_for(fake)
            s = settings_for(**tools)
            try:
                st = await startup(api, s)
                server = build_server(api, s, st)
                async with Client(server, raise_exceptions=True) as c:
                    return await body(c)
            finally:
                await api.aclose()
        return anyio.run(go)

    def test_list_and_call(self):
        fake = FakeApi()

        async def body(c):
            tools = await c.list_tools()
            names = [t.name for t in tools.tools]
            r1 = await c.call_tool("getClassStandings", {"class": "H 21/A", "order": "smart", "point": "finish"})
            r2 = await c.call_tool("getClassStandings", {"class": "M", "full": True})
            r3 = await c.call_tool("getControlBest", {"code": 99})
            r4 = await c.call_tool("getClassStandings", {"klass": "M"})
            return names, r1, r2, r3, r4
        names, r1, r2, r3, r4 = self.run_client(fake, body, max_rows=3)
        self.assertIn("getClassStandings", names)
        self.assertFalse(r1.is_error)
        d1 = json.loads(r1.content[0].text)
        self.assertEqual(3, len(d1["rows"]))
        self.assertEqual({"shown": 3, "total": 5}, d1["truncated"]["rows"])
        self.assertNotIn("expected", d1["rows"][0])
        self.assertEqual({"order": "smart", "point": "finish"}, d1["query"])
        paths = [r.url.raw_path.decode() for r in fake.requests]
        self.assertIn("/api/v1/classes/H%2021%2FA/standings?order=smart&point=finish", paths)
        d2 = json.loads(r2.content[0].text)
        self.assertEqual(5, len(d2["rows"]))
        self.assertIn("expected", d2["rows"][0])
        self.assertTrue(r3.is_error)
        self.assertIn("HTTP 404 control_not_found", r3.content[0].text)
        self.assertTrue(r4.is_error)

    def test_retry_after(self):
        fake = FakeApi()
        fake.retry_once = True

        async def body(c):
            return await c.call_tool("getClassStandings", {"class": "M"})
        r = self.run_client(fake, body)
        self.assertFalse(r.is_error)
        self.assertEqual(2, sum(1 for q in fake.requests if q.url.path.endswith("/standings")))

    def test_resources_use_etag(self):
        fake = FakeApi()

        async def body(c):
            res = await c.list_resources()
            a = await c.read_resource("tulospalvelu://competition")
            b = await c.read_resource("tulospalvelu://openapi.json")
            return res, a, b
        res, a, b = self.run_client(fake, body)
        self.assertEqual(4, len(res.resources))
        self.assertEqual("Testikisa", json.loads(a.contents[0].text)["name"])
        self.assertIn("paths", json.loads(b.contents[0].text))
        opens = [q for q in fake.requests if q.url.path == "/api/v1/openapi.json"]
        self.assertEqual('"o1"', opens[-1].headers.get("if-none-match"))

    def test_key_never_in_answers(self):
        fake = FakeApi()

        async def body(c):
            out = []
            for name, args in (("getCompetition", {}), ("getControlBest", {"code": 99}),
                               ("getClassStandings", {"class": "M"})):
                out.append(await c.call_tool(name, args))
            return out
        for r in self.run_client(fake, body):
            self.assertNotIn(KEY, r.content[0].text)


if __name__ == "__main__":
    unittest.main()
