# SPDX-License-Identifier: MIT
"""Verify channel edits and zone membership after saving and reopening the image."""

import os
import sys
import unittest

sys.path.insert(0, os.path.abspath(os.path.join(os.path.dirname(__file__), "..")))

from chirp import chirp_common  # noqa: E402
import galena_dm32  # noqa: E402
from test_galena_dm32 import AreaTestCase  # noqa: E402


class StagedRoundTrip(AreaTestCase):
    def staged(self, number, name, freq):
        mem = chirp_common.Memory(number)
        mem.name = name
        mem.freq = freq
        mem.mode = "FM"
        return mem

    def zone_numbers(self, radio):
        model = radio.get_mapping_models()[0]
        return {bank.get_index(): [m.number for m in model.get_mapping_memories(bank)]
                for bank in model.get_mappings()}

    def record_lines(self, path, rec):
        return [line for line in self.dump(path).splitlines()
                if line.startswith("rec %d " % rec)]

    def test_a_new_channel_edited_again_is_saved_after_reload(self):
        # Stage a free record, edit it again while it is still staged,
        # then save and reload. Both edits must reach the image.
        r = self.radio()
        r.set_memory(self.staged(10, "Staged", 146_520_000))
        edited = r.get_memory(10)
        edited.name = "Renamed"
        edited.freq = 147_000_000
        r.set_memory(edited)
        path = self.saved(r)
        got = galena_dm32.GalenaDM32Radio(path).get_memory(10)
        self.assertEqual(got.name, "Renamed")
        self.assertEqual(got.freq, 147_000_000)
        self.assertEqual(got.mode, "FM")
        self.assertEqual(got.immutable, [])

    def test_an_erased_number_used_again_saves_one_record(self):
        # Erase an in-use record, stage a fresh channel at the same
        # number and put it back in its zone, save and reload. One record line.
        r = self.radio()
        self.assertIn(0, self.zone_numbers(r)[0])
        r.erase_memory(0)
        self.assertNotIn(0, self.zone_numbers(r)[0])
        r.set_memory(self.staged(0, "Reused", 145_000_000))
        model = r.get_mapping_models()[0]
        model.add_memory_to_mapping(r.get_memory(0), model.get_mappings()[0])
        path = self.saved(r)
        after = galena_dm32.GalenaDM32Radio(path)
        zones = self.zone_numbers(after)
        self.assertIn(0, zones[0])
        self.assertEqual(sum(len(members) for members in zones.values()), 6)
        self.assertEqual(len(self.record_lines(path, 0)), 1)
        got = after.get_memory(0)
        self.assertEqual((got.name, got.freq), ("Reused", 145_000_000))

    def test_a_channel_moves_from_one_bank_to_another(self):
        # Take a record out of Home and put it in DX, save and reload.
        # It lands in DX only, once.
        r = self.radio()
        model = r.get_mapping_models()[0]
        home = model.get_mappings()[0]
        dx = model.get_mappings()[2]
        self.assertIn(0, self.zone_numbers(r)[0])
        model.remove_memory_from_mapping(r.get_memory(0), home)
        model.add_memory_to_mapping(r.get_memory(0), dx)
        path = self.saved(r)
        after = galena_dm32.GalenaDM32Radio(path)
        zones = self.zone_numbers(after)
        moved = after.get_memory(0)
        self.assertEqual((moved.name, moved.freq), ("Calling", 146_520_000))
        self.assertEqual([i for i, members in zones.items() for n in members if n == 0], [2])
        self.assertNotIn(0, zones[0])
        self.assertIn(0, zones[2])
        self.assertEqual(sum(len(members) for members in zones.values()), 6)
        self.assertEqual(len(self.record_lines(path, 0)), 1)

    def test_a_new_channel_can_be_put_in_a_zone(self):
        # Stage a new channel, add it to a zone, save and reload.
        r = self.radio()
        r.set_memory(self.staged(10, "Zoned", 146_520_000))
        model = r.get_mapping_models()[0]
        model.add_memory_to_mapping(r.get_memory(10), model.get_mappings()[2])
        path = self.saved(r)
        after = galena_dm32.GalenaDM32Radio(path)
        zones = self.zone_numbers(after)
        self.assertIn(10, zones[2])
        self.assertEqual(sum(len(members) for members in zones.values()), 7)
        self.assertEqual(len(self.record_lines(path, 10)), 1)
        got = after.get_memory(10)
        self.assertEqual((got.name, got.freq), ("Zoned", 146_520_000))


if __name__ == "__main__":
    unittest.main()
