// SPDX-License-Identifier: GPL-3.0-or-later
#include <assert.h>
#include <string.h>
#include <stdio.h>
#include "../src/widetap.h"

static uint32_t regs[0x600 / 4], before[0x600 / 4], now;
static uint16_t filter;
static int fail_at, writes, stopped, fail_if;
volatile uint32_t c7_tap_lost;
uint32_t millis(void) { return now; }
void c7_audio_off(void) { stopped++; }
void c7_audio_flush(void) {}
int c7_audio_half(int16_t *out) { out[0] = -123; out[255] = 456; return 256; }
int rf_wide_ready(void) { return 1; }
uint16_t rf_if_read(void) { return filter; }
void rf_if_write(uint16_t v) { if (!fail_if || v != 0x3028) filter = v; }
uint32_t wide_read_reg(unsigned off) { return regs[off / 4]; }
void wide_write_reg(unsigned off, uint32_t v)
{
	assert(off != 0x560 || !v);
	assert(off != 0x408 || !(v & 0x80));
	regs[off / 4] = ++writes == fail_at ? v ^ 1u : v;
}

int main(void)
{
	wide_info_t info;
	int16_t samples[256];
	for (unsigned i = 0; i < sizeof regs / sizeof *regs; i++) regs[i] = 0xa5001000 + i;
	regs[0x560/4] = regs[0x408/4] = 0;
	regs[0x01c/4] = 0x86001234;
	regs[0x080/4] |= 0x40;
	filter = 0x3048;
	memcpy(before, regs, sizeof regs);
	assert(!c7_wide_open(42, 0));
	fail_if = 1;
	assert(!c7_wide_open(0, 0) && filter == 0x3048 && !writes);
	fail_if = 0;
	assert(!c7_wide_read(samples));
	c7_tap_lost = 9;
	assert(c7_wide_open(42, -1));
	assert(!c7_wide_open(0, 0));
	assert(filter == 0x3028 && regs[0x01c/4] == 0x81801234);
	assert(!regs[0x500/4] && regs[0x504/4] == 0x40a25);
	assert(!(regs[0x080/4] & 0x40) && regs[0x100/4] == 0x80);
	assert(c7_wide_info(&info) && !info.rate_hz);
	assert(c7_wide_read(samples) == 256 && samples[0] == -123 && samples[255] == 456);
	now = UINT32_MAX - 500;
	for (int i = 0; i <= 125; i++, now += 8) c7_wide_block();
	c7_tap_lost += 3;
	assert(c7_wide_info(&info) && info.rate_hz == 32000 && info.lost_blocks == 3);
	assert(info.counts_per_khz == 42 && info.polarity == -1);
	now -= 8;
	for (int i = 0; i < 125; i++) { now += 10; c7_wide_block(); }
	assert(c7_wide_info(&info) && info.rate_hz == 25600);
	int steps = writes;
	c7_wide_close();
	c7_wide_close();
	assert(stopped && !c7_wide_info(&info) && !c7_wide_read(samples));
	assert(filter == 0x3048 && !memcmp(before, regs, sizeof regs));
	for (fail_at = 1; fail_at <= steps; fail_at++) {
		writes = 0;
		assert(!c7_wide_open(0, 0));
		assert(!c7_wide_info(&info));
		assert(filter == 0x3048 && !memcmp(before, regs, sizeof regs));
	}
	puts("widetap: raw samples, rate, drops, close and rollback passed");
}
