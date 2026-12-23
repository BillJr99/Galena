# SPDX-License-Identifier: MIT
"""Tests for the Galena DM-32 file-only CHIRP driver.

The channel-area fixture is built by the radio's own src/chans.c (make_area), so the driver is
checked against the firmware's encoder rather than a hand-written image. A dump_area helper,
also linked with src/chans.c, decodes a saved image so the tests can prove the radio side reads
what CHIRP wrote and that everything else is untouched.
"""

import os
import struct
import subprocess
import sys
import tempfile
import unittest

sys.path.insert(0, os.path.abspath(os.path.join(os.path.dirname(__file__), "..")))

from chirp import chirp_common, errors  # noqa: E402
import galena_dm32  # noqa: E402

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", "..", ".."))
TESTS = os.path.join(ROOT, "tools", "chirp", "tests")
AREA_SIZE = 0x30000


class AreaTestCase(unittest.TestCase):
    """Builds one image and the two host helpers, then loads it through the driver."""

    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.base = os.path.join(cls.tmp.name, "base.img")
        cls.build_tools()
        cls.image = cls.make_area(cls.base)
        cls.records = []
        for line in cls.dump(cls.base).splitlines():
            if line.startswith("rec "):
                fields = dict(part.split("=", 1) for part in line.split()[2:])
                cls.records.append(fields)

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    @classmethod
    def build_tools(cls):
        cc = os.environ.get("CC", "cc")
        # src/mini.c is the radio's libc. Rename its symbols for the host helpers so
        # they keep the real printf and libc string routines; otherwise the radio's
        # no-op printf silences dump_area on some toolchains.
        renames = [
            "-D%s=host_mini_%s" % (name, name)
            for name in ("memcpy", "memmove", "memset", "memcmp", "strlen",
                         "strcpy", "strncpy", "strcmp", "printf", "abort")
        ]
        mini = os.path.join(cls.tmp.name, "mini_host.o")
        subprocess.run(
            [cc, "-O1", "-w", "-Isrc", "-c", "src/mini.c", "-o", mini, *renames],
            cwd=ROOT, check=True)
        for name in ("make_area", "dump_area"):
            subprocess.run(
                [cc, "-O1", "-w", "-Isrc", "-o", os.path.join(cls.tmp.name, name),
                 os.path.join(TESTS, name + ".c"), "src/chans.c", mini],
                cwd=ROOT, check=True)

    @classmethod
    def make_area(cls, path):
        subprocess.run([os.path.join(cls.tmp.name, "make_area"), path],
                       cwd=ROOT, check=True)
        return open(path, "rb").read()

    @classmethod
    def dump(cls, path):
        out = subprocess.run([os.path.join(cls.tmp.name, "dump_area"), path],
                             cwd=ROOT, check=True, capture_output=True, text=True)
        return out.stdout

    def radio(self):
        r = galena_dm32.GalenaDM32Radio()
        r.load(self.base)
        return r

    def saved(self, radio, name="saved.img"):
        path = os.path.join(self.tmp.name, name)
        radio.save(path)
        return path

    def record_from(self, path, rec):
        line = [line for line in self.dump(path).splitlines()
                if line.startswith("rec %d " % rec)][0]
        return dict(part.split("=", 1) for part in line.split()[2:])

    def record(self, rec):
        return self.records[rec]


class OpenAndRoundTrip(AreaTestCase):
    def test_opens_the_first_channel(self):
        r = self.radio()
        m = r.get_memory(0)
        self.assertEqual(m.name, "Calling")
        self.assertEqual(m.freq, 146520000)
        self.assertEqual(m.mode, "NFM")
        self.assertEqual(r.get_memory(5).name, "SkipMe")

    def test_save_without_an_edit_is_byte_for_byte(self):
        r = self.radio()
        path = self.saved(r)
        self.assertEqual(open(path, "rb").read(), self.image)

    def test_banks_are_the_zones(self):
        r = self.radio()
        banks = r.get_mapping_models()[0].get_mappings()
        self.assertEqual([b.get_name() for b in banks], ["Home", "Repeater", "DX"])
        members = r.get_mapping_models()[0].get_mapping_memories(banks[0])
        self.assertEqual([m.name for m in members], ["Calling", "Town"])


