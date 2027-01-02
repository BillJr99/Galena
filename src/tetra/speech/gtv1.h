// SPDX-License-Identifier: GPL-3.0-or-later
// Optional TETRA voice container (docs plan galena-tetra-voice-plan.md): 16-byte header + 8,960
// payload bytes, CRC-32 over the header without its CRC field and over the payload. All checks are
// host-side; the loader validates before it reads or erases anything. No real table data here.
#pragma once
#include <stdint.h>

#define GTV1_HEADER	16
#define GTV1_DATA	8960
#define GTV1_SIZE	(GTV1_HEADER + GTV1_DATA)	// 8,976 bytes

enum gtv1_result {
	GTV1_OK = 0,
	GTV1_SHORT,	// fewer than GTV1_SIZE bytes
	GTV1_LONG,	// trailing input past GTV1_SIZE
	GTV1_ERASED,	// the header is an erased sector (all 0xFF)
	GTV1_MAGIC,	// not "GTV1"
	GTV1_VERSION,	// not format version 1
	GTV1_TARGET,	// not "DM"
	GTV1_LENGTH,	// payload length field is not GTV1_DATA
	GTV1_CRC	// CRC mismatch (a flipped byte or an interrupted write)
};

int gtv1_check(const uint8_t *data, uint32_t len);	// enum gtv1_result
