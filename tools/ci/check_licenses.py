#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Check Galena license, codec/stock blob, and attribution boundaries."""
import argparse
import os
import re
import sys

FORBIDDEN_BLOBS = (b"BFUV32-V2", b"WXCODEC1")
NONCOMMERCIAL_SOURCES = ("Ferrite", "Lodestone", "OpenDMR", "OpenGD77", "OpenDM32", "Hiram")
COPY_CLAIM_RE = re.compile(
    r"\b(?:copied|ported|adapted|taken|derived)\s+from\b[^\n]*\b(" + "|".join(NONCOMMERCIAL_SOURCES) + r")\b",
    re.IGNORECASE,
)
DM32_REF_RE = re.compile(r"DM32-nxdn-p25", re.IGNORECASE)
COMMIT_HEX_RE = re.compile(r"\b[0-9a-f]{7,40}\b")
README_DM32_CREDIT = "DM32-nxdn-p25 by Lyra (XE1POC), GPL-3.0"
SKIP_DIRS = {".git", "build", "dist", "__pycache__", ".venv", "node_modules"}
TEXT_EXTS = {".c", ".h", ".s", ".S", ".py", ".sh", ".js", ".mjs", ".ts", ".kt", ".java", ".md", ".txt", ".yml", ".yaml", ".toml"}
# Inherited WaveX 1.4.1 files that already mentioned DM32-nxdn-p25 before Galena G7.
LEGACY_DM32_FILES = {
    "README.md",
    "THIRD-PARTY-LICENSES.md",
    "src/analog.c",
    "src/dpmr.c",
    "src/dstar.c",
    "src/ysf.c",
    "src/c2/README.txt",
    "src/c2/codec2_fixed_3200.h",
    "tests/dstar_test.c",
}


def is_policy_self_file(rel: str) -> bool:
    norm = rel.replace(os.sep, "/")
    return norm.startswith("tools/ci/check_licenses.py") or norm.startswith("tools/ci/tests/")


def check_root(root: str) -> list[str]:
    errors: list[str] = []
    src_cites_dm32 = False

    for dirpath, dirnames, filenames in os.walk(root):
        dirnames[:] = sorted(d for d in dirnames if d not in SKIP_DIRS)
        for name in sorted(filenames):
            full = os.path.join(dirpath, name)
            rel = os.path.relpath(full, root)
            if is_policy_self_file(rel):
                continue
            try:
                raw = open(full, "rb").read()
            except OSError as exc:
                errors.append(f"{rel}: unreadable ({exc})")
                continue

            # Check for forbidden stock firmware / AMBE codec binary blobs (binary files or .bin/.img/.fw)
            is_binary = (b"\x00" in raw) or name.endswith((".bin", ".img", ".fw", ".btf"))
            if is_binary:
                for marker in FORBIDDEN_BLOBS:
                    if marker in raw:
                        errors.append(f"{rel}: contains forbidden codec/stock binary blob {marker.decode('ascii')}")

            _, ext = os.path.splitext(name)
            if ext not in TEXT_EXTS:
                continue
            try:
                text = raw.decode("utf-8")
            except UnicodeDecodeError:
                continue

            norm_rel = rel.replace(os.sep, "/")
            for lineno, line in enumerate(text.splitlines(), 1):
                if COPY_CLAIM_RE.search(line) and "ideas only" not in line.lower():
                    errors.append(f"{rel}:{lineno}: references noncommercial project as code source")
                if DM32_REF_RE.search(line) and norm_rel not in LEGACY_DM32_FILES:
                    if norm_rel.startswith("src/"):
                        src_cites_dm32 = True
                    if not COMMIT_HEX_RE.search(line):
                        errors.append(f"{rel}:{lineno}: cites DM32-nxdn-p25 without a pinned commit hash")

    if src_cites_dm32:
        readme_path = os.path.join(root, "README.md")
        readme_text = open(readme_path, encoding="utf-8").read() if os.path.isfile(readme_path) else ""
        if README_DM32_CREDIT not in readme_text:
            errors.append(f"README.md: missing required credit line '{README_DM32_CREDIT}' for DM32-nxdn-p25")

    return errors


def main() -> int:
    parser = argparse.ArgumentParser(description="Check Galena license, blob, and attribution rules.")
    parser.add_argument("--root", default=".", help="Repository root to scan")
    args = parser.parse_args()
    errors = check_root(args.root)
    if errors:
        for e in errors:
            print(f"FAIL: {e}", file=sys.stderr)
        return 1
    print(f"OK: license and attribution checks passed for {args.root}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
