#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Check that an offline web folder loads nothing from the network.

The packaged pages (dist/galena-<version>/web/) are meant to work with no internet connection at all, so a page that
grows a CDN stylesheet, a remote script or a font fails here rather than shipping a page that looks broken offline.
Only the HTML and the JavaScript modules are read: those are what a browser fetches.
"""
import argparse
import os
import re
import sys

# What a browser fetches when the page runs: a src/href on a resource tag, a tile URL handed to a map library, or a
# fetch/XHR/EventSource/WebSocket/Worker/import of an absolute address. An <a href> the user clicks is not a load,
# and neither is an address printed on screen in text.
REMOTE_ATTR = re.compile(
    r"""<(?:script|link|img|iframe|source|video|audio|track|embed|object)\b[^>]*\b(?:src|href)\s*=\s*["']\s*(?:https?:)?//""",
    re.IGNORECASE,
)
REMOTE_CODE = re.compile(
    r"""(?:fetch|XMLHttpRequest|EventSource|WebSocket|Worker|import)\s*[(]\s*["'`]\s*(?:https?:)?//"""
    r"""|tileLayer\s*[(]\s*["'`]\s*(?:https?:)?//""",
    re.IGNORECASE,
)
SKIP_DIRS = {"node_modules", ".git"}

# The one call a packaged page may make, and the only one: the installer's iGate, posting heard packets to APRS-IS.
# It is user-started (the "Upload to APRS-IS" control) and the page says so. Named here rather than widened, so any
# other remote address in a shipped page still fails.
ALLOWED_REMOTE = ("rotate.aprs2.net",)


def _files(root):
    for base, dirs, names in os.walk(root):
        dirs[:] = [d for d in dirs if d not in SKIP_DIRS]
        for n in sorted(names):
            if n.endswith((".html", ".mjs", ".js")):
                yield os.path.join(base, n)


def check(root):
    problems = []
    for path in _files(root):
        with open(path, encoding="utf-8") as f:
            text = f.read()
        rel = os.path.relpath(path, root)
        for i, line in enumerate(text.splitlines(), 1):
            if not (REMOTE_ATTR.search(line) or REMOTE_CODE.search(line)):
                continue
            if any(host in line for host in ALLOWED_REMOTE):
                continue
            problems.append(f"{rel}:{i}: {line.strip()[:120]}")
    return problems


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--dir", required=True, help="the packaged folder")
    ap.add_argument("--root", help="unused; kept for symmetry with the other checks")
    args = ap.parse_args()
    if not os.path.isdir(args.dir):
        print(f"offline-pages: no such folder: {args.dir}", file=sys.stderr)
        return 2
    problems = check(args.dir)
    for p in problems:
        print(f"offline-pages: {p}")
    if problems:
        print("offline-pages: FAIL: a packaged page would load something from the network", file=sys.stderr)
        return 1
    n = sum(1 for _ in _files(args.dir))
    print(f"offline-pages: OK: {n} files load nothing from the network")
    return 0


if __name__ == "__main__":
    sys.exit(main())
