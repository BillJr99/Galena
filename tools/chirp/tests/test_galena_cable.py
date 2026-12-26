# SPDX-License-Identifier: GPL-3.0-or-later
"""The programming-cable path, as the app and the backup form do it.

References in this repository:
- companion/.../BackupController.kt:38   CHANNEL_BASE = 0xF80000
- companion/.../Dm32Protocol.kt:132-156 buildReadFrame / parseReadResponse, absolute address
- companion/.../Dm32Protocol.kt:118     MODE: 0x57 0 0 0 0x0A, eight 0xFF, "PROGRAM", 0x02, 0x06
- companion/.../Dm32Session.kt:147       reads in 1,024-byte pages
- tools/dm32-backup.html:194-213         the simulator: "RD a off len" and
                                        "W a 0 len <4096 bytes>", and ascii() strips CR
"""

import os
import sys
import unittest

sys.path.insert(0, os.path.abspath(os.path.join(os.path.dirname(__file__), "..")))

from chirp import chirp_common, errors  # noqa: E402
import galena_dm32  # noqa: E402
from test_galena_dm32 import AreaTestCase  # noqa: E402

CHANNEL_BASE = 0xF80000
READ_PAGE = 1024
WRITE_PAGE = 4096
MODEL = "DP570UV"
PSEARCH = b"PSEARCH"
MODE_WORD = bytes([0x56, 0, 0, 0, 0x0A])
PROGRAM = b"PROGRAM"


def ascii_command(text):
    """The page's ascii(): the uppercase hex of the bytes, CR stripped."""
    out = "".join("%02X" % b for b in text.encode("latin1"))
    return out.replace("0D", "")


class FakeSerial:
    """The backup form's simulator, so the driver's bytes are checked, not guessed.

    It reads the page's own commands: "RD addr off len" (the command letter, a
    space, the address, a space, the offset, a space, the length) and "W addr 0
    len <payload>", and answers the same way.
    """

    def __init__(self, image):
        self.image = bytearray(image)
        self.commands = []
        self.reads = []
        self.writes = []
        self._answers = []

    # ---- the link ----------------------------------------------------

    def write(self, data):
        self.commands.append(bytes(data))
        if data == PSEARCH:
            # The simulator answers PSEARCH with ACK and the model name.
            self._answers += [b"\x06" + MODEL.encode("latin1")]
        elif data == MODE_WORD:
            self._answers += [b"\x06"]
        elif data[:1] == b"\xff":
            self._answers += [b"\x06"]
        elif data == PROGRAM:
            self._answers += [b"\x06"]
        elif data in (b"\x02", b"\x06"):
            self._answers += [b"\x06"]
        elif data[0] == galena_dm32.READ_BLOCK:
            addr = data[1] | (data[2] << 8) | (data[3] << 16)
            length = data[4] | (data[5] << 8)
            self.reads.append((addr, 0, length))
            # The reply echoes W with the request's address and length.
            base = addr - CHANNEL_BASE
            self._answers += [bytes([galena_dm32.WRITE_BLOCK]) + data[1:],
                              self.image[base:base + length]]
        elif data[0] == galena_dm32.WRITE_BLOCK:
            addr = data[1] | (data[2] << 8) | (data[3] << 16)
            length = data[4] | (data[5] << 8)
            self.writes.append((addr, 0, length, bytes(data[6:])))
            self._answers += [b"\x06"]
        else:
            self._answers += [b"\x06"]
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


class CableAddressesTheArea(AreaTestCase):
    """The area is addressed at 0xF80000, not at zero."""

    def test_a_read_is_addressed_at_the_channel_base(self):
        link = FakeSerial(bytes(self.image))
        galena_dm32.GalenaDM32Radio(link)
        for page, (addr, off, length) in enumerate(link.reads):
            self.assertEqual(addr, CHANNEL_BASE + page * READ_PAGE)

    def test_a_write_is_addressed_at_the_channel_base(self):
        radio = self.radio()
        link = FakeSerial(bytes(self.image))
        radio.set_pipe(link)
        radio.sync_out()
        self.assertTrue(link.writes)
        for page, (addr, off, length, payload) in enumerate(link.writes):
            self.assertEqual(addr, CHANNEL_BASE + page * WRITE_PAGE)


