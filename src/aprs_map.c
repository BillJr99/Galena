// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: the N2MP vector street map reader (N6), receive only. Field meanings are the published
// facts recorded in docs/APRS-MAP.md; no other project's code is used.
#include "aprs_map.h"

static uint32_t rd16(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8; }
static uint32_t rd32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static int32_t rds16(const uint8_t *p) { return (int32_t)rd16(p) << 16 >> 16; }

uint32_t aprs_map_crc32(const uint8_t *p, uint32_t n)
{
	uint32_t c = 0xFFFFFFFFu;
	for (uint32_t i = 0; i < n; i++) {
		c ^= p[i];
		for (int k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1;
	}
	return c ^ 0xFFFFFFFFu;
}

int aprs_map_open(const uint8_t *b, uint32_t len, aprs_map_t *m)
{
	if (!b || !m || len < APRS_MAP_HEADER) return 0;
	if (rd32(b) != APRS_MAP_MAGIC || b[4] != APRS_MAP_VERSION) return 0;
	if (rd16(b + 6) != APRS_MAP_HEADER || rd32(b + 8) != len) return 0;
	if (rd32(b + 12) != aprs_map_crc32(b + APRS_MAP_HEADER, len - APRS_MAP_HEADER)) return 0;
	int n = b[5];
	if (n < 1 || n > 8 || 64 + n * 16 > APRS_MAP_HEADER) return 0;
	m->b = b; m->size = len; m->nlev = n;
	m->lat0 = (int32_t)rd32(b + 40); m->lon0 = (int32_t)rd32(b + 44);
	m->width = rd32(b + 56); m->height = rd32(b + 60);
	for (int k = 0; k < n; k++) {
		const uint8_t *o = b + 64 + k * 16;
		m->levels[k].cell = (uint16_t)rd16(o);
		m->levels[k].shift = o[2];
		m->levels[k].nx = (uint16_t)rd16(o + 4);
		m->levels[k].ny = (uint16_t)rd16(o + 6);
		m->levels[k].index = rd32(o + 8);
		m->levels[k].data = rd32(o + 12);
		if (!m->levels[k].cell || !m->levels[k].nx || !m->levels[k].ny) return 0;
		uint32_t cells = (uint32_t)m->levels[k].nx * m->levels[k].ny;
		if (m->levels[k].index > len || (uint64_t)m->levels[k].index + (cells + 1) * 4 > len) return 0;
		if (m->levels[k].data > len) return 0;
	}
	return 1;
}

void aprs_map_walk(const aprs_map_t *m, int level, aprs_map_seg_fn fn, void *ctx)
{
	if (level < 0 || level >= m->nlev) return;
	const uint8_t *b = m->b;
	uint32_t cell = m->levels[level].cell, nx = m->levels[level].nx, ny = m->levels[level].ny;
	uint32_t unit = 1u << m->levels[level].shift, data = m->levels[level].data;
	uint32_t cells = nx * ny;
	for (uint32_t c = 0; c < cells; c++) {
		uint32_t p = data + rd32(b + m->levels[level].index + c * 4);
		uint32_t end = data + rd32(b + m->levels[level].index + (c + 1) * 4);
		if (end < p || end > m->size) continue;
		int32_t ox = (int32_t)(c % nx) * cell, oy = (int32_t)(c / nx) * cell;
		while (p < end) {
			int cls = b[p++], n = b[p++];
			if (n < 2 || p + 4 > end) return;
			int32_t x = rds16(b + p), y = rds16(b + p + 2);
			p += 4;
			int32_t px = ox + x * unit, py = oy + y * unit;
			for (int i = 1; i < n; i++) {
				int32_t dx, dy;
				if (b[p] == 0x80) {
					if (p + 5 > end) return;
					dx = rds16(b + p + 1); dy = rds16(b + p + 3); p += 5;
				} else {
					dx = (int8_t)b[p]; dy = (int8_t)b[p + 1]; p += 2;
				}
				x += dx; y += dy;
				int32_t qx = ox + x * unit, qy = oy + y * unit;
				fn(ctx, cls, (int)px, (int)py, (int)qx, (int)qy);
				px = qx; py = qy;
			}
		}
	}
}
