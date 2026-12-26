# SPDX-License-Identifier: GPL-3.0-or-later
"""The programming-cable path: the mode-entry hand-off, a one-block read of the
channel area, and the backup form's 4 KB restore pages.

The sequence comes from tools/dm32-backup.html, the upstream restore form:
PSEARCH names the radio, PASSSTA reports the password state, SYSINFO, then the
codeplug address word, then "PROGRAM" and the bytes 0x02 and 0x06; a read is
"R", three address bytes and two length bytes, answered with "W", the request's
address and length, then the data; a write is "W" with a 4,096-byte page.
"""

import os
import sys
import unittest

sys.path.insert(0, os.path.abspath(os.path.join(os.path.dirname(__file__), "..")))

from chirp import chirp_common, errors  # noqa: E402
import galena_dm32  # noqa: E402
from test_galena_dm32 import AreaTestCase  # noqa: E402

ACK = b"\x06"
WRITE_BLOCK = 0x57
WRITE_PAGE = 4096
PSEARCH = b"PSEARCH"
PASSSTA = b"PASSSTA"
SYSINFO = b"SYSINFO"
PROGRAM = b"\xff\xff\xff\xff\x0cPROGRAM"


class FakeSerial:
    """A serial link that answers like the DM-32 programming mode.

    It records every command and page, so a test can assert the byte sequence
    rather than only the result. Each answer is a whole buffer, and a read that
    asks for fewer bytes than an answer holds leaves the rest queued.
    """

    def __init__(self, image):
        self.image = image
        self.commands = []
        self.writes = []
        self.reads = []
        self._answers = []

    # ---- the link ----------------------------------------------------

    def write(self, data):
        self.commands.append(bytes(data))
        if data == PSEARCH:
            # PSEARCH answers ACK then the 7-byte model name.
            self._answers += [ACK + b"DP570UV"]
        elif data == PASSSTA:
            self._answers += [ACK + b"\x00\x00"]
        elif data == SYSINFO:
            self._answers += [ACK]
        elif data == galena_dm32.CODEPLUG_ADDRESS:
            self._answers += [ACK]
        elif data == PROGRAM:
            self._answers += [ACK]
        elif data in (b"\x02", b"\x06"):
            self._answers += [ACK]
        elif data[0] == galena_dm32.READ_BLOCK:
            addr = data[1] | (data[2] << 8) | (data[3] << 16)
            length = data[4] | (data[5] << 8)
            self.reads.append((addr, length))
            # The header and the block are two answers, so a reader that asks
            # for the header first still finds the data.
            self._answers += [bytes([WRITE_BLOCK]) + data[1:6],
                              self.image[addr:addr + length]]
        elif data[0] == WRITE_BLOCK:
            addr = data[1] | (data[2] << 8) | (data[3] << 16)
            self.writes.append((addr, bytes(data[6:])))
            self._answers += [ACK]
        else:
            self._answers += [ACK]
        return len(data)

    def read(self, count=1):
        if not self._answers:
            return b""
        head = self._answers[0]
        out = head[:count]
        if len(head) <= count:
            self._answers.pop(0)
        else:
            self._answers[0] = head[count:]
        return out

    def close(self):
        pass


class CableReadsArea(AreaTestCase):
    """Reading the radio fills the driver's image from the cable."""

    def test_the_cable_reads_the_whole_area_in_one_block(self):
        radio = galena_dm32.GalenaDM32Radio(FakeSerial(bytes(self.image)))
        self.assertEqual(bytes(radio._image), bytes(self.image))

    def test_the_read_pages_the_area_in_two_byte_blocks(self):
        link = FakeSerial(bytes(self.image))
        galena_dm32.GalenaDM32Radio(link)
        size = galena_dm32.GalenaDM32Radio._block_size()
        self.assertEqual(link.reads,
                         [(off, size) for off in range(0, galena_dm32.IMAGE_SIZE, size)])
        self.assertLessEqual(size, 0xFFFF)

    def test_the_hand_off_starts_with_the_backup_forms_mode_sequence(self):
        link = FakeSerial(bytes(self.image))
        galena_dm32.GalenaDM32Radio(link)
        self.assertEqual(link.commands[0], PSEARCH)
        self.assertIn(galena_dm32.CODEPLUG_ADDRESS, link.commands)
        self.assertIn(PROGRAM, link.commands)

    def test_a_cable_image_that_does_not_match_the_area_is_refused(self):
        link = FakeSerial(b"\x00" * galena_dm32.IMAGE_SIZE)
        with self.assertRaises(errors.RadioError):
            galena_dm32.GalenaDM32Radio(link)


class CableRestoresArea(AreaTestCase):
    """The backup form's write is a 4 KB page per command."""

    def test_the_cable_writes_the_area_in_4096_byte_pages(self):
        radio = self.radio()
        link = FakeSerial(bytes(self.image))
        radio.set_pipe(link)
        radio.sync_out()
        pages = galena_dm32.IMAGE_SIZE // WRITE_PAGE
        self.assertEqual(len(link.writes), pages)
        self.assertEqual(link.writes[0][0], 0)
        self.assertEqual(len(link.writes[0][1]), WRITE_PAGE)
        self.assertEqual(link.writes[-1][0], (pages - 1) * WRITE_PAGE)
        self.assertEqual(b"".join(page for _, page in link.writes), bytes(self.image))

    def test_a_write_that_never_acks_fails_loudly(self):
        class Silent(FakeSerial):
            def write(self, data):
                self.commands.append(bytes(data))
                if data[0] == WRITE_BLOCK:
                    # Refuse the page write: no acknowledgement at all.
                    return len(data)
                self._answers += [ACK]
                return len(data)

        radio = self.radio()
        radio.set_pipe(Silent(bytes(self.image)))
        with self.assertRaises((OSError, errors.RadioError)):
            radio.sync_out()


if __name__ == "__main__":
    unittest.main()
