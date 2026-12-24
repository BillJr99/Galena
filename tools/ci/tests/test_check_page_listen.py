# SPDX-License-Identifier: GPL-3.0-or-later
"""Tests for tools/ci/check_page_listen.py, which runs the page's Listen control in Node."""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import check_page_listen

ROOT = Path(__file__).resolve().parents[3]
PAGE = ROOT / "tools" / "wavex_page.html"


@unittest.skipUnless(check_page_listen.shutil.which("node"), "node is not installed")
class PageListenTest(unittest.TestCase):
    def test_repo_page_passes(self):
        self.assertEqual(check_page_listen.check(PAGE.read_text(encoding="utf-8"), str(ROOT)), [])

    def test_main_s_unpatched_page_is_rejected(self):
        """The rule this check exists for: without a session number, a late response installs its reader."""
        text = PAGE.read_text(encoding="utf-8")
        broken = text.replace("var listen_session = 0;", "// no session counter")
        broken = broken.replace("if(s!==listen_session)return;", "")
        errors = check_page_listen.check(broken, str(ROOT))
        self.assertTrue(errors, "an unpatched Listen control must be refused")

    def test_a_page_whose_listen_block_moved_is_rejected(self):
        text = PAGE.read_text(encoding="utf-8").replace("// ---- POCSAG", "// ---- pagers")
        self.assertTrue(check_page_listen.check(text, str(ROOT)), "the check must not pass without running the page")


if __name__ == "__main__":
    unittest.main()
