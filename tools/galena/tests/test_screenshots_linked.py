#!/usr/bin/env python3
"""The screenshot folders and the pages that show them must agree.

Fails when a page links a picture that is not in the repository, or when a
picture in docs/screenshots is shown by no page. Also enforces the size limits
of the screenshot card: each PNG under 200 KB and the branch's whole set under
15 MB. Run from the repository root:
   python3 -m unittest tools.galena.tests.test_screenshots_linked
"""
import os
import re
import unittest

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
IMG = os.path.join(ROOT, 'docs', 'screenshots')
PAGES = ['README.md', os.path.join('docs', 'SCREENSHOTS.md')]
MAX_FILE = 200 * 1024
MAX_TOTAL = 15 * 1024 * 1024


class ScreenshotsLinked(unittest.TestCase):
    def test_linked_pictures_exist(self):
        missing = []
        for page in PAGES:
            text = open(os.path.join(ROOT, page), encoding='utf-8').read()
            for name in re.findall(r'docs/screenshots/([A-Za-z0-9._-]+\.png)', text):
                if not os.path.exists(os.path.join(IMG, name)):
                    missing.append('%s -> %s' % (page, name))
        self.assertEqual(missing, [], 'linked pictures missing: %s' % missing)

    def test_every_picture_is_linked(self):
        linked = set()
        for page in PAGES:
            text = open(os.path.join(ROOT, page), encoding='utf-8').read()
            linked |= set(re.findall(r'docs/screenshots/([A-Za-z0-9._-]+\.png)', text))
        files = {f for f in os.listdir(IMG) if f.endswith('.png')}
        self.assertEqual(sorted(files - linked), [], 'pictures no page shows')

    def test_sizes(self):
        total = 0
        big = []
        for f in sorted(os.listdir(IMG)):
            if not f.endswith('.png'):
                continue
            n = os.path.getsize(os.path.join(IMG, f))
            total += n
            if n > MAX_FILE:
                big.append((f, n))
        self.assertEqual(big, [], 'PNGs over 200 KB: %s' % big)
        self.assertLessEqual(total, MAX_TOTAL, 'screenshot set is over 15 MB')


if __name__ == '__main__':
    unittest.main()
