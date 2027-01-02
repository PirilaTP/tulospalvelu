#!/usr/bin/env python3
"""Writes mcp/requirements.lock: every installed package of a venv with the
SHA-256 hashes of all its release files on PyPI (as pip-compile
--generate-hashes), for pip install --require-hashes.

Update:
  python -m venv <new venv>
  <new venv>/Scripts/python -m pip install "mcp==<version>" "websockets==<version>"
  <new venv>/Scripts/python -I mcp/tools/lukitse.py > mcp/requirements.lock

Run it with the venv's own python: the package list is that of the running
interpreter. Needs network access to pypi.org.
"""

import importlib.metadata
import json
import sys
import urllib.request

# Packages that only some platforms install (their dependants give the marker).
MARKERS = {"pywin32": 'sys_platform == "win32"'}
SKIP = {"pip", "setuptools", "wheel"}


def norm(name: str) -> str:
    return name.lower().replace("_", "-").replace(".", "-")


def main() -> int:
    dists = sorted({norm(d.metadata["Name"]): d.version for d in importlib.metadata.distributions()}.items())
    out = ["# Exact versions with hashes for the MCP server (doc/rest-api-toteutus.md 15.9).",
           "# Install: python -m pip install --require-hashes -r mcp/requirements.lock",
           "# Update: see mcp/tools/lukitse.py."]
    for name, version in dists:
        if name in SKIP:
            continue
        with urllib.request.urlopen("https://pypi.org/pypi/%s/%s/json" % (name, version), timeout=30) as f:
            files = json.load(f)["urls"]
        hashes = sorted({u["digests"]["sha256"] for u in files})
        if not hashes:
            sys.stderr.write("no release files for %s %s\n" % (name, version))
            return 1
        marker = " ; " + MARKERS[name] if name in MARKERS else ""
        out.append("%s==%s%s \\" % (name, version, marker))
        out += ["    --hash=sha256:%s%s" % (h, " \\" if i < len(hashes) - 1 else "") for i, h in enumerate(hashes)]
    sys.stdout.write("\n".join(out) + "\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
