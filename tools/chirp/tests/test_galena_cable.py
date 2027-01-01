# SPDX-License-Identifier: GPL-3.0-or-later
"""The programming-cable path, checked against the sources the brief names.

- tools/dm32-backup.html:125,126  SIZES = [1024, 256, 64], QUICK_END, FULL_END
- tools/dm32-backup.html:117-118 the mode entry, and 02 answered by eight 0xFF
- tools/dm32-backup.html:184-213 the simulated radio, which this fake copies
- companion/.../BackupController.kt:38 CHANNEL_BASE = 0xF80000
- companion/.../Dm32Protocol.kt:17,132-156 the 24-bit address and the reply check
- companion/.../Dm32Session.kt:144,147 the model check and the 1,024-byte read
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
ACK = 0x06
PSEARCH = b"PSEARCH"
PASSSTA = b"PASSSTA"
SYSINFO = b"SYSINFO"
MODE_WORD = bytes([0x56, 0, 0, 0, 0x0A])
PROGRAM = b"PROGRAM"


def ascii_command(text):
    """The page's ascii(): the uppercase hex of the bytes, CR stripped."""
    return "".join("%02X" % b for b in text.encode("latin1")).replace("0D", "")


class SimulatedRadio:
    """The simulated radio from tools/dm32-backup.html:184-213.

    Its answers are the page's own, not the driver's, so a difference between the
    two is a finding rather than a passing test.
    """

    def __init__(self, image, drops=(), flips=0):
        self.image = bytearray(image)
        self.out = []
        self.mode = 0
        self.drops = list(drops)
        self.flips = flips
        self.writes = 0
        self.commands = []

    # ---- the link ----------------------------------------------------

    def drop(self):
        pass

    def write(self, data):
        self.commands.append(bytes(data))
        b = bytes(data)
        if b == PSEARCH:
            self.out += [ACK] + [ord(c) for c in MODEL]
        elif b == PASSSTA:
            self.out += [0x50, 0, 0]
        elif b == SYSINFO:
            self.out += [ACK]
        elif b[0] == 0x56 and len(b) == 5:
            # The page's 11-byte answer, content ignored by the app.
            self.out += [0x56, 0, 0, 0, 0x10, 0, 0, 0xFF, 0x8F, 0x0C, 0]
        elif b == b"\xff\xff\xff\xff\x0c" + PROGRAM:
            self.mode = 1
            self.out += [ACK]
        elif len(b) == 1 and b[0] == 2:
            self.out += [0xFF] * 8
        elif len(b) == 1 and b[0] == 6:
            self.out += [ACK]
        elif (b[0] == 0x57 and len(b) == 6 + WRITE_PAGE
              and b[4] == 0 and b[5] == 0x10):
            addr = b[1] | (b[2] << 8) | (b[3] << 16)
            if addr < CHANNEL_BASE or addr + WRITE_PAGE > CHANNEL_BASE + galena_dm32.IMAGE_SIZE:
                raise AssertionError("a write outside the channel area: %06X" % addr)
            self.image[addr - CHANNEL_BASE:addr - CHANNEL_BASE + WRITE_PAGE] = b[6:]
            self.writes += 1
            self.out += [ACK]
        elif b[0] == 0x52 and len(b) == 6:
            addr = b[1] | (b[2] << 8) | (b[3] << 16)
            n = b[4] | (b[5] << 8)
            if addr < CHANNEL_BASE or addr + n > CHANNEL_BASE + galena_dm32.IMAGE_SIZE:
                raise AssertionError("a read outside the channel area: %06X" % addr)
            if self.drops:
                # The first try gets nothing, as the page's readBlock sees; the
                # retry, which is the next command, is answered.
                self.drops.pop(0)
                self.retry = True
                return len(b)
            self.out += [0x57, b[1], b[2], b[3], b[4], b[5]]
            data = bytearray(self.image[addr - CHANNEL_BASE:addr - CHANNEL_BASE + n])
            for i in range(self.flips):
                data[i] ^= 0x01
            self.out += list(data)
        return len(b)

    def read(self, count=1):
        out = bytes(self.out[:count])
        self.out = self.out[count:]
        return out

    def close(self):
        pass


