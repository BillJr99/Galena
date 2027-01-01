// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: the N2MP vector street map (N6), receive only. The layout facts are published by the
// N2UGS CPS converter; this reader is written from those facts and shares no code with it.
#pragma once
#include <stdint.h>

#define APRS_MAP_MAGIC 0x504D324Eu	// "N2MP"
#define APRS_MAP_HEADER 256
#define APRS_MAP_VERSION 1

typedef struct {
	const uint8_t *b;		// the whole image (the host test; flash streaming comes later)
	uint32_t size;
	int32_t lat0, lon0;		// the south-west corner, degrees * 1e7
	uint32_t width, height;		// the area, metres
	struct { uint16_t cell, nx, ny; uint8_t shift; uint32_t index, data; } levels[8];
	int nlev;
} aprs_map_t;

/**
 * Check and open an in-memory N2MP image. Returns 0 unless the magic, version, length and header
 * CRC32 all check out and the three header indexes stay inside the image.
 */
int aprs_map_open(const uint8_t *b, uint32_t len, aprs_map_t *m);
uint32_t aprs_map_crc32(const uint8_t *p, uint32_t n);

/**
 * Walk one level's line segments. Each callback gets a class (0..11) and one segment in metres east
 * and north of the map's south-west corner; nothing but the previous point is kept.
 */
typedef void (*aprs_map_seg_fn)(void *ctx, int cls, int x0, int y0, int x1, int y1);
void aprs_map_walk(const aprs_map_t *m, int level, aprs_map_seg_fn fn, void *ctx);
