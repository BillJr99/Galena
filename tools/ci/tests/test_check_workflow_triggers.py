# SPDX-License-Identifier: GPL-3.0-or-later
"""Red-first tests for tools/ci/check_workflow_triggers.py."""
import os
import subprocess
import sys
import tempfile
import unittest

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", ".."))
SCRIPT = os.path.join(ROOT, "tools", "ci", "check_workflow_triggers.py")


class WorkflowTriggersTest(unittest.TestCase):
    def _run(self, workflows_dir):
        return subprocess.run(
            [sys.executable, SCRIPT, "--dir", workflows_dir],
            capture_output=True,
            text=True,
        )

    def test_accepts_workflow_dispatch_only(self):
        with tempfile.TemporaryDirectory() as td:
            with open(os.path.join(td, "ci.yml"), "w", encoding="utf-8") as f:
                f.write("name: CI\non:\n  workflow_dispatch:\njobs:\n  test:\n    runs-on: ubuntu-latest\n")
            res = self._run(td)
            self.assertEqual(res.returncode, 0, res.stdout + res.stderr)

    def test_rejects_push_and_pull_request_triggers(self):
        with tempfile.TemporaryDirectory() as td:
            with open(os.path.join(td, "bad.yml"), "w", encoding="utf-8") as f:
                f.write("name: Bad\non:\n  push:\n  workflow_dispatch:\njobs:\n  test:\n    runs-on: ubuntu-latest\n")
            res = self._run(td)
            self.assertNotEqual(res.returncode, 0, "expected push trigger to fail")
            self.assertIn("push", res.stdout + res.stderr)

    def test_rejects_schedule_and_inline_list_triggers(self):
        with tempfile.TemporaryDirectory() as td:
            with open(os.path.join(td, "sched.yml"), "w", encoding="utf-8") as f:
                f.write("name: Sched\non: [push, pull_request]\njobs:\n  test:\n    runs-on: ubuntu-latest\n")
            res = self._run(td)
            self.assertNotEqual(res.returncode, 0, "expected inline list trigger to fail")

    def test_exempts_only_named_legacy_workflows(self):
        with tempfile.TemporaryDirectory() as td:
            with open(os.path.join(td, "ci.yml"), "w", encoding="utf-8") as f:
                f.write("name: ci\non:\n  push:\n  workflow_dispatch:\n")
            self.assertEqual(self._run(td).returncode, 0)
            with open(os.path.join(td, "other.yml"), "w", encoding="utf-8") as f:
                f.write("name: other\non:\n  push:\n")
            self.assertNotEqual(self._run(td).returncode, 0)

    def test_real_repo_workflows_are_dispatch_only(self):
        wf_dir = os.path.join(ROOT, ".github", "workflows")
        self.assertTrue(os.path.isdir(wf_dir), "expected .github/workflows to exist")
        res = self._run(wf_dir)
        self.assertEqual(res.returncode, 0, res.stdout + res.stderr)


if __name__ == "__main__":
    unittest.main()
