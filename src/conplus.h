// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: MOTOTRBO Connect Plus (Con+) control-channel CSBK layouts, receive only.
//
// The bit offsets below are facts read from two independent public decoders, not guesses:
//   - DMRDecode, IanWraith/DMRDecode, src/main/java/com/dmr/CSBK.java (big_m_csbko01 / big_m_csbko03).
//     The repository carries no licence file, so it is facts only here and no code is copied.
//   - DSD-FME, lwvmobile/dsd-fme, src/dmr_csbk.c (its Connect+ section, itself reworked from Boatbod OP25).
//     GitHub reports the licence as NOASSERTION; again facts only, no code copied.
// Both agree byte for byte: 0x01 carries five 6-bit neighbour site IDs in the low 6 bits of payload
// bytes 2..6; 0x03 carries source (bytes 2..4), group (bytes 5..7), LCN (byte 8 high nibble) and
// timeslot (byte 8 bit 3, 0 = TS1, 1 = TS2). The Con+ CRC mask is NOT confirmed by either source.
#pragma once
#include <stdint.h>

#define CONPLUS_FID 0x06
#define CONPLUS_CSBKO_NEIGHBOUR 0x01
#define CONPLUS_CSBKO_GRANT 0x03

typedef struct {
	uint32_t src;			// bytes 2..4, big endian
	uint32_t grp;			// bytes 5..7, big endian
	uint8_t lcn;			// byte 8 bits 7..4
	uint8_t ts;			// byte 8 bit 3: 0 = TS1, 1 = TS2
} conplus_grant_t;

typedef struct { uint8_t nb[5]; } conplus_neighbour_t;	// bytes 2..6, low 6 bits each

/** Parse a 0x03 voice channel grant. Returns 1 (the layout is known). */
int conplus_parse_grant(const uint8_t *b, conplus_grant_t *g);

/** Parse a 0x01 adjacent/neighbour site list. Returns 1 (the layout is known). */
int conplus_parse_neighbour(const uint8_t *b, conplus_neighbour_t *nb);
