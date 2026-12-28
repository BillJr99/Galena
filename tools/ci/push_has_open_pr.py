#!/usr/bin/env python3
"""builds-when-needed-1227 item 4: may this push skip because its branch has an open pull request?

A push and the pull request it feeds test the same head revision, so building both spends the
whole suite twice (52 of 173 shas in the last 7 days). Skip only a push to a feature branch that
has an open pull request. A pull request event still runs its own merge check, which is distinct
per base; tags and workflow_dispatch are never skipped; main and master always build.

Anything unusual (a failed or unparsable `gh pr list`, a missing branch) prints skip=false, so the
safe default is to run the build. Run from the repository root:

    EVENT_NAME=push REF=refs/heads/topic BRANCH=topic REPOSITORY=<owner/repo> \
        GITHUB_OUTPUT=/dev/stdout python3 -I tools/ci/push_has_open_pr.py
"""
import os
import subprocess
import sys


def emit(skip):
    line = "skip=%s\n" % ("true" if skip else "false")
    out = os.environ.get("GITHUB_OUTPUT")
    if out:
        with open(out, "a", encoding="utf-8") as f:
            f.write(line)
    else:
        sys.stdout.write(line)
    return 0


def main():
    if os.environ.get("EVENT_NAME") != "push":
        return emit(False)
    ref = os.environ.get("REF", "")
    if ref.startswith("refs/tags/") or ref in ("refs/heads/main", "refs/heads/master"):
        return emit(False)
    branch = os.environ.get("BRANCH", "")
    repository = os.environ.get("REPOSITORY", "")
    if not branch or not repository:
        return emit(False)
    listed = subprocess.run(
        ["gh", "pr", "list", "--repo", repository, "--head", branch, "--state", "open",
         "--json", "url", "--jq", "length"],
        capture_output=True, text=True,
    )
    if listed.returncode != 0:
        return emit(False)   # a failed lookup must not hide the build
    try:
        open_count = int((listed.stdout or "0").strip())
    except ValueError:
        return emit(False)
    return emit(open_count > 0)


if __name__ == "__main__":
    sys.exit(main())
