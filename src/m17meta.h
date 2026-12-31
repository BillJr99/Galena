// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Manuel - EA7JRS
// WaveX DM-32: the LSF's META field of M17 (14 bytes), as the radios on the air send it (OpenRTX, the M17 specification
// 2.x): with no encryption, the TYPE field's encryption subtype says what it holds: 0 UTF-8 text, 1 GNSS position.
// GNSS: byte 0 the data source (high nibble) and station type (low: 0 fixed, 1 mobile, 2 handheld); byte 1 the valid
// flags (bit 7 position, 6 altitude, 5 speed and bearing, 4 radius), the radius (bits 1-3) and the bearing's top bit
// (bit 0), byte 2 its low 8 bits (degrees); bytes 3-5 the latitude and 6-8 the longitude, 24-bit two's complement,
// +-8388607 = +-90 / +-180 degrees; bytes 9-10 the altitude, 0.5 m steps from -500 m; byte 11 and the high nibble of
// byte 12 the speed, 0.5 km/h steps. Text: up to four blocks of 13 characters, each with a control byte first: the
// blocks the message has as a mask (high nibble: 1, 3, 7 or F) and this block's bit (low nibble).
#pragma once
#include <stdint.h>

enum { M17G_POS = 8, M17G_ALT = 4, M17G_VEL = 2 };	// m17_gnss_t.flags
typedef struct { int32_t lat_e5, lon_e5; int16_t alt_m, course, speed_kmh; uint8_t type, flags; } m17_gnss_t;
int m17_gnss_decode(const uint8_t meta[14], m17_gnss_t *g);	// 1: a position (flag set, in range)
void m17_gnss_encode(uint8_t meta[14], const m17_gnss_t *g);	// (data source 15, "other")

// put together in place (RAM is short): done once every block has come; the blocks keep coming again, the same
typedef struct { char text[53]; uint8_t have, want, done; } m17_text_t;
int m17_text_add(m17_text_t *t, const uint8_t meta[14]);	// 1: the message is whole (t->text, trimmed; t->done)
