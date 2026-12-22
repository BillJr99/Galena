#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Check that the untested warning opens the README and stays in both flashers, the flashing docs, the PC pages and the release notes."""
import argparse
from pathlib import Path
import re
import sys

PHRASES = ("untested", "do not use it on a real radio", "at your own risk", "no warranty", "liability", "transmit")
APP = "flasher/app/src/main/java/com/billmongan/galena/flasher/MainActivity.kt"
PAGE = "tools/flasher-template.html"
# These carry the app's sentence word for word; in a document it must be within the first 12 lines.
SAME = ("docs/flasher.md", "docs/GUIDE.md", "docs/BENCH-TESTS.md", "release/README.md", "tools/dm32-backup.html",
        "tools/repeaters.html", "tools/wavex_page.html", ".github/workflows/galena-release.yml")


def check_root(root: Path) -> list[str]:
    readme = "\n".join((root / "README.md").read_text(encoding="utf-8").splitlines()[:15])
    app = (root / APP).read_text(encoding="utf-8")
    page = (root / PAGE).read_text(encoding="utf-8")
    const = re.search(r'const val UNTESTED_WARNING =\s*"([^"]*)"', app)
    box = re.search(r'id="betaBox"[^>]*>\s*<b class="t">(.*?)</b>', page, re.S)
    places = {
        "README.md (first 15 lines)": readme,
        APP: const.group(1) if const else "",
        PAGE: box.group(1) if box else "",
    }
    errors = [f"{place}: untested warning must say '{phrase}'"
              for place, text in places.items() for phrase in PHRASES
              if phrase not in text.replace("*", "").lower()]
    for name in SAME:
        text = (root / name).read_text(encoding="utf-8")
        if name.endswith(".md"):
            text = "\n".join(text.splitlines()[:12])
        if not const or const.group(1) not in text:
            errors.append(f"{name}: untested warning is missing")
    if "Text(UNTESTED_WARNING" not in app:
        errors.append(f"{APP}: untested warning is not shown")
    return errors


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--root", type=Path, default=Path("."))
    errors = check_root(parser.parse_args().root)
    for error in errors:
        print(f"ERROR: {error}", file=sys.stderr)
    return 1 if errors else 0


if __name__ == "__main__":
    sys.exit(main())
