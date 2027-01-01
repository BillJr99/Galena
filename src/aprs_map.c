// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: the N2MP vector street map reader (N6), receive only. Field meanings are the published
// facts recorded in docs/APRS-MAP.md; no other project's code is used.
#include "aprs_map.h"

static uint32_t rd16(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8; }
static uint32_t rd32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static int32_t rds16(const uint8_t *p) { return (int16_t)rd16(p); }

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
	if (!m->width || m->width > 0x7FFFFFFFu || !m->height || m->height > 0x7FFFFFFFu) return 0;
	for (int k = 0; k < n; k++) {
		const uint8_t *o = b + 64 + k * 16;
		m->levels[k].cell = (uint16_t)rd16(o);
		m->levels[k].shift = o[2];
		m->levels[k].nx = (uint16_t)rd16(o + 4);
		m->levels[k].ny = (uint16_t)rd16(o + 6);
		m->levels[k].index = rd32(o + 8);
		m->levels[k].data = rd32(o + 12);
		if (!m->levels[k].cell || m->levels[k].shift > APRS_MAP_MAX_SHIFT) return 0;
		uint64_t cells = (uint64_t)m->levels[k].nx * m->levels[k].ny;
		if (cells < 1 || cells > APRS_MAP_MAX_CELLS) return 0;
		if ((uint64_t)m->levels[k].index + (cells + 1) * 4 > len) return 0;
		if (m->levels[k].data > len) return 0;
	}
	return 1;
}

// Walk one cell from a byte offset within the level's data area. *off is updated so a caller can
// resume after the segment budget. Returns 1 at the cell's end, 0 on malformed data, 2 when the
// segment budget ran out (more of the cell remains).
static int walk_cell(const aprs_map_t *m, int k, uint32_t c, uint32_t *off,
		     aprs_map_seg_fn fn, void *ctx, uint32_t *used, uint32_t max_segs)
{
	const uint8_t *b = m->b, *lv_o = b + 64 + k * 16;
	uint32_t cell = rd16(lv_o), nx = rd16(lv_o + 4);
	uint32_t unit = 1u << lv_o[2];
	uint64_t ox = (uint64_t)(c % nx) * cell, oy = (uint64_t)(c / nx) * cell;
	uint32_t data = rd32(lv_o + 12);
	uint32_t base = data + rd32(b + rd32(lv_o + 8) + c * 4);
	uint32_t end = data + rd32(b + rd32(lv_o + 8) + (c + 1) * 4);
	if (end < base || end > m->size) return 0;
	uint32_t p = base + *off;
	while (p < end) {
		if (p + 2 > end) return 0;
		int cls = b[p], n = b[p + 1];
		p += 2;
		if (n < 2 || p + 4 > end) return 0;
		int32_t x = rds16(b + p), y = rds16(b + p + 2);
		p += 4;
		int64_t px = (int64_t)ox + (int64_t)x * unit, py = (int64_t)oy + (int64_t)y * unit;
		for (int i = 1; i < n; i++) {
			if (p + 2 > end) return 0;
			int32_t dx, dy;
			if (b[p] == 0x80) {
				if (p + 5 > end) return 0;
				dx = rds16(b + p + 1); dy = rds16(b + p + 3); p += 5;
			} else {
				dx = (int8_t)b[p]; dy = (int8_t)b[p + 1]; p += 2;
			}
			x += dx; y += dy;
			int64_t qx = (int64_t)ox + (int64_t)x * unit, qy = (int64_t)oy + (int64_t)y * unit;
			int pin = px >= 0 && px <= (int64_t)m->width && py >= 0 && py <= (int64_t)m->height;
			int qin = qx >= 0 && qx <= (int64_t)m->width && qy >= 0 && qy <= (int64_t)m->height;
			if (pin && qin) fn(ctx, cls, (int)px, (int)py, (int)qx, (int)qy);
			px = qx; py = qy;
			if (++*used >= max_segs) { *off = p - base; return 2; }
		}
	}
	return 1;
}

int aprs_map_walk(const aprs_map_t *m, int level, aprs_map_seg_fn fn, void *ctx)
{
	if (level < 0 || level >= m->nlev) return 0;
	const uint8_t *o = m->b + 64 + level * 16;
	uint32_t nx = rd16(o + 4), ny = rd16(o + 6), used = 0;
	for (uint32_t c = 0; c < nx * ny; c++) {
		uint32_t off = 0;
		int r = walk_cell(m, level, c, &off, fn, ctx, &used, 0xFFFFFFFFu);
		if (r == 0) return 0;
	}
	return 1;
}

int aprs_map_walk_view(const aprs_map_t *m, int level, int64_t x0, int64_t y0, int64_t x1, int64_t y1,
		       uint32_t max_segs, uint32_t *next_cell, uint32_t *next_off, aprs_map_seg_fn fn, void *ctx)
{
	if (level < 0 || level >= m->nlev || !next_cell || !next_off || !max_segs) return -1;
	const uint8_t *o = m->b + 64 + level * 16;
	uint32_t cell = rd16(o), nx = rd16(o + 4), ny = rd16(o + 6);
	if (!cell || !nx || !ny) return -1;
	int64_t mx0 = x0 < 0 ? 0 : x0, my0 = y0 < 0 ? 0 : y0;
	int64_t mx1 = x1 > (int64_t)m->width ? m->width : x1;
	int64_t my1 = y1 > (int64_t)m->height ? m->height : y1;
	if (mx1 < mx0 || my1 < my0) return 0;
	uint32_t cx0 = (uint32_t)(mx0 / cell), cx1 = (uint32_t)(mx1 / cell);
	uint32_t cy0 = (uint32_t)(my0 / cell), cy1 = (uint32_t)(my1 / cell);
	if (cx1 >= nx) cx1 = nx - 1;
	if (cy1 >= ny) cy1 = ny - 1;
	uint32_t c = *next_cell;
	if (c == 0xFFFFFFFFu) c = cy0 * nx + cx0;
	uint32_t last = cy1 * nx + cx1;
	if (c > last) return 0;
	uint32_t used = 0;
	while (c <= last) {
		uint32_t cy = c / nx, cx = c % nx, off = *next_off;
		int r = walk_cell(m, level, c, &off, fn, ctx, &used, max_segs);
		if (r == 0) return -1;
		if (r == 2) { *next_off = off; *next_cell = c; return 1; }
		*next_off = 0;
		if (cx == cx1 && cy == cy1) break;
		c = (cx + 1 < nx) ? cy * nx + cx + 1 : (cy + 1) * nx + cx0;
	}
	*next_cell = 0xFFFFFFFFu;	// done: the next view starts again at its first cell
	*next_off = 0;
	return 0;
}
