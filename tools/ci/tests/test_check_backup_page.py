# SPDX-License-Identifier: GPL-3.0-or-later
"""Red-first tests for tools/ci/check_backup_page.py."""
import os
import sys
import tempfile
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import check_backup_page

ROOT = Path(__file__).resolve().parents[3]
PAGE = ROOT / "tools" / "dm32-backup.html"


class BackupPageTest(unittest.TestCase):
    def test_repo_page_passes(self):
        self.assertEqual(check_backup_page.check(PAGE.read_text(encoding="utf-8")), [])

    def _page(self, **mutate):
        text = PAGE.read_text(encoding="utf-8")
        replacements = {
            "no_clear": ("  if (simulate) await dbClear();\n", ""),
            "no_untick": ('  $("rsCal").checked = false;\t// a tick made about the last file must not carry into this one\n', ""),
        }
        for key in mutate:
            old, new = replacements[key]
            assert old in text, f"{key}: pattern not found"
            text = text.replace(old, new)
        return text

    def test_practice_run_that_keeps_resume_data_fails(self):
        errors = check_backup_page.check(self._page(no_clear=True))
        self.assertTrue(any("dbClear" in e for e in errors), errors)

    def test_calibration_tick_that_survives_a_new_file_fails(self):
        errors = check_backup_page.check(self._page(no_untick=True))
        self.assertTrue(any("rsCal" in e for e in errors), errors)


if __name__ == "__main__":
    unittest.main()
