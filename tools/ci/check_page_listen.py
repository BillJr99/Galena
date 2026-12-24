#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Check that the Listen control of tools/wavex_page.html binds its response to the session that asked.

`listen()` starts a fetch; Stop closes the AudioContext but cannot cancel an in-flight fetch. The response handler
assigns the global reader and starts pulling, so bytes from a stream the user stopped would be scheduled into
whichever AudioContext is current then (including a new session). Each session must be numbered and the handler must
drop a response whose number is not the current one.

Run:  python3 tools/ci/check_page_listen.py [--root DIR]
"""
import argparse
import re
import sys
from pathlib import Path

PAGE = "tools/wavex_page.html"


def _fn(text: str, name: str) -> str:
    m = re.search(r"function\s+" + re.escape(name) + r"\s*\([^)]*\)\s*\{", text)
    if not m:
        return ""
    i = text.index("{", m.start())
    depth = 0
    while i < len(text):
        if text[i] == "{":
            depth += 1
        elif text[i] == "}":
            depth -= 1
            if depth == 0:
                return text[m.end():i]
        i += 1
    return ""


def check(page: str) -> list[str]:
    errors: list[str] = []
    listen = _fn(page, "listen")
    pull = _fn(page, "pull")
    if not listen or not pull:
        return [f"{PAGE}: the listen/pull functions were not found"]
    # A session counter: declared, incremented when a session starts, captured by the fetch handler.
    if not re.search(r"\b(?:var|let|const)\s+listen_session\b", page):
        errors.append(f"{PAGE}: no listen_session counter, so a late /api/audio response cannot be told from the "
                      f"session that started it")
    if not re.search(r"listen_session\s*\+\+", listen):
        errors.append(f"{PAGE}: listen() does not open a new session before its fetch")
    # A mention is not a check: both the response handler and the read loop must compare their captured number.
    # the page's spelling is `s!==listen_session`; accept spaces on either side of the operator
    guard = re.compile(r"s\s*!={1,2}\s*listen_session|listen_session\s*!={1,2}\s*s")
    if not guard.search(listen):
        errors.append(f"{PAGE}: listen()'s fetch handler never compares its session with listen_session, so a "
                      f"response from an older session still installs its reader")
    if not guard.search(pull):
        errors.append(f"{PAGE}: pull() never compares its session with listen_session, so bytes from a stopped "
                      f"stream keep playing into the current session")
    if not re.search(r"rd\.cancel\s*\(", listen):
        errors.append(f"{PAGE}: Stop does not cancel the reader it holds, so the old stream stays open")
    return errors


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", default=".", help="repository root")
    args = parser.parse_args()
    path = Path(args.root) / PAGE
    try:
        page = path.read_text(encoding="utf-8")
    except OSError as e:
        print(f"FAIL: {path}: could not be read ({type(e).__name__})", file=sys.stderr)
        return 1
    errors = check(page)
    for e in errors:
        print(f"FAIL: {e}", file=sys.stderr)
    if errors:
        return 1
    print(f"OK: {PAGE} binds its audio response to the session that started it")
    return 0


if __name__ == "__main__":
    sys.exit(main())
