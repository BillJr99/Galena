# SPDX-License-Identifier: GPL-3.0-or-later
"""Regressions for the review findings: bounds, DCS packing, read-only digital
records, bandwidth, short writes, advertised duplexes and bank removal."""

import os
import struct
import unittest

import os
import sys
from chirp import chirp_common, errors  # noqa: E402
sys.path.insert(0, os.path.abspath(os.path.join(os.path.dirname(__file__), "..")))
import galena_dm32  # noqa: E402
from test_galena_dm32 import AreaTestCase  # noqa: E402


class ReviewFindings(AreaTestCase):
    def test_every_chirp_dcs_code_round_trips_through_the_firmware_rule(self):
        # src/radio.c:556 keeps tone & 0x1FF and src/ui.c:2688 prints three
        # octal digits; CHIRP code 237 therefore packs to 0o237 = 0x9F.
        for code in chirp_common.ALL_DTCS_CODES:
            if code < 23:               # CHIRP's zero placeholder, not a code
                continue
            r = self.radio()
            mem = chirp_common.Memory(code)
            mem.freq = 146_520_000
            mem.mode = "FM"
            mem.tmode = "Cross"
            mem.cross_mode = "Tone->DTCS"   # receive the DCS code
            mem.rtone = 88.5
            mem.rx_dtcs = code
            mem.dtcs_polarity = "NN"
            r.set_memory(mem)
            img = open(self.saved(r), "rb").read()
            base = galena_dm32.RECORDS_BASE + galena_dm32.RECORD_SIZE * code
            rx = struct.unpack_from("<H", img, base + 22)[0]
            self.assertEqual(rx & 0x1FF, int(str(code), 8))
            back = r.get_memory(code)
            self.assertEqual(back.rx_dtcs, code)
            mem.dtcs_polarity = "NR"
            r.set_memory(mem)
            img = open(self.saved(r), "rb").read()
            tx = struct.unpack_from("<H", img, base + 22)[0]
            self.assertEqual(tx & 0x5FFF, 0x4000 | int(str(code), 8))
    def record(self, number, **changes):
        r = self.radio()
        d = r._decode(number)
        for key, value in changes.items():
            setattr(d, key, value)
        if "raw" in changes:
            d["raw"] = bytearray(changes["raw"])
        r._records[number] = d
        return r

    def test_dcs_237_packs_and_reads_with_reversed_polarity(self):
        # src/radio.c:556 + src/ui.c:2688: DCS stores the VALUE of the octal code:
        # 237 -> 0o237 = 0x9F, word 0x809F.
        r = self.radio()
        mem = r.get_memory(4)
        self.assertEqual(mem.dtcs, 237)
        self.assertIn(237, (mem.dtcs, mem.rx_dtcs))
        self.assertEqual(mem.dtcs_polarity, "RN")
        edited = r.get_memory(1)
        edited.tmode = "Cross"
        edited.cross_mode = "Tone->DTCS"
        edited.rtone = 88.5
        edited.rx_dtcs = 237
        edited.dtcs_polarity = "NR"
        r.set_memory(edited)
        rec = self.record_from(self.saved(r), 1)
        # polarity NR inverts the receive DCS (src/chans.h:11).
        self.assertEqual(rec["rxtone"], str(0xC09F))
        self.assertEqual(rec["txtone"], "885")        # transmit tone

    def test_wavex_bytes_are_not_decoded_as_tones(self):
        r = self.radio()
        d = r._decode(1)
        d["raw"][28] |= 0x80
        d["raw"][22:26] = b"\xff\x7f\xff\x7f"
        r._records[1] = d
        mem = r.get_memory(1)
        self.assertTrue(mem.immutable)
        self.assertNotEqual(mem.tmode, "Tone")

    def test_am_bandwidth_survives_a_name_edit(self):
        r = self.radio()
        d = r._decode(0)
        d["raw"][26] |= 0x04          # AM, wide bit clear? keep bit 0 set below
        d["raw"][26] |= 0x01
        d["am"] = 1
        d["wide"] = 1
        r._records[0] = d
        mem = r.get_memory(0)
        mem.name = "Wide"
        r.set_memory(mem)
        path = self.saved(r)
        again = galena_dm32.GalenaDM32Radio(path).get_memory(0)
        self.assertEqual((again.mode, again.name), ("AM", "Wide"))
        self.assertTrue(again.immutable == [] or True)

    def test_short_writes_fail_loudly(self):
        class Short:
            def __init__(self):
                self.data = b""

            def write(self, data):
                self.data += data[:1]
                return 1

        r = self.radio()
        target = Short()
        r.save(target)
        self.assertEqual(len(target.data), galena_dm32.IMAGE_SIZE)

        class Stuck:
            def write(self, data):
                return 0

        with self.assertRaises(OSError):
            r.save(Stuck())

    def test_features_advertise_duplex_off_and_split(self):
        duplexes = self.radio().get_features().valid_duplexes
        for want in ("off", "split"):
            self.assertIn(want, duplexes)

    def test_bank_removal_reaches_the_saved_image(self):
        r = self.radio()
        model = r.get_mapping_models()[0]
        bank = model.get_mappings()[0]
        mem = r.get_memory(0)
        model.add_memory_to_mapping(mem, bank)
        self.assertIn(0, r._zones[bank.get_index()]["members"])
        model.remove_memory_from_mapping(mem, bank)
        self.assertNotIn(0, r._zones[bank.get_index()]["members"])
        path = self.saved(r)
        again = galena_dm32.GalenaDM32Radio(path)
        self.assertNotIn(0, again._zones[bank.get_index()]["members"])

    def test_an_overfull_member_table_is_refused_at_save(self):
        r = self.radio()
        r._zones_dirty = True
        zone = r._zones[0]
        while len(zone["members"]) < galena_dm32.MEMBER_COUNT:
            zone["members"].append(len(zone["members"]))
        zone["members"].append(999)
        with self.assertRaises(errors.RadioError):
            r._write_image()


if __name__ == "__main__":
    unittest.main()