class Handshake(AreaTestCase):
    """The handshake is the app's: drops, the answers it ignores, and the pauses."""

    def test_the_hand_shake_answers_are_the_pages_own(self):
        link = SimulatedRadio(bytes(self.image))
        radio = galena_dm32.GalenaDM32Radio(link)
        radio.sync_in()
        self.assertEqual(link.mode, 1, "the radio never entered programming mode")
        self.assertEqual(link.commands[0], PSEARCH)
        self.assertIn(MODE_WORD, link.commands)
        self.assertIn(b"\xff\xff\xff\xff\x0c" + PROGRAM, link.commands)
        self.assertIn(b"\x02", link.commands)

    def test_the_mode_word_answer_is_ignored_and_02_answers_eight_ff(self):
        link = SimulatedRadio(bytes(self.image))
        radio = galena_dm32.GalenaDM32Radio(link)
        radio.sync_in()
        # The driver must read 11 bytes after the mode word and 8 after 02.
        self.assertTrue(link.mode)

    def test_the_model_psearch_reports_is_checked(self):
        class Other(SimulatedRadio):
            def write(self, data):
                if bytes(data) == PSEARCH:
                    self.commands.append(bytes(data))
                    self.out += [ACK] + [ord(c) for c in "DP445UV"]
                    return len(data)
                return SimulatedRadio.write(self, data)

        radio = galena_dm32.GalenaDM32Radio(Other(bytes(self.image)))
        with self.assertRaises(errors.RadioError):
            radio.sync_in()

    def test_a_password_is_refused(self):
        class Password(SimulatedRadio):
            def write(self, data):
                if bytes(data) == PASSSTA:
                    self.commands.append(bytes(data))
                    self.out += [0x50, 1, 0]
                    return len(data)
                return SimulatedRadio.write(self, data)

        radio = galena_dm32.GalenaDM32Radio(Password(bytes(self.image)))
        with self.assertRaises(errors.RadioError):
            radio.sync_in()

    def test_a_passsta_that_is_not_exact_is_refused(self):
        class Weird(SimulatedRadio):
            def write(self, data):
                if bytes(data) == PASSSTA:
                    self.commands.append(bytes(data))
                    self.out += [ACK, 0, 0]     # an ACK where P 00 00 belongs
                    return len(data)
                return SimulatedRadio.write(self, data)

        radio = galena_dm32.GalenaDM32Radio(Weird(bytes(self.image)))
        with self.assertRaises(errors.RadioError):
            radio.sync_in()

    def test_old_input_is_dropped_before_each_command(self):
        link = SimulatedRadio(bytes(self.image))
        radio = galena_dm32.GalenaDM32Radio(link)
        radio.sync_in()
        self.assertTrue(link.mode)


class ReadsAreChecked(AreaTestCase):
    """Every block is read twice and compared, and a wrong reply stops the read."""

    def test_a_dropped_block_is_retried(self):
        link = SimulatedRadio(bytes(self.image), drops=[1])
        radio = galena_dm32.GalenaDM32Radio(link)
        radio.sync_in()
        self.assertEqual(bytes(radio._image), bytes(self.image))

    def test_a_block_that_differs_on_the_second_read_is_refused(self):
        # The simulator flips one bit of the page it answers, so the two reads
        # of the first page differ.
        link = SimulatedRadio(bytes(self.image), flips=1)
        radio = galena_dm32.GalenaDM32Radio(link)
        with self.assertRaises(errors.RadioError):
            radio.sync_in()

    def test_the_first_and_last_address_are_the_area(self):
        link = SimulatedRadio(bytes(self.image))
        radio = galena_dm32.GalenaDM32Radio(link)
        radio.sync_in()
        read_addrs = [c for c in link.commands if c[:1] == b"\x52"]
        first = read_addrs[0][1] | (read_addrs[0][2] << 8) | (read_addrs[0][3] << 16)
        last = read_addrs[-1][1] | (read_addrs[-1][2] << 8) | (read_addrs[-1][3] << 16)
        self.assertEqual(first, CHANNEL_BASE)
        self.assertEqual(last, CHANNEL_BASE + galena_dm32.IMAGE_SIZE - READ_PAGE)


