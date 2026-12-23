# SPDX-License-Identifier: MIT
"""The pinned CHIRP's own API contract: features, image detection, bank model,
staged edits and the standard tone/power field conventions."""

import os
import struct
import sys
import unittest

sys.path.insert(0, os.path.abspath(os.path.join(os.path.dirname(__file__), "..")))

from chirp import chirp_common, directory, errors  # noqa: E402
import galena_dm32  # noqa: E402
from test_galena_dm32 import AreaTestCase  # noqa: E402


class ChirpApi(AreaTestCase):
    def raw_tones(self, path, rec):
        base = galena_dm32.RECORDS_BASE + galena_dm32.RECORD_SIZE * rec
        data = open(path, "rb").read()
        return (str(struct.unpack_from("<H", data, base + 22)[0]),
                str(struct.unpack_from("<H", data, base + 24)[0]))

    def test_get_features_uses_only_pinned_chirp_attributes(self):
        features = self.radio().get_features()
        self.assertTrue(features.has_bank)
        self.assertFalse(features.has_bank_names)

    def test_an_image_is_detected_through_directory(self):
        found = directory.get_radio_by_image(self.base)
        self.assertIsInstance(found, galena_dm32.GalenaDM32Radio)

    def test_a_membership_beyond_the_table_is_refused(self):
        r = self.radio()
        model = r.get_mapping_models()[0]
        banks = model.get_mappings()
        with self.assertRaises(errors.InvalidMemoryLocation):
            model.add_memory_to_mapping(chirp_common.Memory(9999), banks[0])
        have = sum(len(z["members"]) for z in r._zones)
        used = {m for z in r._zones for m in z["members"]}
        n = 0
        while sum(len(z["members"]) for z in r._zones) < galena_dm32.MEMBER_COUNT:
            while n in used:
                n += 1
            bank = banks[n % len(banks)]
            model.add_memory_to_mapping(
                chirp_common.Memory(n % galena_dm32.RECORD_COUNT), bank)
            used.add(n % galena_dm32.RECORD_COUNT)
            n += 1
        total = sum(len(z["members"]) for z in r._zones)
        self.assertEqual(total, galena_dm32.MEMBER_COUNT)
        with self.assertRaises(errors.RadioError):
            model.add_memory_to_mapping(chirp_common.Memory(n), banks[0])

    def test_an_out_of_range_record_is_refused_everywhere(self):
        r = self.radio()
        m = chirp_common.Memory(galena_dm32.RECORD_COUNT)
        m.freq = 146_520_000
        with self.assertRaises(errors.InvalidMemoryLocation):
            r.set_memory(m)
        with self.assertRaises(errors.InvalidMemoryLocation):
            r.erase_memory(galena_dm32.RECORD_COUNT)
        model = r.get_mapping_models()[0]
        with self.assertRaises(errors.InvalidMemoryLocation):
            model.add_memory_to_mapping(m, model.get_mappings()[0])

    def test_a_new_channel_is_editable_and_not_marked_wavex(self):
        r = self.radio()
        mem = chirp_common.Memory(10)
        mem.freq = 146_520_000
        mem.mode = "FM"
        mem.name = "New"
        r.set_memory(mem)
        path = self.saved(r)
        again = galena_dm32.GalenaDM32Radio(path)
        got = again.get_memory(10)
        self.assertIn(got.mode, galena_dm32.EDITABLE_MODES)
        self.assertEqual(got.immutable, [])
        self.assertEqual(got.name, "New")

    def test_chirp_tone_fields_follow_transmit_receive(self):
        r = self.radio()
        mem = chirp_common.Memory(10)
        mem.freq = 146_520_000
        mem.mode = "FM"
        mem.tmode = "Tone"          # CHIRP: transmit CTCSS
        mem.rtone = 100.0
        mem.ctone = 88.5
        r.set_memory(mem)
        rx, tx = self.raw_tones(self.saved(r), 10)
        self.assertEqual(rx, "0")
        self.assertEqual(tx, "1000")

    def test_cross_mode_keeps_tx_and_rx_tones_apart(self):
        r = self.radio()
        mem = chirp_common.Memory(10)
        mem.freq = 146_520_000
        mem.mode = "FM"
        mem.tmode = "Cross"
        mem.cross_mode = "Tone->DTCS"
        mem.rtone = 100.0           # transmit tone
        mem.rx_dtcs = 23            # receive DCS
        r.set_memory(mem)
        rx, tx = self.raw_tones(self.saved(r), 10)
        # DCS 23 packs as the digits 0, 2, 3: 0x8000 | 0x023.
        self.assertEqual(rx, str(0x8023))
        self.assertEqual(tx, "1000")

    def test_a_staged_create_reads_back_and_erases_before_save(self):
        r = self.radio()
        mem = chirp_common.Memory(10)
        mem.freq = 146_520_000
        mem.mode = "FM"
        mem.name = "Staged"
        r.set_memory(mem)
        self.assertEqual(r.get_memory(10).name, "Staged")
        staged = r.get_memory(10)
        staged.name = "Renamed"
        r.set_memory(staged)
        self.assertEqual(r.get_memory(10).name, "Renamed")
        r.erase_memory(10)
        self.assertTrue(r.get_memory(10).empty)
        path = self.saved(r)
        self.assertTrue(galena_dm32.GalenaDM32Radio(path).get_memory(10).empty)

    def test_an_unmodeled_group_flag_survives_a_name_edit(self):
        r = self.radio()
        d = r._decode(1)
        d["raw"][26] |= 0x02
        r._records[1] = d
        r._dirty.add(1)
        mem = r.get_memory(1)
        mem.name = "Renamed"
        r.set_memory(mem)
        path = self.saved(r)
        raw = open(path, "rb").read()
        base = galena_dm32.RECORDS_BASE + galena_dm32.RECORD_SIZE * 1
        self.assertEqual(raw[base + 26] & 0x02, 0x02, "the group flag was dropped")

    def test_bank_membership_queries_return_banks(self):
        r = self.radio()
        model = r.get_mapping_models()[0]
        mem = r.get_memory(0)
        found = model.get_memory_mappings(mem)
        self.assertTrue(found)
        for item in found:
            self.assertIsInstance(item, chirp_common.Bank)

    def test_reordering_a_bank_is_saved(self):
        r = self.radio()
        model = r.get_mapping_models()[0]
        bank = model.get_mappings()[0]
        memories = model.get_mapping_memories(bank)
        mem = memories[0]
        model.set_mapping_index(mem, bank, len(memories) - 1)
        self.assertTrue(r._zones_dirty)
        path = self.saved(r)
        again = galena_dm32.GalenaDM32Radio(path)
        self.assertEqual(again._zones[0]["members"][-1], mem.number)

    def test_an_unsupported_record_cannot_be_erased(self):
        r = self.radio()
        base = galena_dm32.RECORDS_BASE + galena_dm32.RECORD_SIZE * 3
        img = bytearray(r._image)
        img[base + 28] |= 0x80
        r._image = bytes(img)
        with self.assertRaises(errors.InvalidValueError):
            r.erase_memory(3)

    def test_deleting_an_out_of_band_channel_is_allowed(self):
        r = self.radio()
        mem = r.get_memory(0)
        mem.duplex = "+"
        mem.offset = 900_000_000
        mem.empty = True
        r.set_memory(mem)
        self.assertTrue(r.get_memory(0).empty)

    def test_power_values_are_power_level_objects(self):
        r = self.radio()
        levels = r.get_features().valid_power_levels
        self.assertTrue(levels)
        for level in levels:
            self.assertIsInstance(level, chirp_common.PowerLevel)
        mem = chirp_common.Memory(10)
        mem.freq = 146_520_000
        mem.mode = "FM"
        mem.power = levels[-1]
        r.set_memory(mem)
        self.assertIsInstance(self.radio_at(self.saved(r)).get_memory(10).power,
                              chirp_common.PowerLevel)

    def radio_at(self, path):
        return galena_dm32.GalenaDM32Radio(path)


if __name__ == "__main__":
    unittest.main()
