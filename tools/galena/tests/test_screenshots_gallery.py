#!/usr/bin/env python3
"""docs/SCREENSHOTS.md must be the output of tools/galena/screenshots/gallery.py.

Run from the repository root:
   python3 -m unittest tools.galena.tests.test_screenshots_gallery
"""
import os
import subprocess
import sys
import tempfile
import unittest

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
GALLERY = os.path.join(ROOT, 'tools', 'galena', 'screenshots', 'gallery.py')
IMGDIR = os.path.join(ROOT, 'docs', 'screenshots')
PAGE = os.path.join(ROOT, 'docs', 'SCREENSHOTS.md')


class GalleryIsCurrent(unittest.TestCase):
    def test_the_page_is_what_the_generator_writes(self):
        with tempfile.TemporaryDirectory() as tmp:
            out = os.path.join(tmp, 'SCREENSHOTS.md')
            subprocess.run(
                [sys.executable, GALLERY, IMGDIR, out],
                cwd=ROOT, check=True, capture_output=True, text=True)
            with open(PAGE, encoding='utf-8') as fh:
                committed = fh.read()
            with open(out, encoding='utf-8') as fh:
                fresh = fh.read()
        self.assertEqual(committed, fresh,
                         'docs/SCREENSHOTS.md is not the output of gallery.py; run it and commit the result')


if __name__ == '__main__':
    unittest.main()