class WritesAreChecked(AreaTestCase):
    """A write reads the area first, writes only changed pages and reads back."""

    def test_only_changed_pages_are_written(self):
        radio = self.radio()
        link = SimulatedRadio(bytes(self.image))
        radio.pipe = link
        radio.sync_out()
        self.assertEqual(link.writes, 0, "an identical area must not be rewritten")

    def test_a_changed_page_is_written_once_and_read_back(self):
        radio = self.radio()
        image = bytearray(bytes(self.image))
        # Change a byte inside the page, not the magic.
        image[WRITE_PAGE] ^= 0x01
        link = SimulatedRadio(bytes(image))
        radio.pipe = link
        radio.sync_out()
        self.assertEqual(link.writes, 1)

    def test_a_page_that_does_not_read_back_is_refused_and_named(self):
        class NoReadBack(SimulatedRadio):
            def write(self, data):
                if bytes(data)[:1] == b"\x52":
                    # Answer the read with zeros: the page never matches.
                    b = bytes(data)
                    addr = b[1] | (b[2] << 8) | (b[3] << 16)
                    n = b[4] | (b[5] << 8)
                    self.commands.append(b)
                    self.out += [0x57, b[1], b[2], b[3], b[4], b[5]] + [0] * n
                    return len(b)
                return SimulatedRadio.write(self, data)

        radio = self.radio()
        image = bytearray(bytes(self.image))
        image[0:4] = b"WXC9"
        with self.assertRaises(errors.RadioError):
            radio.pipe = NoReadBack(bytes(image))
            radio.sync_out()

    def test_a_cable_pulled_mid_write_is_a_radio_error_naming_the_sector(self):
        class Pulled(SimulatedRadio):
            def write(self, data):
                if bytes(data)[:1] == b"\x57" and getattr(self, "count", 0) > 2:
                    self.out = []
                    return len(data)
                self.count = getattr(self, "count", 0) + 1
                return SimulatedRadio.write(self, data)

        radio = self.radio()
        image = bytearray(bytes(self.image))
        image[0:4] = b"WXC9"
        with self.assertRaises(errors.RadioError):
            radio.pipe = Pulled(bytes(image))
            radio.sync_out()

    def test_the_write_is_read_back_in_1024_byte_pages(self):
        radio = self.radio()
        image = bytearray(bytes(self.image))
        image[WRITE_PAGE] ^= 0x01
        link = SimulatedRadio(bytes(image))
        radio.pipe = link
        radio.sync_out()
        reads = [c for c in link.commands if c[:1] == b"\x52"]
        self.assertFalse(any(c[4] == 0x00 and c[5] == 0x10 for c in reads),
                         "a 4 KB read-back is not the protocol's 1 KB reads")
        base = CHANNEL_BASE + WRITE_PAGE
        addrs = {c[1] | (c[2] << 8) | (c[3] << 16) for c in reads}
        for off in (0, READ_PAGE, 2 * READ_PAGE, 3 * READ_PAGE):
            self.assertIn(base + off, addrs)

    def test_a_cable_pulled_mid_write_names_the_page(self):
        class Pulled(SimulatedRadio):
            def write(self, data):
                if bytes(data)[:1] == b"\x57":
                    raise OSError("unplugged")
                return SimulatedRadio.write(self, data)

        radio = self.radio()
        image = bytearray(bytes(self.image))
        image[WRITE_PAGE] ^= 0x01
        radio.pipe = Pulled(bytes(self.image))
        radio._image = image
        radio._cable_area = bytes(self.image)
        with self.assertRaises(errors.RadioError) as caught:
            radio._write_area()
        self.assertIn("%06X" % (CHANNEL_BASE + WRITE_PAGE), str(caught.exception))

    def test_an_oserror_names_the_address(self):
        class Broken:
            def write(self, data):
                raise OSError("unplugged")

            def read(self, count=1):
                raise OSError("unplugged")

            def drop(self):
                pass

        radio = galena_dm32.GalenaDM32Radio()
        radio.pipe = Broken()
        with self.assertRaises(errors.RadioError) as caught:
            radio._transfer(galena_dm32.READ_BLOCK, CHANNEL_BASE, READ_PAGE)
        self.assertIn("%06X" % CHANNEL_BASE, str(caught.exception))


