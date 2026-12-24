#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Scan files for personal data, private hosts/IPs, local paths, tokens, and em dashes."""
import argparse
import os
import re
import subprocess
import sys

PATTERNS = [
    ("private IPv4", re.compile(r"\b(?:10\.\d{1,3}\.\d{1,3}\.\d{1,3}|192\.168\.\d{1,3}\.\d{1,3}|172\.(?:1[6-9]|2\d|3[01])\.\d{1,3}\.\d{1,3})\b")),
    ("local home path", re.compile(r"(?:/home/[A-Za-z0-9._-]+/|/Users/[A-Za-z0-9._-]+/|C:\\Users\\[A-Za-z0-9._-]+\\)")),
    ("private hostname", re.compile(r"\b(?:[a-z0-9-]+\.local|ec2-[\w.-]+\.amazonaws\.com)\b", re.IGNORECASE)),
    ("em dash", re.compile(r"\u2014")),
    ("secret token shape", re.compile(r"(?:ghp_[A-Za-z0-9]{20,}|github_pat_[A-Za-z0-9_]{20,}|sk-[A-Za-z0-9_-]{20,}|-----BEGIN [A-Z ]*PRIVATE KEY-----)")),
]


def private_patterns(root: str) -> tuple[list[tuple[str, re.Pattern]], str]:
    """Read info/leak-patterns.txt from the clone's shared git folder, one regex per line.

    The file is never tracked, and neither its patterns nor the text they match are printed.
    Returns the patterns and a sentence that says whether they were used.
    """
    try:
        common = subprocess.run(["git", "rev-parse", "--git-common-dir"], cwd=root,
                                capture_output=True, text=True, check=True).stdout.strip()
        with open(os.path.join(root, common, "info", "leak-patterns.txt"), encoding="utf-8") as f:
            lines = [line.strip() for line in f if line.strip()]
    except (OSError, subprocess.CalledProcessError):
        lines = []
    if not lines:
        return [], "private patterns file missing or empty: private host names NOT checked"
    try:
        found = [("private pattern", re.compile(line, re.IGNORECASE)) for line in lines]
    except re.error:
        raise SystemExit("FAIL: the private patterns file has a line that is not a valid regex") from None
    return found, f"{len(found)} private pattern(s) used"


# Never tracked, wherever git add -f put them: the folders and script .gitignore keeps local, and the AMBE voice source
LOCAL_ONLY = re.compile(
    r"^(?:local-signing|local-voice)(?:/|$)|^local-install\."
    r"|(?:^|/)(?:ambe|codec|golay|mbe2400\w*|dstar_air_test)\.[ch]$"
    r"|(?:^|/)(?:\w+_voice\.(?:inc|h)|mbe_regen\.inc|installer_(?:pick|step|carve|slot)\.\w+)$",
    re.IGNORECASE)


# A renamed voice source file: it includes the voice headers by their path
VOICE_INCLUDE = re.compile(rb'^\s*#\s*include\s+"[^"]*mbe/(?:golay|mbe2400\w*)\.h"', re.MULTILINE)


def tracked_local_files(root: str) -> list[str]:
    """Files in the index (committed or staged) that must stay on the owner's computer."""
    names = subprocess.run(["git", "ls-files", "-z"], cwd=root, capture_output=True, text=True, check=True).stdout
    errors = []
    for n in names.split("\0"):
        path = os.path.join(root, n)
        if LOCAL_ONLY.search(n):
            errors.append(f"{n}: local signing, voice or install file is tracked or staged")
        elif n.endswith((".c", ".h")) and os.path.isfile(path):
            with open(path, "rb") as f:
                if VOICE_INCLUDE.search(f.read()):
                    errors.append(f"{n}: includes the voice source by path, so it belongs in local-voice")
    return errors


def scan_file(path: str, patterns=PATTERNS) -> list[str]:
    errors: list[str] = []
    try:
        text = open(path, encoding="utf-8").read()
    except (OSError, UnicodeDecodeError) as e:
        # A target that cannot be read must not pass silently: a missing CI file or a binary blob would otherwise
        # leave the scan green. The message names the file, never its contents.
        return [f"{path}: could not be read ({type(e).__name__}): the leak scan did not check it"]
    for lineno, line in enumerate(text.splitlines(), 1):
        for label, rx in patterns:
            if rx.search(line):
                errors.append(f"{path}:{lineno}: {label}")
    return errors


def main() -> int:
    parser = argparse.ArgumentParser(description="Scan files for leaks, private hosts/paths, tokens, and em dashes.")
    parser.add_argument("paths", nargs="*", help="Files or directories to scan")
    parser.add_argument("--tracked", action="store_true", help="Also fail if a local signing, voice or install file is in the git index")
    args = parser.parse_args()
    private, note = private_patterns(os.path.dirname(os.path.abspath(__file__)))
    print(f"NOTE: {note}")
    patterns = PATTERNS + private
    if not args.paths and not args.tracked:
        parser.error("nothing to scan")
    errors: list[str] = tracked_local_files(os.getcwd()) if args.tracked else []
    for p in args.paths:
        if os.path.isdir(p):
            for dp, dns, fns in os.walk(p):
                dns[:] = sorted(d for d in dns if d not in
                                {".git", "build", "dist", "__pycache__", "node_modules", ".venv", ".tox", ".mypy_cache", ".pytest_cache"})
                for fn in sorted(fns):
                    errors.extend(scan_file(os.path.join(dp, fn), patterns))
        else:
            errors.extend(scan_file(p, patterns))
    if errors:
        for e in errors:
            print(f"FAIL: {e}", file=sys.stderr)
        return 1
    print(f"OK: leak scan passed ({len(args.paths)} target(s))")
    return 0


if __name__ == "__main__":
    sys.exit(main())
