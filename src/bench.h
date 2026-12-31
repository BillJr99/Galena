// SPDX-License-Identifier: GPL-3.0-or-later
// The bench telemetry record (docs/BENCH-TELEMETRY.md): one fixed 16-byte little-endian record of what a
// session did, so the galena-bench-* steps can be checked afterwards without a serial console. Every field
// comes from a value the firmware already holds; nothing here keys a transmitter or touches a setting.
#pragma once
#include <stdint.h>

#define BENCH_MAGIC 0x47425431u		// "GBT1"

typedef struct {				// docs/BENCH-TELEMETRY.md, off / size
	uint32_t magic;			// 0 / 4  BENCH_MAGIC
	uint16_t uptime_s;			// 4 / 2  seconds since power-on
	uint16_t stack_free;			// 6 / 2  board_stack_free(); 0 not known
	uint8_t resets;			// 8 / 1  power-ons since the record was cleared
	uint8_t cause;				// 9 / 1  0 unknown, 1 power-on, 2 watchdog, 3 crash
	uint8_t vec;				// 10 / 1  last crash vector (0 none)
	uint8_t crashes;			// 11 / 1  crash entries kept since power-on
	uint16_t batt_mv;			// 12 / 2  battery_mv(); 0xFFFF not yet read
	uint8_t satfix;			// 14 / 1  bit 0 fix now, bit 1 had a fix, bits 2-3 gps quality
	uint8_t crc_bad;			// 15 / 1  digital frames with a bad CRC, low byte
} bench_t;

_Static_assert(sizeof(bench_t) == 16, "bench_t must be 16 bytes");

void bench_start(void);				// call once at power-on: count this start (kept over a restart)
void bench_gather(bench_t *b);			// fill one record from the live state
void bench_clear(void);				// resets = 0, the session starts again
#ifdef GALENA_SIM
const char *bench_line(const bench_t *b, char out[96]);	// the simulator's text form ("magic=... uptime=...")
#endif
