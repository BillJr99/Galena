// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: Motorola Capacity Plus and Hytera XPT control facts, receive only (src/capplus.h).
// The offsets are the facts recorded in src/capplus.h; nothing here keys a transmitter.
#include <string.h>
#include "capplus.h"

int cap_csbk_parse(const uint8_t d[12], cap_csbk_t *out)
{
	memset(out, 0, sizeof *out);
	if (d[1] != CAP_FID) return 0;
	out->op = (uint8_t)(d[0] & 0x3F);
	switch (out->op) {
	case CAP_CSBKO_NEIGHBORS:
		out->rest = (uint8_t)(d[2] & 0x1F);
		return 1;
	case CAP_CSBKO_PREAMBLE:
		out->rest = (uint8_t)(d[7] & 0x1F);
		return 1;
	case CAP_CSBKO_SITE_STATUS:
		out->part = (uint8_t)(d[2] >> 6);
		out->seg_index = (uint8_t)((d[2] >> 5) & 1);
		out->rest = (uint8_t)(d[2] & 0x1F);
		out->data = &d[3];
		return 1;
	default:
		return 1;				// another opcode: counted, not decoded
	}
}

// One bank of 8 LSNs: a flag octet, then for each flagged one its talkgroup (1 octet) or radio (2)
static int bank(const uint8_t *d, uint8_t len, uint8_t *at, uint8_t first, uint8_t size, uint16_t *map, uint16_t *ids)
{
	if (*at >= len) return 0;
	uint8_t flags = d[(*at)++];
	for (uint8_t i = 0; i < 8; i++) {
		if (!(flags & (0x80u >> i))) continue;
		if ((unsigned)*at + size > len) return 0;
		uint16_t v = d[(*at)++];
		if (size == 2) v = (uint16_t)((v << 8) | d[(*at)++]);
		ids[first + i] = v;
		*map |= (uint16_t)(1u << (first + i));
	}
	return 1;
}

int cap_activity(const uint8_t *d, uint8_t len, cap_activity_t *a)
{
	uint8_t at = 0;
	memset(a, 0, sizeof *a);
	if (!bank(d, len, &at, 0, 1, &a->voice, a->dst) || !bank(d, len, &at, 8, 1, &a->voice, a->dst)) return 0;
	// The octet after them: bit 7 set, the private calls' banks follow. Cut short, the group calls stand
	if (at < len && (d[at++] & 0x80u) != 0) {
		if (!bank(d, len, &at, 0, 2, &a->radio, a->rid) || !bank(d, len, &at, 8, 2, &a->radio, a->rid)) {
			a->radio = 0;
		}
	}
	return 1;
}

int xpt_status(const uint8_t d[12], xpt_status_t *out)
{
	memset(out, 0, sizeof *out);
	// The top two bits are the bank, not a CSBK's last block and protect flags
	if (d[1] != XPT_FID || (d[0] & 0x3F) != XPT_CSBKO_STATUS || (d[0] >> 6) >= XPT_BANKS) return 0;
	out->bank = (uint8_t)(d[0] >> 6);
	out->free = (uint8_t)(d[2] >> 4);
	if (out->free > 8) out->free = 0;
	uint16_t st = (uint16_t)(((d[2] & 0x0Fu) << 8) | d[3]);
	for (uint8_t i = 0; i < XPT_BANK; i++) {
		out->state[i] = (uint8_t)((st >> (10u - 2u * i)) & 3u);
		out->id[i] = d[4 + i];
	}
	return 1;
}