class Edits(AreaTestCase):
    def edit(self, number, **fields):
        r = self.radio()
        m = r.get_memory(number)
        for key, value in fields.items():
            setattr(m, key, value)
        r.set_memory(m)
        return self.saved(r)

    def test_edit_updates_only_that_record(self):
        path = self.edit(0, name="Bench", freq=147000000)
        saved = open(path, "rb").read()
        # Only record 0's 40 bytes may differ: zone table, member list, receive lists and spares stay.
        self.assertEqual(saved[:12288], self.image[:12288])
        self.assertEqual(saved[12288 + 40:], self.image[12288 + 40:])
        self.assertIn(b"Bench", saved)
        self.assertEqual(self.record_from(path, 0)["rx"], "147000000")

    def test_ctcss_round_trips(self):
        path = self.edit(1, tmode="TSQL", rtone=88.5, ctone=88.5)
        rec = self.record_from(path, 1)
        self.assertEqual(rec["rxtone"], "885")
        self.assertEqual(rec["txtone"], "885")

    def test_dcs_normal_and_inverted(self):
        normal = str(0x8000 | 23)
        inverted_rx = str(0x8000 | 0x4000 | 23)
        path = self.edit(1, tmode="DTCS", dtcs=23, dtcs_polarity="NN")
        self.assertEqual(self.record_from(path, 1)["rxtone"], normal)
        self.assertEqual(self.record_from(path, 1)["txtone"], normal)
        path = self.edit(1, tmode="DTCS", dtcs=23, dtcs_polarity="NR")
        self.assertEqual(self.record_from(path, 1)["rxtone"], inverted_rx)
        self.assertEqual(self.record_from(path, 1)["txtone"], normal)

    def test_split_offset_and_receive_only(self):
        path = self.edit(1, duplex="split", offset=440000000)
        self.assertEqual(self.record_from(path, 1)["tx"], "440000000")
        path = self.edit(1, duplex="+", offset=300000)
        self.assertEqual(self.record_from(path, 1)["tx"], "147780000")
        path = self.edit(1, duplex="-", offset=300000)
        self.assertEqual(self.record_from(path, 1)["tx"], "147180000")
        path = self.edit(1, duplex="off", offset=0)
        self.assertEqual(self.record_from(path, 1)["tx"], "0")

    def test_power_and_skip(self):
        path = self.edit(1, power=chirp_common.PowerLevel("High"))
        self.assertEqual(self.record_from(path, 1)["power"], "3")
        m = self.radio().get_memory(0)
        m.skip = "S"
        r = self.radio()
        r.set_memory(m)
        path = self.saved(r)
        raw = open(path, "rb").read()
        flags = raw[12288 + 40 * 0 + 26]
        self.assertEqual(flags & 0x40, 0x40)

    def test_zone_membership_add_and_remove(self):
        r = self.radio()
        model = r.get_mapping_models()[0]
        bank = model.get_mappings()[2]
        member = r.get_memory(0)
        model.add_memory_to_mapping(member, bank)
        path = self.saved(r)
        self.assertIn(b"Calling", open(path, "rb").read())
        after = self.dump(path)
        zone = [line for line in after.splitlines() if line.startswith("zone 2 ")][0]
        # DX already holds SkipMe and DCS; Calling is appended.
        self.assertIn("len=3", zone)
        r2 = galena_dm32.GalenaDM32Radio(path)
        self.assertIn(0, [m.number for m in
                          r2.get_mapping_models()[0].get_mapping_memories(bank)])

    def bank_members(self, radio, index=0):
        model = radio.get_mapping_models()[0]
        bank = model.get_mappings()[index]
        return [m.number for m in model.get_mapping_memories(bank)]

    def test_erase_and_empty_remove_the_record_from_its_zone(self):
        r = self.radio()
        self.assertIn(0, self.bank_members(r))
        r.erase_memory(0)
        path = self.saved(r)
        self.assertNotIn(0, self.bank_members(galena_dm32.GalenaDM32Radio(path)))

        r = self.radio()
        m = r.get_memory(0)
        m.empty = True
        r.set_memory(m)
        path = self.saved(r)
        self.assertNotIn(0, self.bank_members(galena_dm32.GalenaDM32Radio(path)))

    def test_cross_mode_is_transmit_to_receive(self):
        normal = str(0x8000 | 23)
        # CHIRP reads cross_mode as transmit then receive: rtone/ctone are the
        # transmit/receive CTCSS and dtcs/rx_dtcs the transmit/receive DCS.
        for cross, fields, want_rx, want_tx in (
            ("DTCS->Tone", {"dtcs": 23, "ctone": 88.5}, "885", normal),
            ("Tone->DTCS", {"rtone": 88.5, "rx_dtcs": 23}, normal, "885"),
        ):
            r = self.radio()
            m = r.get_memory(1)
            m.tmode = "Cross"
            m.cross_mode = cross
            m.dtcs_polarity = "NN"
            for key, value in fields.items():
                setattr(m, key, value)
            r.set_memory(m)
            path = self.saved(r)
            rec = self.record_from(path, 1)
            self.assertEqual(rec["rxtone"], want_rx, cross)
            self.assertEqual(rec["txtone"], want_tx, cross)
            again = galena_dm32.GalenaDM32Radio(path).get_memory(1)
            self.assertEqual(again.cross_mode, cross)

    def record_from(self, path, rec):
        line = [line for line in self.dump(path).splitlines()
                if line.startswith("rec %d " % rec)][0]
        return dict(part.split("=", 1) for part in line.split()[2:])


class BandRule(AreaTestCase):
    def editable(self, duplex, freq, offset):
        r = self.radio()
        m = r.get_memory(0)
        m.duplex = duplex
        m.freq = freq
        m.offset = offset
        r.set_memory(m)
        return self.saved(r)

    def test_edges_are_accepted(self):
        for target in (144000000, 148000000, 420000000, 450000000):
            path = self.editable("+", 146520000, target - 146520000)
            self.assertEqual(self.record_from(path, 0)["tx"], str(target))

    def test_one_hertz_outside_each_edge_is_refused(self):
        for target in (143999999, 148000001, 419999999, 450000001):
            with self.assertRaises(errors.InvalidValueError):
                self.editable("+", 146520000, target - 146520000)

    def test_off_duplex_skips_the_band_rule(self):
        path = self.editable("off", 146520000, 999999999)
        self.assertEqual(self.record_from(path, 0)["tx"], "0")


if __name__ == "__main__":
    unittest.main()
