# SPDX-License-Identifier: GPL-3.0-or-later
"""Red-first tests for tools/ci/check_page_listen.py."""
import sys
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import check_page_listen

ROOT = Path(__file__).resolve().parents[3]
PAGE = ROOT / "tools" / "wavex_page.html"


class PageListenTest(unittest.TestCase):
    def test_repo_page_passes(self):
        self.assertEqual(check_page_listen.check(PAGE.read_text(encoding="utf-8")), [])

    def _page(self, **mutate):
        text = PAGE.read_text(encoding="utf-8")
        if mutate.get("no_counter"):
            text = text.replace("var listen_session = 0;", "")
        if mutate.get("no_increment"):
            text = text.replace("listen_session++;", "").replace("var s = ++listen_session;", "")
        if mutate.get("no_check"):
            text = text.replace("if(s!==listen_session)return;", "")
            text = text.replace("if(x.done||!ac||s!==listen_session)return;", "if(x.done||!ac)return;")
        return text

    def test_a_page_without_a_session_counter_fails(self):
        errors = check_page_listen.check(self._page(no_counter=True))
        self.assertTrue(any("listen_session counter" in e for e in errors), errors)

    def test_a_handler_that_never_checks_the_session_fails(self):
        errors = check_page_listen.check(self._page(no_check=True))
        self.assertTrue(any("older session" in e for e in errors), errors)


if __name__ == "__main__":
    unittest.main()
