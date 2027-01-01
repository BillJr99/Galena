// SPDX-License-Identifier: GPL-3.0-or-later
// The bench telemetry record (docs/BENCH-TELEMETRY.md). Every field comes from a value the firmware already
// holds; nothing here keys a transmitter, changes a setting or reads a sensor in a way the radio does not.
#include "mini.h"
#include "bench.h"
#include "board.h"
#include "ui.h"
#include "radio.h"
#include "gps.h"
#include "dmr.h"
#ifdef GALENA_SIM
#include <stdio.h>
#endif

// The reset count lives in .noinit like crash_log, so a restart keeps it; it is stamped once per start.
#if !defined(GALENA_SIM) && !defined(WASM) && !defined(__wasm__)
static uint8_t bench_resets __attribute__((section(".noinit")));
#else
static uint8_t bench_resets;
#endif

// The start cause, vector and crash count are latched at bench_start, before main.c clears
// crash_log.fresh, so a watchdog restart or a crash is still reported after that clear.
static uint8_t bench_cause, bench_vec, bench_crashes;

static uint8_t cause_of(void)
{
	if (crash_log.magic != CRASH_MAGIC || !crash_log.fresh) return 1;	// a normal power-on
	return crash_log.wd_quick ? 2 : 3;				// a watchdog restart or a crash
}

void bench_start(void)				// call from startup, before anything can restart
{
	if (crash_log.magic != CRASH_MAGIC) bench_resets = 0;
	else if (bench_resets < 255) bench_resets++;
	bench_cause = cause_of();
	bench_vec = crash_log.magic == CRASH_MAGIC ? crash_log.vec : 0;
	bench_crashes = crash_log.magic == CRASH_MAGIC ? (uint8_t)crash_log.count : 0;
}

void bench_gather(bench_t *b)
{
	memset(b, 0, sizeof *b);
	b->magic = BENCH_MAGIC;
	uint32_t up = millis() / 1000u;
	b->uptime_s = (uint16_t)up;			// wraps at 65535, as the doc says
	uint32_t free_b = board_stack_free();
	b->stack_free = free_b ? (free_b > 0xFFFFu ? 0xFFFFu : (uint16_t)free_b) : 0;
	b->resets = crash_log.magic == CRASH_MAGIC ? bench_resets : 0;
	b->cause = bench_cause;
	b->vec = bench_vec;
	b->crashes = bench_crashes;
	b->batt_mv = rv.battery_mv ? rv.battery_mv : 0xFFFFu;
	b->satfix = (uint8_t)((gps.fix ? 1 : 0) | (gps.had_fix ? 2 : 0) | ((gps.quality & 3) << 2));
	b->crc_bad = (uint8_t)(dmr_stats.bad_data + dmr_stats.bad_frames);
}

void bench_clear(void) { bench_resets = 0; }

#ifdef GALENA_SIM
const char *bench_line(const bench_t *b, char out[96])
{
	snprintf(out, 96, "magic=%08X uptime=%u stack=%u resets=%u cause=%u vec=%u crashes=%u batt=%u satfix=0x%02X crc_bad=%u",
		 (unsigned)b->magic, (unsigned)b->uptime_s, (unsigned)b->stack_free, (unsigned)b->resets,
		 (unsigned)b->cause, (unsigned)b->vec, (unsigned)b->crashes, (unsigned)b->batt_mv,
		 (unsigned)b->satfix, (unsigned)b->crc_bad);
	return out;
}
#endif
