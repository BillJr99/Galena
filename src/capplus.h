// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: Motorola Capacity Plus and Hytera XPT control facts, receive only (src/capplus.h).
//
// Capacity Plus layouts: Copyright (c) 2026 The RadioFoundry Authors, MIT, ported from N2UGS
// core/dmr/trunk/capplus.c commit 78ec13f5e (itself ported from W2WFP's radioworks,
// core/dmr/trunk/cp_ms.c, MIT). MIT text in LICENSES/MIT.txt. There is no public specification:
// the layouts are the public readings of recorded systems collected there.
//
// Hytera XPT layouts: Copyright (c) 2026 Jeremy Medinac N2UGS, GPL-3.0-or-later, ported from N2UGS
// core/dmr/trunk/xpt.c commit 9240b786c, after trunk-recorder-pro (dmr/xpt.rs) and dsd-neo.
//
// Facts only: no manufacturer code and no transmit path. Galena's engine that uses these parsers is
// src/t3.c; nothing here keys a transmitter.
#pragma once
#include <stdint.h>

// Capacity Plus: a site has no control channel. Idle radios wait on a rest channel, a call starts
// there, and the rest channel moves to another repeater. LSN 2n-1 and 2n are slots 1 and 2 of
// repeater n, so repeater = (LSN + 1) / 2.
#define CAP_FID			0x10
#define CAP_LSN_MAX		16
#define CAP_REP_MAX		8
#define CAP_SEG_OCTETS		7	// activity octets in one site status block
#define CAP_SEG_MAX		56	// ... in a whole status

#define CAP_CSBKO_NEIGHBORS	0x3B
#define CAP_CSBKO_PREAMBLE	0x3D
#define CAP_CSBKO_SITE_STATUS	0x3E

// The rest-channel rules, from N2UGS capplus.h (the reason the engine works).
#define CAP_DWELL_MS		2600	// hunting: time on a repeater. The rest beacon comes every 2 s
#define CAP_NOSIG_MS		5000	// nothing of Capacity Plus on the rest channel this long: hunt
#define CAP_XPT_NOSIG_MS	20000	// ... of XPT: an idle repeater's beacon may be every 18 s
#define CAP_SETTLE_MS		60	// after a retune: what is heard before this belongs to the old channel
#define CAP_GAP_MS		2500	// following: no voice this long, and no terminator: back
#define CAP_HANG_MS		4000	// ... after a terminator: the reply's time
#define CAP_CALL_MAX_MS		300000	// a call this long is over
#define CAP_REGRANT_MS		2000	// a status may still list the call just left: not followed again this soon
#define CAP_STATUS_GAP_MS	600	// between the blocks of one status

// Hytera XPT: the free repeater is the rest channel, and every repeater's site status lists the
// calls of the whole site.
#define XPT_FID			0x68
#define XPT_CSBKO_STATUS	0x0A
#define XPT_BANK		6	// timeslots in one status block
#define XPT_BANKS		3
#define XPT_SLOT_IDLE		0
#define XPT_SLOT_UNKNOWN	1
#define XPT_SLOT_PRIVATE	2
#define XPT_SLOT_GROUP		3

typedef struct {
	uint8_t op;		// CSBKO
	uint8_t rest;		// the rest channel's LSN, from a neighbour, preamble or status block
	uint8_t part;		// site status: the top two bits of octet 2 (2 first, 1 last)
	uint8_t seg_index;	// site status: octet 2 bit 5, which of the two slot assemblers
	const uint8_t *data;	// site status: the 7 payload octets
} cap_csbk_t;

// A whole site status: which LSNs carry a group or private call, and their destination.
typedef struct {
	uint16_t voice, radio;			// bit n - 1: LSN n
	uint16_t dst[CAP_LSN_MAX];		// group: the talkgroup (8 bits)
	uint16_t rid[CAP_LSN_MAX];		// private: the radio ID (16 bits)
} cap_activity_t;

typedef struct {
	uint8_t bank;		// 0-2
	uint8_t free;		// the free repeater, 1-8; 0 none named
	uint8_t state[XPT_BANK];
	uint8_t id[XPT_BANK];	// group: the talkgroup; private: a hash of the target, no ID
} xpt_status_t;

/** Parse a Capacity Plus CSBK (FID 0x10, CRC checked by the caller). 1 when the layout is known. */
int cap_csbk_parse(const uint8_t d[12], cap_csbk_t *out);
/** The activity banks of a whole Capacity Plus site status. 0 when the banks are cut short. */
int cap_activity(const uint8_t *d, uint8_t len, cap_activity_t *a);
/** Parse a Hytera XPT site status (FID 0x68, CSBKO 0x0A, CRC checked by the caller). */
int xpt_status(const uint8_t d[12], xpt_status_t *out);
