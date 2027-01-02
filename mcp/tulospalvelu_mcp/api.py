"""HTTP client of the REST API (doc/rest-api-toteutus.md 15.2, 15.7).

The key goes only into the X-Api-Key header; it is never logged or returned.
A 429 or 503 with Retry-After is waited for once, up to max_retry_wait_s.
"""

from __future__ import annotations

import logging
from dataclasses import dataclass
from typing import Any

import anyio
import httpx2

from . import __version__

log = logging.getLogger("tulospalvelu_mcp.api")


@dataclass
class ApiResponse:
    status: int
    data: Any                    # parsed JSON, or None
    text: str                    # body when it is not JSON (shortened)
    etag: str = ""
    retry_after_s: float | None = None

    @property
    def ok(self) -> bool:
        return 200 <= self.status < 300

    def error_text(self) -> str:
        """'HTTP 404 control_not_found: No visible split point has this code.'"""
        if isinstance(self.data, dict) and "error" in self.data:
            msg = self.data.get("message") or ""
            return "HTTP %d %s%s" % (self.status, self.data["error"], ": " + msg if msg else "")
        return "HTTP %d %s" % (self.status, self.text[:200])


class ApiError(Exception):
    """The API could not be reached (network, TLS, timeout)."""


class ApiClient:
    def __init__(self, base_url: str, key: str, *, timeout_s: float = 10.0, max_retry_wait_s: float = 30.0,
                 verify: Any = True, transport: httpx2.AsyncBaseTransport | None = None):
        self._client = httpx2.AsyncClient(
            base_url=base_url.rstrip("/"), timeout=timeout_s, verify=verify, transport=transport,
            follow_redirects=False, trust_env=False,
            headers={"X-Api-Key": key, "Accept": "application/json",
                     "User-Agent": "tulospalvelu-mcp/%s" % __version__})
        self._max_retry_wait_s = max_retry_wait_s
        self._etag_cache: dict[str, tuple[str, ApiResponse]] = {}

    async def aclose(self) -> None:
        await self._client.aclose()

    async def get(self, path: str, params: dict[str, Any] | None = None, *, cache: bool = False) -> ApiResponse:
        return await self.request("GET", path, params=params, cache=cache)

    async def request(self, method: str, path: str, *, params: dict[str, Any] | None = None,
                      json_body: Any = None, headers: dict[str, str] | None = None,
                      cache: bool = False) -> ApiResponse:
        h = dict(headers or {})
        key = path + "?" + "&".join("%s=%s" % kv for kv in sorted((params or {}).items()))
        cached = self._etag_cache.get(key) if cache and method == "GET" else None
        if cached:
            h["If-None-Match"] = cached[0]
        for attempt in range(2):
            r = await self._send(method, path, params, json_body, h)
            if r.status in (429, 503) and attempt == 0 and r.retry_after_s is not None \
                    and r.retry_after_s <= self._max_retry_wait_s:
                log.info("%s %s: HTTP %d, waiting %.0f s (Retry-After)", method, path, r.status, r.retry_after_s)
                await anyio.sleep(r.retry_after_s)
                continue
            break
        if cached and r.status == 304:
            return cached[1]
        if cache and method == "GET" and r.ok and r.etag:
            self._etag_cache[key] = (r.etag, r)
        return r

    async def _send(self, method, path, params, json_body, headers) -> ApiResponse:
        try:
            resp = await self._client.request(method, path, params=_query(params), json=json_body, headers=headers)
        except httpx2.TimeoutException:
            raise ApiError("%s %s: no answer within the timeout" % (method, path)) from None
        except httpx2.HTTPError as e:
            raise ApiError("%s %s: %s" % (method, path, type(e).__name__)) from None
        data = None
        text = ""
        ctype = resp.headers.get("content-type", "")
        if "json" in ctype and resp.content:
            try:
                data = resp.json()
            except ValueError:
                text = resp.text[:500]
        else:
            text = resp.text[:500] if resp.content else ""
        ra = resp.headers.get("retry-after")
        retry = None
        if ra and ra.strip().isdigit():
            retry = float(ra.strip())
        log.debug("%s %s -> %d", method, path, resp.status_code)
        return ApiResponse(resp.status_code, data, text, resp.headers.get("etag", ""), retry)


def _query(params: dict[str, Any] | None) -> dict[str, str] | None:
    """Query values as the API expects them: booleans as true/false, lists comma separated."""
    if not params:
        return None
    out = {}
    for k, v in params.items():
        if v is None:
            continue
        if isinstance(v, bool):
            out[k] = "true" if v else "false"
        elif isinstance(v, (list, tuple)):
            out[k] = ",".join(str(x) for x in v)
        else:
            out[k] = str(v)
    return out
