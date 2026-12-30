# SPDX-License-Identifier: MIT
"""A rename preserves a tone on just one side of a channel."""

import os
from pathlib import Path
import struct
import sys

sys.path.insert(0, os.path.abspath(os.path.join(os.path.dirname(__file__), "..")))

import galena_dm32  # noqa: E402
from test_galena_dm32 import AreaTestCase  # noqa: E402


class RenameSingleSide(AreaTestCase):
    def check_rename(self, number, rx, tx, mode, field, value):
        image = bytearray(Path(self.base).read_bytes())
        offset = galena_dm32.RECORDS_BASE + number * galena_dm32.RECORD_SIZE
        struct.pack_into("<HH", image, offset + 22, rx, tx)
        source = Path(self.tmp.name) / "single.img"
        source.write_bytes(image)
        radio = galena_dm32.GalenaDM32Radio(str(source))
        mem = radio.get_memory(number)
        self.assertEqual((mem.tmode, mem.cross_mode, getattr(mem, field)), ("Cross", mode, value))
        mem.name = "Renamed"
        radio.set_memory(mem)
        saved = self.saved(radio)
        again = galena_dm32.GalenaDM32Radio(saved).get_memory(number)
        self.assertEqual(again.name, "Renamed")
        self.assertEqual((again.tmode, again.cross_mode, getattr(again, field)), ("Cross", mode, value))
        raw = self.record_from(saved, number)
        self.assertEqual((int(raw["rxtone"]), int(raw["txtone"])), (rx, tx))

    def test_receive_only_ctcss(self):
        self.check_rename(1, 1000, 0, "->Tone", "ctone", 100.0)

    def test_inverted_transmit_only_dcs(self):
        self.check_rename(4, 0, 0xC09F, "DTCS->", "dtcs", 237)

    def test_receive_only_dcs(self):
        self.check_rename(4, 0x809F, 0, "->DTCS", "rx_dtcs", 237)