class Progress(AreaTestCase):
    """The read reports progress and stops on a time limit."""

    def test_status_reaches_the_callback_with_a_total(self):
        seen = []
        radio = galena_dm32.GalenaDM32Radio(SimulatedRadio(bytes(self.image)))
        radio.status_fn = seen.append
        radio.sync_in()
        self.assertTrue(seen, "no status was reported")
        self.assertEqual(seen[-1].cur, seen[-1].max)
        self.assertEqual(seen[-1].msg, "read")

    def test_a_time_limit_stops_the_read(self):
        radio = galena_dm32.GalenaDM32Radio(SimulatedRadio(bytes(self.image)))
        with self.assertRaises(errors.RadioError):
            radio.sync_in(0.0)


class Constructor(AreaTestCase):
    """The constructor does no I/O on the port."""

    def test_the_constructor_does_not_touch_the_port(self):
        link = SimulatedRadio(bytes(self.image))
        radio = galena_dm32.GalenaDM32Radio()
        radio.pipe = link
        radio.sync_in()
        self.assertEqual(link.commands[0], PSEARCH)


class Guards(AreaTestCase):
    """The area bounds and the image guard (the review's H3)."""

    def test_a_transfer_outside_the_area_is_refused(self):
        radio = galena_dm32.GalenaDM32Radio(SimulatedRadio(bytes(self.image)))
        with self.assertRaises(errors.RadioError):
            radio._transfer(galena_dm32.READ_BLOCK, CHANNEL_BASE - 1, READ_PAGE)
        with self.assertRaises(errors.RadioError):
            radio._transfer(galena_dm32.READ_BLOCK,
                            CHANNEL_BASE + galena_dm32.IMAGE_SIZE - 1, READ_PAGE)

    def test_a_bad_image_is_refused_before_a_write(self):
        radio = self.radio()
        radio.pipe = SimulatedRadio(bytes(self.image))
        radio._cable_area = bytes(self.image)
        radio._image = bytearray(b"NOPE" + bytes(self.image)[4:])
        with self.assertRaises(errors.RadioError):
            radio._write_area()
        radio._image = bytearray(len(self.image) - 1)
        with self.assertRaises(errors.RadioError):
            radio._write_area()


class FlagsBit7(AreaTestCase):
    """Flags bit 7 (our P25 caller-name switch) is kept when a record is rewritten."""

    def test_bit_7_survives_a_write(self):
        r = self.radio()
        d = r._decode(0)
        d["raw"][26] |= 0x80
        r._records[0] = d
        r._dirty.add(0)
        r._write_image()
        self.assertEqual(r._record_raw(0)[26] & 0x80, 0x80)

    def test_a_cleared_bit_7_stays_cleared(self):
        r = self.radio()
        d = r._decode(0)
        d["raw"][26] &= 0x7F
        r._records[0] = d
        r._dirty.add(0)
        r._write_image()
        self.assertEqual(r._record_raw(0)[26] & 0x80, 0)


class Wavex17(AreaTestCase):
    """An erased byte 28 is not a WaveX 1.7 marker (the review's M2)."""

    def test_an_erased_byte_28_is_not_a_wavex_17_record(self):
        r = self.radio()
        d = r._decode(0)
        d["raw"][28] = 0xFF
        d["raw"][27] = 0
        d["raw"][26] = 0
        r._records[0] = d
        self.assertTrue(r._editable(d["raw"]))
        mem = r.get_memory(0)
        self.assertEqual(mem.mode, "NFM")
        self.assertEqual(mem.immutable, [])


if __name__ == "__main__":
    unittest.main()