class CableReadPages(AreaTestCase):
    """The app reads in 1,024-byte pages and checks the reply's address and length."""

    def test_the_read_pages_the_area_in_1024_byte_pages(self):
        link = FakeSerial(bytes(self.image))
        galena_dm32.GalenaDM32Radio(link)
        self.assertEqual(link.reads,
                         [(CHANNEL_BASE + off, 0, READ_PAGE)
                          for off in range(0, galena_dm32.IMAGE_SIZE, READ_PAGE)])

    def test_a_reply_for_another_address_is_refused(self):
        class WrongAddress(FakeSerial):
            def write(self, data):
                self.commands.append(bytes(data))
                if data[:1] == b"RD":
                    fields = data[1:].split()
                    addr, off, length = (int(f, 16) for f in fields)
                    self.reads.append((addr, off, length))
                    self._answers += [bytes([0x57]) + data[1:],
                                      self.image[off:off + length]]
                    # Corrupt the echoed address.
                    self._answers[-2] = bytes([0x57]) + b"0000" + data[2:]
                return len(data)

        link = WrongAddress(bytes(self.image))
        with self.assertRaises(errors.RadioError):
            galena_dm32.GalenaDM32Radio(link)

    def test_a_reply_with_a_short_block_is_refused(self):
        class Short(FakeSerial):
            def write(self, data):
                self.commands.append(bytes(data))
                if data[:1] == b"RD":
                    fields = data[1:].split()
                    addr, off, length = (int(f, 16) for f in fields)
                    self.reads.append((addr, off, length))
                    self._answers += [bytes([0x57]) + data[1:],
                                      self.image[off:off + length - 1]]
                return len(data)

        link = Short(bytes(self.image))
        with self.assertRaises(errors.RadioError):
            galena_dm32.GalenaDM32Radio(link)


class CableModeEntry(AreaTestCase):
    """The mode entry is the app's MODE word, eight 0xFF, PROGRAM, 0x02, 0x06."""

    def test_the_hand_off_sends_the_app_mode_sequence(self):
        link = FakeSerial(bytes(self.image))
        galena_dm32.GalenaDM32Radio(link)
        self.assertIn(MODE_WORD, link.commands)
        self.assertIn(b"\xff\xff\xff\xff\x0c" + PROGRAM, link.commands)
        self.assertIn(b"\x02", link.commands)
        self.assertIn(b"\x06", link.commands)

    def test_the_model_word_the_radio_reports_is_checked(self):
        class OtherModel(FakeSerial):
            def write(self, data):
                self.commands.append(bytes(data))
                if data == PSEARCH:
                    self._answers += [b"\x06DP445UV"]
                return len(data)

        link = OtherModel(bytes(self.image))
        with self.assertRaises(errors.RadioError):
            galena_dm32.GalenaDM32Radio(link)

    def test_a_mode_word_that_is_not_answered_is_refused(self):
        class Silent(FakeSerial):
            def write(self, data):
                self.commands.append(bytes(data))
                if data == PSEARCH:
                    self._answers += [b"\x06DP570UV"]
                elif data == MODE_WORD:
                    # No acknowledgement at all.
                    return len(data)
                return len(data)

        link = Silent(bytes(self.image))
        with self.assertRaises(errors.RadioError):
            galena_dm32.GalenaDM32Radio(link)


class CableWritesPages(AreaTestCase):
    """The write is the backup form's: length 0004 (hex) and a 4,096-byte page."""

    def test_the_write_sends_the_page_size_and_a_zero_offset(self):
        radio = self.radio()
        link = FakeSerial(bytes(self.image))
        radio.set_pipe(link)
        radio.sync_out()
        pages = galena_dm32.IMAGE_SIZE // WRITE_PAGE
        self.assertEqual(len(link.writes), pages)
        for addr, off, length, payload in link.writes:
            self.assertEqual(off, 0)
            self.assertEqual(length, WRITE_PAGE)
            self.assertEqual(len(payload), WRITE_PAGE)
        self.assertEqual(b"".join(payload for _, _, _, payload in link.writes),
                         bytes(self.image))

    def test_a_write_that_never_acks_fails_loudly(self):
        class Silent(FakeSerial):
            def write(self, data):
                self.commands.append(bytes(data))
                if data[:1] == b"W":
                    return len(data)
                self._answers += [b"\x06"]
                return len(data)

        radio = self.radio()
        radio.set_pipe(Silent(bytes(self.image)))
        with self.assertRaises(errors.RadioError):
            radio.sync_out()


if __name__ == "__main__":
    unittest.main()
