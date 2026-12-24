#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Check the two safety rules of the backup page (tools/dm32-backup.html).

Both are about a practice run not being mistaken for a real one, and a control's state not outliving the file it belonged to:

1. A practice backup leaves its resume chunks and progress record behind, so a later real backup resumes from simulator
   data (silent corruption). backup() must clear them when it runs against the simulator.
2. The "put back this backup's factory calibration" box can stay ticked after the user picks a different file; restore()
   then bypasses the other-radio guard with a choice made about another image. The file handler must untick it.

Run:  python3 tools/ci/check_backup_page.py [--root DIR]
"""
import argparse
import re
import sys
from pathlib import Path

PAGE = "tools/dm32-backup.html"


def _fn(text: str, name: str) -> str:
    """The body of `function name(...) { ... }` or `name(...) { ... }`, by brace matching."""
    m = re.search(r"(?:async\s+)?function\s+" + re.escape(name) + r"\s*\([^)]*\)\s*\{", text)
    if not m:
        return ""
    i = m.end() - 1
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
    errors: []
    errors: list[str] = []
    backup = _fn(page, "backup")
    if not backup:
        return [f"{PAGE}: backup() not found"]
    # A practice run must not leave resume data for the next real run. dbClear may be called before, during or after,
    # but the progress record and the chunks must go; requiring the call inside backup() keeps the rule on the function
    # that writes them.
    if not re.search(r"\bdbClear\s*\(\s*\)", backup):
        errors.append(f"{PAGE}: backup() never calls dbClear(), so a practice run's chunks and progress are reused "
                      f"by the next real backup")
    handler = re.search(r'\$\("rsFile"\)\.onchange\s*=([\s\S]*?)\n\};', page)
    body = handler.group(1) if handler else ""
    if not body:
        errors.append(f"{PAGE}: the rsFile onchange handler was not found")
    elif 'id="rsCal"' in page and not re.search(r'\$\("rsCal"\)\.checked\s*=\s*false', body):
        errors.append(f'{PAGE}: the rsFile handler never unticks $("rsCal"), so the calibration choice from a '
                      f'previous file survives into the next restore')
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
    print(f"OK: {PAGE} carries both backup-page rules")
    return 0


if __name__ == "__main__":
    sys.exit(main())
