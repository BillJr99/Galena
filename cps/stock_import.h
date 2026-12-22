// SPDX-License-Identifier: GPL-3.0-or-later
// Reads a stock DM-32UV codeplug file (the 659456-byte OEM .data image the stock CPS saves) into channels and zones.
// Host side only (the codeplug editor, the web tools and the tests); it is not linked into the firmware.
// The layout (offsets, record sizes, bit fields) is the one in WaffleCPS definitions/dm32uv.wcp; see the header
// comment in stock_import.c for the credit.
// Galena changes: Copyright the Galena contributors, SPDX-License-Identifier: GPL-3.0-or-later
#ifndef CPS_STOCK_IMPORT_H
#define CPS_STOCK_IMPORT_H
#include <stddef.h>
#include <stdint.h>

#define CPS_IMAGE_BYTES		659456u
#define CPS_MAX_CHANNELS	4000
#define CPS_MAX_ZONES		250
#define CPS_ZONE_MAX_MEMBERS	64

typedef struct {
	char name[17];
	uint32_t rx_hz, tx_hz;		// 0 if the stored digits are not a frequency
	uint8_t digital;		// 1 for a digital channel
	uint8_t cc, ts;			// color code 0-15 and time slot 1-2 (digital channels; 0 otherwise)
} cps_channel_t;

typedef struct {
	char name[17];
	uint8_t n;
	uint16_t ch[CPS_ZONE_MAX_MEMBERS];	// channel numbers, 0-based
} cps_zone_t;

typedef struct {
	char radio_name[13];
	uint32_t radio_id;
	int n_channels, n_zones;
	cps_channel_t *channels;	// caller's array, room for CPS_MAX_CHANNELS
	cps_zone_t *zones;		// caller's array, room for CPS_MAX_ZONES
} cps_stock_t;

enum { CPS_OK = 0, CPS_ERR_SIZE = -1, CPS_ERR_MODEL = -2, CPS_ERR_COUNT = -3 };

// Parses the image. The caller sets out->channels and out->zones to arrays with room for CPS_MAX_CHANNELS and
// CPS_MAX_ZONES. Returns CPS_OK, or an error and nothing usable in *out: the file is not 659456 bytes, is not for
// a DM-32UV, or carries a channel or zone count past the limits. Never reads outside the buffer.
int cps_stock_import(const uint8_t *img, size_t len, cps_stock_t *out);

#endif
