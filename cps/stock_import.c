// SPDX-License-Identifier: GPL-3.0-or-later
// Stock DM-32UV codeplug import. The layout comes from WaffleCPS, file definitions/dm32uv.wcp (commit 896348513, GPL-3.0,
// compuvin): where the model, radio name and ID, the channel and zone counts, and the channel and zone records sit in
// the 659456-byte .data image, and the fields of a record. Ported from WaffleCPS definitions/dm32uv.wcp (GPL-3.0,
// compuvin), re-written as C for Galena; no code is copied, the offsets are.
// Galena changes: Copyright the Galena contributors, SPDX-License-Identifier: GPL-3.0-or-later
#include <string.h>
#include "stock_import.h"

// Records are in 4 KB pages: channels 48 bytes (84 in the first page, which starts 0x10 in, then 85 a page), zones 145
// bytes (28 a page, the same way)
static size_t ch_at(int i) { return i < 84 ? 0x21010u + 48u * (unsigned)i : 0x22000u + 0x1000u * (unsigned)((i - 84) / 85) + 48u * (unsigned)((i - 84) % 85); }
static size_t zn_at(int i) { return i < 28 ? 0x11010u + 145u * (unsigned)i : 0x12000u + 0x1000u * (unsigned)((i - 28) / 28) + 145u * (unsigned)((i - 28) % 28); }

static void text(char *dst, const uint8_t *src, int n)	// printable ASCII up to a 0x00 or 0xFF, as the CPS stores names
{
	int i = 0;
	for (; i < n && src[i] && src[i] != 0xFF; i++) dst[i] = (char)(src[i] >= 32 && src[i] < 127 ? src[i] : '?');
	dst[i] = 0;
}
static uint32_t bcd10(const uint8_t *p)	// 8 BCD digits of 10 Hz, little endian -> Hz; 0 when a digit is not 0-9 (erased space)
{
	uint32_t w = (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24, v = 0;
	for (int i = 7; i >= 0; i--) {
		uint32_t d = (w >> (4 * i)) & 15;
		if (d > 9) return 0;
		v = v * 10 + d;
	}
	return v * 10;
}

int cps_stock_import(const uint8_t *img, size_t len, cps_stock_t *out)
{
	if (!img || !out || len != CPS_IMAGE_BYTES) return CPS_ERR_SIZE;
	if (memcmp(img + 0x500F, "DM-32UV", 8) != 0) return CPS_ERR_MODEL;
	int nc = img[0x21000] | img[0x21001] << 8, nz = img[0x11000];
	if (nc > CPS_MAX_CHANNELS || nz > CPS_MAX_ZONES) return CPS_ERR_COUNT;
	for (int i = 0; i < nz; i++)
		if (img[zn_at(i) + 16] > CPS_ZONE_MAX_MEMBERS && img[zn_at(i) + 16] != 0xFF) return CPS_ERR_COUNT;
	text(out->radio_name, img + 0x6013, 12);
	out->radio_id = (uint32_t)img[0x6010] | (uint32_t)img[0x6011] << 8 | (uint32_t)img[0x6012] << 16;
	for (int i = 0; i < nc; i++) {
		const uint8_t *r = img + ch_at(i);
		cps_channel_t *c = &out->channels[i];
		text(c->name, r, 16);
		c->rx_hz = bcd10(r + 16); c->tx_hz = bcd10(r + 20);
		c->digital = (r[24] >> 4) & 1;		// mode marker 1 and 3 are digital
		c->cc = c->digital ? r[29] & 15 : 0;
		c->ts = c->digital ? ((r[29] >> 4) & 1 ? 2 : 1) : 0;
	}
	for (int i = 0; i < nz; i++) {
		const uint8_t *r = img + zn_at(i);
		cps_zone_t *z = &out->zones[i];
		text(z->name, r, 16);
		z->n = 0;
		int cnt = r[16] > CPS_ZONE_MAX_MEMBERS ? 0 : r[16];
		for (int k = 0; k < cnt; k++) {
			int m = r[17 + 2 * k] | r[18 + 2 * k] << 8;	// 1-based channel number, 0 for none
			if (m >= 1 && m <= nc) z->ch[z->n++] = (uint16_t)(m - 1);
		}
	}
	out->n_channels = nc; out->n_zones = nz;
	return CPS_OK;
}
