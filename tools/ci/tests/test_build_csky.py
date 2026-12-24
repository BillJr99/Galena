# SPDX-License-Identifier: GPL-3.0-or-later
"""Red-first test for tools/build-csky-toolchain.sh's math library build.

The script checks only $H/lib/libmpc.a, so a host that has GMP and MPFR but not MPC rebuilds all three (minutes of
needless compilation). Each library must be guarded by its own archive.
"""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[3]
SCRIPT = ROOT / "tools" / "build-csky-toolchain.sh"


class BuildCskyTest(unittest.TestCase):
    def test_script_exists(self):
        self.assertTrue(SCRIPT.is_file(), "tools/build-csky-toolchain.sh missing")

    def test_each_library_is_built_only_when_its_archive_is_missing(self):
        text = SCRIPT.read_text(encoding="utf-8")
        self.assertRegex(text, r"lib\$\{d,,}\.a",
                         "the library guard does not name each library's own archive")

    def test_a_single_outer_guard_on_libmpc_alone_is_refused(self):
        text = SCRIPT.read_text(encoding="utf-8")
        # the old shape: one `if [ ! -f $H/lib/libmpc.a ]; then` around the whole loop
        outer = re.search(r"if\s+\[\s*! -f \$H/lib/libmpc\.a \]\s*;\s*then\s*\n\s*for d in GMP mpfr mpc", text)
        self.assertIsNone(outer, "the loop is still gated on libmpc.a alone")


if __name__ == "__main__":
    unittest.main()
