#!/usr/bin/env python3
"""Offline behavior tests for tools/ci/push_has_open_pr.py (builds-when-needed-1227 item 4).

The real step talks to `gh`; these tests put a stub `gh` first on PATH and exercise the whole
script across events and refs: a pull request, a dispatch, main, master, a tag, a feature push with
no PR, with one open PR, with two open PRs, and a failed or unparsable lookup.

Run from the repository root:
    python3 -I -m unittest discover -s tools/galena/tests -p 'test_push_pr_reuse.py'
"""
import os
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
SCRIPT = ROOT / "tools" / "ci" / "push_has_open_pr.py"

STUB = """#!/usr/bin/env python3
import os, sys
if os.environ.get("STUB_MODE") == "fail":
    sys.stderr.write("gh pr list failed\\n")
    sys.exit(1)
if os.environ.get("STUB_MODE") == "bad":
    sys.stdout.write("not a number\\n")
    sys.exit(0)
sys.stdout.write(os.environ.get("STUB_COUNT", "0") + "\\n")
"""


class PushHasOpenPrTest(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.bin = Path(self.tmp.name) / "bin"
        self.bin.mkdir()
        stub = self.bin / "gh"
        stub.write_text(STUB, encoding="utf-8")
        stub.chmod(0o755)

    def tearDown(self):
        self.tmp.cleanup()

    def run_check(self, **env):
        e = dict(os.environ)
        e.pop("GITHUB_OUTPUT", None)   # a CI step has it; these tests read stdout
        e["PATH"] = str(self.bin) + os.pathsep + e.get("PATH", "")
        e.setdefault("EVENT_NAME", "push")
        e.setdefault("REF", "refs/heads/topic")
        e.setdefault("BRANCH", "topic")
        e.setdefault("REPOSITORY", "BillJr99/Galena")
        e.update(env)
        proc = subprocess.run([sys.executable, "-I", str(SCRIPT)], capture_output=True,
                              text=True, env=e, cwd=str(ROOT))
        out = {}
        for line in proc.stdout.splitlines():
            if "=" in line:
                key, value = line.split("=", 1)
                out[key] = value
        return proc, out

    def test_a_pull_request_event_builds_its_own_merge_check(self):
        proc, out = self.run_check(EVENT_NAME="pull_request", STUB_MODE="fail")
        self.assertEqual(proc.returncode, 0, proc.stderr)
        self.assertEqual(out, {"skip": "false"})

    def test_a_dispatch_builds(self):
        proc, out = self.run_check(EVENT_NAME="workflow_dispatch", STUB_MODE="fail")
        self.assertEqual(proc.returncode, 0, proc.stderr)
        self.assertEqual(out, {"skip": "false"})

    def test_main_always_builds(self):
        proc, out = self.run_check(REF="refs/heads/main", BRANCH="main", STUB_MODE="fail")
        self.assertEqual(proc.returncode, 0, proc.stderr)
        self.assertEqual(out, {"skip": "false"})

    def test_master_always_builds(self):
        proc, out = self.run_check(REF="refs/heads/master", BRANCH="master", STUB_MODE="fail")
        self.assertEqual(proc.returncode, 0, proc.stderr)
        self.assertEqual(out, {"skip": "false"})

    def test_a_tag_builds(self):
        proc, out = self.run_check(REF="refs/tags/v1.2.3", BRANCH="v1.2.3", STUB_MODE="fail")
        self.assertEqual(proc.returncode, 0, proc.stderr)
        self.assertEqual(out, {"skip": "false"})

    def test_a_feature_push_with_no_open_pull_request_builds(self):
        proc, out = self.run_check(STUB_COUNT="0")
        self.assertEqual(proc.returncode, 0, proc.stderr)
        self.assertEqual(out, {"skip": "false"})

    def test_a_feature_push_with_an_open_pull_request_skips(self):
        proc, out = self.run_check(STUB_COUNT="1")
        self.assertEqual(proc.returncode, 0, proc.stderr)
        self.assertEqual(out, {"skip": "true"})

    def test_two_open_pull_requests_still_skip_the_push(self):
        proc, out = self.run_check(STUB_COUNT="2")
        self.assertEqual(out, {"skip": "true"})

    def test_a_failed_lookup_builds(self):
        proc, out = self.run_check(STUB_MODE="fail")
        self.assertEqual(proc.returncode, 0, proc.stderr)
        self.assertEqual(out, {"skip": "false"})

    def test_an_unparsable_count_builds(self):
        proc, out = self.run_check(STUB_MODE="bad")
        self.assertEqual(proc.returncode, 0, proc.stderr)
        self.assertEqual(out, {"skip": "false"})

    def test_it_writes_github_output_when_the_step_provides_it(self):
        with tempfile.TemporaryDirectory() as tmp:
            out_file = os.path.join(tmp, "output")
            proc, out = self.run_check(GITHUB_OUTPUT=out_file, STUB_COUNT="1")
            self.assertEqual(proc.stdout, "")
            text = Path(out_file).read_text(encoding="utf-8")
        self.assertEqual(text, "skip=true\n")


if __name__ == "__main__":
    unittest.main()
