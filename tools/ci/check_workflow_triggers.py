#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Verify every GitHub Actions workflow uses workflow_dispatch only."""
import argparse
import os
import re
import sys

ALLOWED_TRIGGERS = {"workflow_dispatch"}
# Workflows that existed before G2-1 (the inherited CI and the release CI keep their
# push and tag triggers). Every other workflow must be dispatch-only.
LEGACY_EXEMPT = {"ci.yml", "galena-release.yml"}


def extract_triggers(text: str) -> list[str]:
    """Parse top-level `on:` trigger keys from a GitHub Actions YAML file without PyYAML."""
    lines = text.splitlines()
    triggers: list[str] = []
    i = 0
    while i < len(lines):
        raw = lines[i]
        stripped = raw.split("#", 1)[0].rstrip()
        if not stripped:
            i += 1
            continue
        # Match top-level `on:` (unindented)
        m = re.match(r"^on\s*:\s*(.*)$", stripped)
        if not m:
            i += 1
            continue
        rest = m.group(1).strip()
        if rest:
            if rest.startswith("[") and rest.endswith("]"):
                for item in rest[1:-1].split(","):
                    tok = item.strip().strip("'\"")
                    if tok:
                        triggers.append(tok)
            else:
                triggers.append(rest.strip("'\""))
            return triggers
        # Block mapping under `on:`
        i += 1
        base_indent: int | None = None
        while i < len(lines):
            sub_raw = lines[i]
            sub = sub_raw.split("#", 1)[0].rstrip()
            if not sub.strip():
                i += 1
                continue
            indent = len(sub_raw) - len(sub_raw.lstrip(" "))
            if indent == 0:
                break
            if base_indent is None:
                base_indent = indent
            if indent == base_indent:
                km = re.match(r"^\s*([A-Za-z0-9_-]+)\s*:", sub)
                if km:
                    triggers.append(km.group(1))
            i += 1
        return triggers
    return triggers


def check_dir(workflows_dir: str) -> list[str]:
    errors: list[str] = []
    if not os.path.isdir(workflows_dir):
        return [f"workflows directory not found: {workflows_dir}"]
    files = sorted(
        f for f in os.listdir(workflows_dir)
        if f.endswith(".yml") or f.endswith(".yaml")
    )
    if not files:
        return [f"no workflow files found in {workflows_dir}"]
    for name in files:
        if name in LEGACY_EXEMPT:
            continue
        path = os.path.join(workflows_dir, name)
        with open(path, encoding="utf-8") as f:
            text = f.read()
        triggers = extract_triggers(text)
        if not triggers:
            errors.append(f"{path}: missing `on:` triggers")
            continue
        bad = [t for t in triggers if t not in ALLOWED_TRIGGERS]
        if bad:
            errors.append(f"{path}: disallowed trigger(s): {', '.join(bad)} (only workflow_dispatch allowed)")
    return errors


def main() -> int:
    parser = argparse.ArgumentParser(description="Check GitHub workflow triggers are workflow_dispatch only.")
    parser.add_argument("--dir", default=".github/workflows", help="Workflows directory to scan")
    args = parser.parse_args()
    errors = check_dir(args.dir)
    if errors:
        for e in errors:
            print(f"FAIL: {e}", file=sys.stderr)
        return 1
    print(f"OK: workflow triggers in {args.dir} are workflow_dispatch only")
    return 0


if __name__ == "__main__":
    sys.exit(main())
