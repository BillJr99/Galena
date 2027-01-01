// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: the N2MP vector street map reader (N6), receive only. Field meanings are the published
// facts recorded in docs/APRS-MAP.md; no other project's code is used.
#include <string.h>
#include "aprs_map.h"

uint32_t aprs_map_crc32(const uint8_t *p, uint32_t n)
{
	uint32_t c = 0xFFFFFFFFu;
	for (uint32_t i = 0; i < n; i++) {
		c ^= p[i];
		for (int k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1;
	}
	return c ^ 0xFFFFFFFFu;
}

static int mem_get(void *ctx, uint32_t off, void *buf, uint32_t len)
{
	const aprs_map_t *m = ctx;
	if (off > m->mem_len || len > m->mem_len - off) return 0;
	memcpy(buf, m->mem + off, len);
	return 1;
}

static int get(const aprs_map_t *m, uint32_t off, void *buf, uint32_t len)
{
	return m->src.get(m->src.ctx, off, buf, len);
}
static int g16(const aprs_map_t *m, uint32_t off, uint16_t *v) { return get(m, off, v, 2); }
static int g32(const aprs_map_t *m, uint32_t off, uint32_t *v) { return get(m, off, v, 4); }

static int16_t s16(uint16_t v) { return (int16_t)v; }

/** The header CRC32 over everything after the header, streamed through the source. */
int aprs_map_check(void *ctx, aprs_map_get_fn get, uint32_t len)
{
	if (!ctx || !get || len < APRS_MAP_HEADER) return 0;
	uint32_t magic, size, stored;
	if (!get(ctx, 0, &magic, 4) || !get(ctx, 8, &size, 4) || size != len) return 0;
	if (!get(ctx, 12, &stored, 4)) return 0;
	uint32_t c = 0xFFFFFFFFu;
	uint8_t buf[512];
	for (uint32_t off = APRS_MAP_HEADER; off < len; ) {
		uint32_t n = len - off;
		if (n > sizeof buf) n = sizeof buf;
		if (!get(ctx, off, buf, n)) return 0;
		for (uint32_t i = 0; i < n; i++) {
			c ^= buf[i];
			for (int k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1;
		}
		off += n;
	}
	return (c ^ 0xFFFFFFFFu) == stored;
}

static int open_common(aprs_map_t *m, uint32_t len, int check_crc)
{
	uint32_t magic, size;
	uint16_t hlen;
	if (!m || len < APRS_MAP_HEADER) return 0;
	if (!g32(m, 0, &magic) || magic != APRS_MAP_MAGIC) return 0;
	uint8_t ver;
	if (!get(m, 4, &ver, 1) || ver != APRS_MAP_VERSION) return 0;
	if (!g16(m, 6, &hlen) || hlen != APRS_MAP_HEADER) return 0;
	if (!g32(m, 8, &size) || size != len) return 0;
	if (check_crc && !aprs_map_check(m->src.ctx, m->src.get, len)) return 0;
	uint8_t n;
	if (!get(m, 5, &n, 1)) return 0;
	if (n < 1 || n > 8 || 64 + n * 16 > APRS_MAP_HEADER) return 0;
	m->size = len; m->nlev = n;
	uint32_t lat, lon;
	if (!g32(m, 40, &lat) || !g32(m, 44, &lon)) return 0;
	m->lat0 = (int32_t)lat; m->lon0 = (int32_t)lon;
	if (!g32(m, 56, &m->width) || !g32(m, 60, &m->height)) return 0;
	uint32_t kx, ky;
	if (!g32(m, 48, &kx) || !g32(m, 52, &ky)) return 0;
	m->kx = kx / 4294967296.0; m->ky = ky / 4294967296.0;
	if (!m->width || m->width > 0x7FFFFFFFu || !m->height || m->height > 0x7FFFFFFFu) return 0;
	for (int k = 0; k < n; k++) {
		uint32_t o = 64 + (uint32_t)k * 16;
		uint16_t cell, nx, ny, shift;
		if (!g16(m, o, &cell) || !g16(m, o + 4, &nx) || !g16(m, o + 6, &ny)) return 0;
		if (!g16(m, o + 2, &shift)) return 0;
		if (!g32(m, o + 8, &m->levels[k].index) || !g32(m, o + 12, &m->levels[k].data)) return 0;
		m->levels[k].cell = cell; m->levels[k].nx = nx; m->levels[k].ny = ny; m->levels[k].shift = (uint8_t)shift;
		if (!cell || !nx || !ny || shift > APRS_MAP_MAX_SHIFT) return 0;
		uint64_t cells = (uint64_t)nx * ny;
		if (cells < 1 || cells > APRS_MAP_MAX_CELLS) return 0;
		if ((uint64_t)m->levels[k].index + (cells + 1) * 4 > len) return 0;
		if (m->levels[k].data > len) return 0;
	}
	return 1;
}

int aprs_map_open(const uint8_t *b, uint32_t len, aprs_map_t *m)
{
	if (!b || !m) return 0;
	memset(m, 0, sizeof *m);
	m->mem = b; m->mem_len = len;
	m->src.ctx = m; m->src.get = mem_get;
	return open_common(m, len, 1);
}

int aprs_map_open_flash(void *ctx, aprs_map_get_fn get, uint32_t len, int checked, aprs_map_t *m)
{
	if (!ctx || !get || !checked || !m) return 0;
	memset(m, 0, sizeof *m);
	m->mem = 0; m->mem_len = 0;
	m->src.ctx = ctx; m->src.get = get;
	return open_common(m, len, 0);
}

// Walk one cell from a byte offset within the level's data area. *off is the byte position in the
// cell and *skip the number of already-drawn segments at its first line, so a caller can resume in
// the middle of a line. Returns 1 at the cell's end, 0 on malformed data, 2 when the segment budget
// ran out (more of the cell remains).
static int walk_cell(const aprs_map_t *m, int k, uint32_t c, uint32_t *off, uint32_t *skipp,
		     aprs_map_seg_fn fn, void *ctx, uint32_t *used, uint32_t max_segs)
{
	// open_common already checked these against the image length; never re-read them from flash.
	uint16_t cell = m->levels[k].cell, nx = m->levels[k].nx, shift = m->levels[k].shift;
	uint32_t index = m->levels[k].index, data = m->levels[k].data;
	if (!cell || !nx || shift > APRS_MAP_MAX_SHIFT) return 0;
	uint32_t unit = 1u << shift;
	uint64_t ox = (uint64_t)(c % nx) * cell, oy = (uint64_t)(c / nx) * cell;
	uint32_t base, end, next;
	if (!g32(m, index + c * 4, &base) || !g32(m, index + (c + 1) * 4, &next)) return 0;
	base += data; end = data + next;
	if (end < base || end > m->size) return 0;
	uint32_t p = base + *off, skip = *skipp;
	while (p < end) {
		uint32_t line_start = p;
		uint8_t hdr[2], pt[4];
		if (p + 2 > end || !get(m, p, hdr, 2)) return 0;
		int cls = hdr[0], n = hdr[1];
		p += 2;
		if (n < 2 || p + 4 > end || !get(m, p, pt, 4)) return 0;
		int32_t x = s16((uint16_t)(pt[0] | pt[1] << 8)), y = s16((uint16_t)(pt[2] | pt[3] << 8));
		p += 4;
		int64_t px = (int64_t)ox + (int64_t)x * unit, py = (int64_t)oy + (int64_t)y * unit;
		uint32_t drawn = 0;
		for (int i = 1; i < n; i++) {
			uint8_t d2[2];
			if (p + 2 > end || !get(m, p, d2, 2)) return 0;
			int32_t dx, dy;
			if (d2[0] == 0x80) {
				uint8_t d5[5];
				if (p + 5 > end || !get(m, p, d5, 5)) return 0;
				dx = s16((uint16_t)(d5[1] | d5[2] << 8)); dy = s16((uint16_t)(d5[3] | d5[4] << 8));
				p += 5;
			} else {
				dx = (int8_t)d2[0]; dy = (int8_t)d2[1];
				p += 2;
			}
			x += dx; y += dy;
			int64_t qx = (int64_t)ox + (int64_t)x * unit, qy = (int64_t)oy + (int64_t)y * unit;
			int pin = px >= 0 && px <= (int64_t)m->width && py >= 0 && py <= (int64_t)m->height;
			int qin = qx >= 0 && qx <= (int64_t)m->width && qy >= 0 && qy <= (int64_t)m->height;
			if (skip) {
				skip--;				// this segment was drawn by an earlier pass
			} else {
				if (pin && qin) fn(ctx, cls, (int)px, (int)py, (int)qx, (int)qy);
				if (++*used >= max_segs) {
					*off = line_start - base;
					*skipp = drawn + 1;
					return 2;
				}
			}
			drawn++;
			px = qx; py = qy;
		}
		*skipp = 0;
	}
	return 1;
}

void aprs_map_proj(const aprs_map_t *m, int32_t lat_e5, int32_t lon_e5, double *east, double *north)
{
	double e = ((double)lon_e5 - m->lon0 / 100.0) * 100.0 * m->kx;
	double n = ((double)lat_e5 - m->lat0 / 100.0) * 100.0 * m->ky;
	if (east) *east = e;
	if (north) *north = n;
}

int aprs_map_level_for(const aprs_map_t *m, double view_m)
{
	int best = 0;
	double target = view_m / 4.0;
	for (int k = 0; k < m->nlev; k++) {
		uint16_t cell;
		if (!g16(m, 64 + k * 16, &cell)) break;
		if (cell >= target) best = k;
	}
	return best;
}

int aprs_map_walk(const aprs_map_t *m, int level, aprs_map_seg_fn fn, void *ctx)
{
	if (level < 0 || level >= m->nlev) return 0;
	uint16_t nx = m->levels[level].nx, ny = m->levels[level].ny;
	if (!nx || !ny) return 0;
	uint32_t used = 0;
	for (uint32_t c = 0; c < (uint32_t)nx * ny; c++) {
		uint32_t off = 0, skip = 0;
		int r = walk_cell(m, level, c, &off, &skip, fn, ctx, &used, 0xFFFFFFFFu);
		if (r == 0) return 0;
	}
	return 1;
}

int aprs_map_walk_view(const aprs_map_t *m, int level, int64_t x0, int64_t y0, int64_t x1, int64_t y1,
		       uint32_t max_segs, uint32_t *next_cell, uint32_t *next_off, uint32_t *next_skip,
		       aprs_map_seg_fn fn, void *ctx)
{
	if (level < 0 || level >= m->nlev || !next_cell || !next_off || !next_skip || !max_segs) return -1;
	uint16_t cell = m->levels[level].cell, nx = m->levels[level].nx, ny = m->levels[level].ny;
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
	uint32_t used = 0, visited = 0;
	while (c <= last) {
		if (visited >= max_segs) { *next_cell = c; *next_off = 0; *next_skip = 0; return 1; }
		visited++;
		uint32_t cy = c / nx, cx = c % nx, off = *next_off, skip = *next_skip;
		int r = walk_cell(m, level, c, &off, &skip, fn, ctx, &used, max_segs);
		if (r == 0) return -1;
		if (r == 2) { *next_off = off; *next_skip = skip; *next_cell = c; return 1; }
		*next_off = 0;
		*next_skip = 0;
		if (cx == cx1 && cy == cy1) break;
		c = (cx < cx1) ? c + 1 : (cy + 1) * nx + cx0;
	}
	*next_cell = 0xFFFFFFFFu;	// done: the next view starts again at its first cell
	*next_off = 0;
	*next_skip = 0;
	return 0;
}
