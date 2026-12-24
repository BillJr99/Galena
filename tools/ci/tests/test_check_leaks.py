# SPDX-License-Identifier: GPL-3.0-or-later
"""Red-first tests for tools/ci/check_leaks.py."""
import os
import shutil
import subprocess
import sys
import tempfile
import unittest

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", ".."))
SCRIPT = os.path.join(ROOT, "tools", "ci", "check_leaks.py")


class CheckLeaksTest(unittest.TestCase):
    def _run(self, *paths):
        return subprocess.run(
            [sys.executable, SCRIPT, *paths],
            capture_output=True,
            text=True,
        )

    def test_clean_file_passes(self):
        with tempfile.TemporaryDirectory() as td:
            p = os.path.join(td, "clean.txt")
            with open(p, "w", encoding="utf-8") as f:
                f.write("Galena firmware check: 146.520 MHz, 446.000 MHz.\n")
            res = self._run(p)
            self.assertEqual(res.returncode, 0, res.stdout + res.stderr)

    def test_rejects_private_ip_and_local_path(self):
        with tempfile.TemporaryDirectory() as td:
            p = os.path.join(td, "leaky.txt")
            with open(p, "w", encoding="utf-8") as f:
                f.write("host " + ".".join(["192", "168", "1", "42"]) + " path /" + "home/alice/repo\n")
            res = self._run(p)
            self.assertNotEqual(res.returncode, 0, "expected private IP and local path to fail")

    def test_rejects_machine_hostname(self):
        with tempfile.TemporaryDirectory() as td:
            p = os.path.join(td, "host.txt")
            with open(p, "w", encoding="utf-8") as f:
                f.write("built on test-machine" + ".local\n")
            res = self._run(p)
            self.assertNotEqual(res.returncode, 0, "expected a machine hostname to fail")

    def _tracked(self, *names):
        with tempfile.TemporaryDirectory() as td:
            subprocess.run(["git", "init", "-q", td], check=True)
            shutil.copy(os.path.join(ROOT, ".gitignore"), td)
            for n in names:
                os.makedirs(os.path.dirname(os.path.join(td, n)) or td, exist_ok=True)
                open(os.path.join(td, n), "w").close()
            subprocess.run(["git", "add", "."], cwd=td, check=True)
            plain = subprocess.run([sys.executable, SCRIPT, "--tracked"], cwd=td, capture_output=True, text=True)
            subprocess.run(["git", "add", "-f", *names], cwd=td, check=True)
            forced = subprocess.run([sys.executable, SCRIPT, "--tracked"], cwd=td, capture_output=True, text=True)
            return plain, forced

    def test_local_files_are_ignored_and_fail_when_forced_in(self):
        for name in ("local-signing/a.txt", "local-voice/x.c", "local-install.py", "local-install.ps1"):
            with self.subTest(name=name):
                plain, forced = self._tracked(name)
                self.assertEqual(plain.returncode, 0, plain.stderr)
                self.assertEqual(forced.returncode, 1, "a staged local file must fail")
                self.assertIn(name, forced.stderr)

    def test_renamed_voice_source_fails_by_its_includes(self):
        """A new name does not make a voice source file public: what it includes gives it away."""
        with tempfile.TemporaryDirectory() as d:
            subprocess.run(["git", "init", "-q", d], check=True)
            os.makedirs(os.path.join(d, "tests"))
            for name, line in (("start_read.c", '#include "../src/mbe/golay.h"'), ("fine.c", '#include "../src/fsk4.h"')):
                with open(os.path.join(d, "tests", name), "w", encoding="utf-8") as f:
                    f.write(line + "\n")
            subprocess.run(["git", "add", "."], cwd=d, check=True)
            r = subprocess.run([sys.executable, SCRIPT, "--tracked"], cwd=d, capture_output=True, text=True)
            self.assertEqual(r.returncode, 1)
            self.assertIn("tests/start_read.c", r.stderr)
            self.assertNotIn("fine.c", r.stderr)

    def test_voice_source_fails_anywhere(self):
        for name in ("src/ambe.c", "src/codec.h", "src/mbe/mbe2400_tab.c", "src/mbe/golay.c", "tools/installer_carve.js", "src/dstar_voice.inc"):
            with self.subTest(name=name):
                self.assertEqual(self._tracked(name)[1].returncode, 1)
        for name in ("src/c2/codec2_fixed_3200.c", "src/golay23_tab.h", "src/voice.c", "src/digivoice.h", "src/mbe/imbe_dec.c"):
            with self.subTest(name=name):
                self.assertEqual(self._tracked(name)[1].returncode, 0)

    def _private(self, patterns, linked=False):
        """Run a copy of the check in a new clone, or in a worktree of it, on an invented host name."""
        with tempfile.TemporaryDirectory() as td:
            clone = os.path.join(td, "clone")
            subprocess.run(["git", "init", "-q", clone], check=True)
            if patterns is not None:
                os.makedirs(os.path.join(clone, ".git", "info"), exist_ok=True)
                with open(os.path.join(clone, ".git", "info", "leak-patterns.txt"), "w", encoding="utf-8") as f:
                    f.write(patterns)
            where = clone
            if linked:
                subprocess.run(["git", "-C", clone, "-c", "user.name=t", "-c", "user.email=t@example.com",
                                "commit", "-q", "--allow-empty", "-m", "x"], check=True)
                where = os.path.join(td, "linked")
                subprocess.run(["git", "-C", clone, "worktree", "add", "-q", "--detach", where], check=True)
            script = shutil.copy(SCRIPT, where)
            p = os.path.join(where, "note.txt")
            with open(p, "w", encoding="utf-8") as f:
                f.write("built on Zebrabox7\n")
            return subprocess.run([sys.executable, script, p], capture_output=True, text=True)

    def test_private_pattern_is_caught_and_never_printed(self):
        for linked in (False, True):
            with self.subTest(linked=linked):
                res = self._private("zebrabox\\d\n\n", linked)
                out = res.stdout + res.stderr
                self.assertEqual(res.returncode, 1, out)
                self.assertIn("note.txt:1: private pattern", out)
                self.assertNotIn("zebrabox", out.lower())

    def test_missing_private_patterns_file_is_reported(self):
        res = self._private(None)
        self.assertEqual(res.returncode, 0, res.stdout + res.stderr)
        self.assertIn("private patterns file missing", res.stdout)

    def test_invalid_private_pattern_fails_without_printing_it(self):
        res = self._private("zebrabox(\n")
        self.assertNotEqual(res.returncode, 0)
        self.assertIn("not a valid regex", res.stderr)
        self.assertNotIn("zebrabox", (res.stdout + res.stderr).lower())

    def test_rejects_em_dash(self):
        with tempfile.TemporaryDirectory() as td:
            p = os.path.join(td, "dash.md")
            with open(p, "w", encoding="utf-8") as f:
                f.write("This line has an em dash \u2014 reject it.\n")
            res = self._run(p)
            self.assertNotEqual(res.returncode, 0, "expected em dash to fail")

    def test_rejects_token_prefix(self):
        with tempfile.TemporaryDirectory() as td:
            p = os.path.join(td, "tok.txt")
            with open(p, "w", encoding="utf-8") as f:
                f.write("token=" + "ghp_" + "A" * 36 + "\n")
            res = self._run(p)
            self.assertNotEqual(res.returncode, 0, "expected token shape to fail")


    def test_missing_or_non_utf8_file_fails(self):
        """A path the scan cannot read must not pass silently."""
        with tempfile.TemporaryDirectory() as td:
            missing = os.path.join(td, "gone.txt")
            res = self._run(missing)
            self.assertNotEqual(res.returncode, 0, "a missing target must fail")
            blob = os.path.join(td, "blob.bin")
            with open(blob, "wb") as f:
                f.write(b"\xff\xfe\x00not utf-8\n")
            res = self._run(blob)
            self.assertNotEqual(res.returncode, 0, "a non-UTF-8 target must fail")

    def test_generated_directories_are_skipped(self):
        """node_modules and .venv hold third-party code the scan must not read."""
        with tempfile.TemporaryDirectory() as td:
            for d in ("node_modules/pkg", ".venv/lib"):
                os.makedirs(os.path.join(td, d))
                with open(os.path.join(td, d, "x.txt"), "w", encoding="utf-8") as f:
                    f.write("host " + ".".join(["192", "168", "1", "42"]) + "\n")
            res = self._run(td)
            self.assertEqual(res.returncode, 0, res.stdout + res.stderr)

if __name__ == "__main__":
    unittest.main()
