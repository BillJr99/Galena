# SPDX-License-Identifier: GPL-3.0-or-later
"""Red-first tests for tools/ci/check_licenses.py."""
import os
import subprocess
import sys
import tempfile
import unittest

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", ".."))
SCRIPT = os.path.join(ROOT, "tools", "ci", "check_licenses.py")


class CheckLicensesTest(unittest.TestCase):
    def _run(self, root_dir):
        return subprocess.run(
            [sys.executable, SCRIPT, "--root", root_dir],
            capture_output=True,
            text=True,
        )

    def test_clean_tree_passes(self):
        with tempfile.TemporaryDirectory() as td:
            os.makedirs(os.path.join(td, "src"))
            with open(os.path.join(td, "README.md"), "w", encoding="utf-8") as f:
                f.write("# Galena\n")
            with open(os.path.join(td, "src", "ok.c"), "w", encoding="utf-8") as f:
                f.write("// SPDX-License-Identifier: GPL-3.0-or-later\nint main(void) { return 0; }\n")
            res = self._run(td)
            self.assertEqual(res.returncode, 0, res.stdout + res.stderr)

    def test_rejects_codec_and_stock_firmware_markers(self):
        with tempfile.TemporaryDirectory() as td:
            os.makedirs(os.path.join(td, "src"))
            with open(os.path.join(td, "src", "blob.bin"), "wb") as f:
                f.write(b"\x00\x01WXCODEC1\x00\x02")
            res = self._run(td)
            self.assertNotEqual(res.returncode, 0, "expected WXCODEC1 blob to fail")

    def test_rejects_noncommercial_code_copy_claim(self):
        with tempfile.TemporaryDirectory() as td:
            os.makedirs(os.path.join(td, "src"))
            with open(os.path.join(td, "src", "bad.c"), "w", encoding="utf-8") as f:
                f.write("// Copied from Ferrite crates/ferrite-core\n")
            res = self._run(td)
            self.assertNotEqual(res.returncode, 0, "expected noncommercial code source claim to fail")

    def test_rejects_dm32_nxdn_p25_without_pinned_commit(self):
        with tempfile.TemporaryDirectory() as td:
            os.makedirs(os.path.join(td, "src"))
            with open(os.path.join(td, "README.md"), "w", encoding="utf-8") as f:
                f.write("# Galena\n")
            with open(os.path.join(td, "src", "p25.c"), "w", encoding="utf-8") as f:
                f.write("// Adapted from DM32-nxdn-p25\n")
            res = self._run(td)
            self.assertNotEqual(res.returncode, 0, "expected DM32-nxdn-p25 citation without commit to fail")

    def test_accepts_dm32_nxdn_p25_with_commit_and_readme_credit(self):
        with tempfile.TemporaryDirectory() as td:
            os.makedirs(os.path.join(td, "src"))
            with open(os.path.join(td, "README.md"), "w", encoding="utf-8") as f:
                f.write("DM32-nxdn-p25 by Lyra (XE1POC), GPL-3.0 at de87681426d3\n")
            with open(os.path.join(td, "src", "p25.c"), "w", encoding="utf-8") as f:
                f.write("// Adapted from DM32-nxdn-p25 (GPL-3.0, lyra XE1POC) src/p25.c at de87681426d3.\n")
            res = self._run(td)
            self.assertEqual(res.returncode, 0, res.stdout + res.stderr)


if __name__ == "__main__":
    unittest.main()
