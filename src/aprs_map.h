// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: the N2MP vector street map (N6), receive only. The layout facts are published by the
// N2UGS CPS converter; this reader is written from those facts and shares no code with it.
#pragma once
#include <stdint.h>

#define APRS_MAP_MAGIC 0x504D324Eu	// "N2MP"
#define APRS_MAP_HEADER 256
#define APRS_MAP_VERSION 1
#define APRS_MAP_MAX_SHIFT 15		// a cell coordinate stays in 16 bits after scaling
#define APRS_MAP_MAX_CELLS 262144	// 256k cells: far past any real level grid
#define APRS_MAP_TICK_MS 84000u		// the radio's tick rate (board.h TICK_MS)
#define APRS_MAP_TIMEOUT_MS 10000u		// a load or restore must keep moving
#define APRS_MAP_TIMEOUT_TICKS (APRS_MAP_TIMEOUT_MS * APRS_MAP_TICK_MS)
static inline int aprs_map_timed_out(uint32_t now, uint32_t last)
{
	return (uint32_t)(now - last) > APRS_MAP_TIMEOUT_TICKS;
}
#define APRS_MAP_FLAG 0x4B4F324Eu	// "N2OK": the write path wrote a CRC-clean image

// A byte source: 1 on success, 0 when the range is not available. The flash provider reads straight
// from data flash; the host provider copies from memory.
typedef int (*aprs_map_get_fn)(void *ctx, uint32_t off, void *buf, uint32_t len);

typedef struct {
	void *ctx;
	aprs_map_get_fn get;
} aprs_map_src_t;

typedef struct {
	aprs_map_src_t src;
	const uint8_t *mem;		// host image, when src is memory
	uint32_t mem_len;
	uint32_t size;
	int32_t lat0, lon0;		// the south-west corner, degrees * 1e7
	uint32_t width, height;		// the area, metres
	double kx, ky;			// metres per 1e-7 degree
	struct { uint16_t cell, nx, ny; uint8_t shift; uint32_t index, data; } levels[8];
	int nlev;
} aprs_map_t;

/**
 * Check and open an in-memory N2MP image. Returns 0 unless the magic, version, length, shift, cell
 * count, coordinate bounds and header CRC32 all check out and every level index stays inside the
 * image.
 */
int aprs_map_open(const uint8_t *b, uint32_t len, aprs_map_t *m);

/**
 * Open an image through a byte source, for the data flash. [checked] must come from the write path's
 * own CRC check (aprs_map_check); this function does not recompute the CRC of a whole file.
 */
int aprs_map_open_flash(void *ctx, aprs_map_get_fn get, uint32_t len, int checked, aprs_map_t *m);

/** Check a whole image's header CRC32 through a byte source; 1 when it matches. */
int aprs_map_check(void *ctx, aprs_map_get_fn get, uint32_t len);

uint32_t aprs_map_crc32(const uint8_t *p, uint32_t n);

/** Project a position to metres east and north of the map's south-west corner. */
void aprs_map_proj(const aprs_map_t *m, int32_t lat_e5, int32_t lon_e5, double *east, double *north);

/** The level to draw for a viewport [view_m] metres wide: the finest cell still >= view_m / 4. */
int aprs_map_level_for(const aprs_map_t *m, double view_m);

typedef void (*aprs_map_seg_fn)(void *ctx, int cls, int x0, int y0, int x1, int y1);

/**
 * Walk one whole level. Returns 1 when the level was whole, 0 when a cell's data was malformed and
 * the walk stopped early. Segments are dropped outside the map's width and height.
 */
int aprs_map_walk(const aprs_map_t *m, int level, aprs_map_seg_fn fn, void *ctx);

/**
 * Walk the cells overlapping a metre rectangle, row-major. Start with *next_cell = 0xFFFFFFFF,
 * *next_off = 0 and *next_skip = 0. Stops after max_segs segments: the three state words resume
 * at the next segment (a line stopped mid-way is entered again and its drawn segments skipped)
 * and 1 is returned. Returns 0 when the rectangle is done (all three reset to the start values),
 * -1 on malformed cell data. A caller in the radio's main loop can therefore spend a bounded time
 * on the map each pass.
 */
int aprs_map_walk_view(const aprs_map_t *m, int level, int64_t x0, int64_t y0, int64_t x1, int64_t y1,
		       uint32_t max_segs, uint32_t *next_cell, uint32_t *next_off, uint32_t *next_skip,
		       aprs_map_seg_fn fn, void *ctx);
