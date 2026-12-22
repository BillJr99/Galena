# SPDX-License-Identifier: GPL-3.0-or-later
from pathlib import Path
import re
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
import check_warning

ROOT = Path(__file__).resolve().parents[3]


class WarningTest(unittest.TestCase):
    def test_repo_carries_the_warning(self):
        self.assertEqual(check_warning.check_root(ROOT), [])

    def test_losing_it_anywhere_fails(self):
        names = ["README.md", check_warning.APP, check_warning.PAGE, *check_warning.SAME]
        texts = {name: (ROOT / name).read_text(encoding="utf-8") for name in names}
        for broken in names:
            with self.subTest(broken=broken), tempfile.TemporaryDirectory() as tmp:
                for name, text in texts.items():
                    if name == broken:
                        text = re.sub("do not use it on a real radio", "", text, flags=re.I)
                    path = Path(tmp) / name
                    path.parent.mkdir(parents=True, exist_ok=True)
                    path.write_text(text, encoding="utf-8")
                self.assertTrue(check_warning.check_root(Path(tmp)))


if __name__ == "__main__":
    unittest.main()
