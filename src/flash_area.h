// SPDX-License-Identifier: GPL-3.0-or-later
// The data-flash areas this firmware may erase or write. Kept as an inline so the host test can check
// exactly the same edges the radio does.
#pragma once
#include <stdint.h>
#include "flash.h"

static inline int flash_area_ok(uint32_t addr)
{
	// only WaveX's own areas: the settings, the boot picture (40 sectors at 0x720000), the N6 street
	// map the user loaded (0x748000..0x7F7FFF), the DMR ID database; never the stock codeplug,
	// calibration or contacts below 0x700000.
	return addr == FLASH_SETTINGS || addr == FLASH_SETTINGS2 ||
	       (addr >= 0x720000u && addr <= 0x747000u) ||	// the boot picture's 40 sector starts
	       (addr >= FLASH_MAP && addr < FLASH_MAP_END) ||
	       (addr >= FLASH_IDDB && addr < FLASH_RPT_END);	// the ID database, track, channels, satellites, repeaters
}
