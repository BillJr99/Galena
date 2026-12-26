# SPDX-License-Identifier: GPL-3.0-or-later
"""The programming-cable path: enter programming mode, read the area over the
serial link in one block, and restore it block by block.

The sequence and the block sizes come from tools/dm32-backup.html, the upstream
restore form: PROG, the shifted quick-and-flash key sequence, PSEARCH, PASSSTA,
SYSINFO, then PROG and PASSSTA again; the read starts with "RD 1 0" (RD 1 = read
data) and "R 0" (read one block); the restore writes "W 0" (write one block)
with the address length, a zero offset, and the payload.
"""

import os
import sys
import unittest

sys.path.insert(0, os.path.abspath(os.path.join(os.path.dirname(__file__), "..")))

from chirp import chirp_common, errors  # noqa: E402
import galena_dm32  # noqa: E402
from test_galena_dm32 import AreaTestCase  # noqa: E402

# The upstream page's SIZES table, in the order it lists them.
BLOCK_SIZES = (4096, 8192, 16384, 32768, 65536, 131072)


class FakeSerial:
    """A serial link that answers like the DM-32 programming mode.

    It records every command and every block the driver reads, so a test can
    assert the byte sequence rather than only the result.
    """

    def __init__(self, image):
        self.image = image
        self.commands = []
        self.reads = []
        self.writes = []
        self._pending = b""

    # ---- the link ----------------------------------------------------

    def write(self, data):
        text = data.decode("latin1").strip()
        self.commands.append(text)
        if text == "PROG":
            self._pending = b"\r\nPROG\r\n"
        elif text.startswith("RD "):
            addr, off = (int(p) for p in text.split()[1:3])
            size = self._size_for(off)
            self.reads.append((addr, off, size))
            self._pending = bytes([0x06]) + self.image[off:off + size]
        elif text == "R 0":
            addr, off, size = self.reads[-1]
            self._pending = bytes([0x06]) + self.image[off:off + size]
        elif text.startswith("W "):
            parts = text.split()
            self.writes.append((int(parts[1]), int(parts[4]), int(parts[3]), text))
            self._pending = bytes([0x06])
        else:
            # The shifted key sequence, PSEARCH, PASSSTA and SYSINFO all answer.
            self._pending = bytes([0x06])
        return len(data)

    def read(self, count=1):
        out, self._pending = self._pending[:count], self._pending[count:]
        return out

    @staticmethod
    def _size_for(off):
        for size in BLOCK_SIZES:
            if off + size <= galena_dm32.IMAGE_SIZE:
                return size
        raise AssertionError("no block size covers offset %d" % off)

    def close(self):
        pass


class CableReadsArea(AreaTestCase):
    """Reading the radio fills the driver's image from the cable."""

    def test_the_cable_reads_the_whole_area_in_one_block(self):
        radio = galena_dm32.GalenaDM32Radio(FakeSerial(bytes(self.image)))
        self.assertEqual(bytes(radio._image), bytes(self.image))

    def test_the_read_starts_with_the_mode_and_the_one_block_command(self):
        link = FakeSerial(bytes(self.image))
        galena_dm32.GalenaDM32Radio(link)
        self.assertEqual(link.commands[0], "PROG")
        self.assertIn("RD 1 0", link.commands)
        self.assertIn("R 0", link.commands)
        self.assertEqual(link.reads[0][2], 131072)

    def test_a_cable_image_that_does_not_match_the_area_is_refused(self):
        link = FakeSerial(b"\x00" * galena_dm32.IMAGE_SIZE)
        with self.assertRaises(errors.RadioError):
            galena_dm32.GalenaDM32Radio(link)


class CableRestoresArea(AreaTestCase):
    """The backup form's write is one block per command."""

    def test_the_cable_writes_the_whole_area_in_one_block(self):
        radio = self.radio()
        link = FakeSerial(bytes(self.image))
        radio.set_pipe(link)
        radio.sync_out()
        self.assertEqual(len(link.writes), 1)
        addr, off, length, text = link.writes[0]
        self.assertEqual((addr, off, length), (1, 0, galena_dm32.IMAGE_SIZE))
        self.assertTrue(text.startswith("W 0 "))
        self.assertEqual(text.split()[3], str(galena_dm32.IMAGE_SIZE))

    def test_a_write_that_never_acks_fails_loudly(self):
        class Silent(FakeSerial):
            def write(self, data):
                self.commands.append(data.decode("latin1").strip())
                if data.startswith(b"W "):
                    self._pending = b""
                return len(data)

        radio = self.radio()
        radio.set_pipe(Silent(bytes(self.image)))
        with self.assertRaises((OSError, errors.RadioError)):
            radio.sync_out()


if __name__ == "__main__":
    unittest.main()
