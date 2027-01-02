// SPDX-License-Identifier: GPL-3.0-or-later
// HR_C7000 receive settings from N2UGS hrc7000_air.c (MIT).
// Copyright (c) 2026 The RadioFoundry Authors
// Copyright (c) 2026 lyra XE1POC (changes)
#include "widetap.h"

#if defined(GALENA_SIM) || defined(WASM)
// The simulator has no discriminator. A host test can turn on a fake tap that records the open/close order
// and replays samples it is fed, so the app's glue and the receiver can be driven.
static int fake_on;
static const int16_t *fake_src; static int fake_n, fake_pos;
static char fake_log[64]; static int fake_log_n; static int fake_active;
void wide_fake_on(int on) { fake_on = on != 0; if (!fake_on) { fake_src = 0; fake_n = fake_pos = 0; } }
void wide_fake_feed(const int16_t *s, int n) { fake_src = s; fake_n = n; fake_pos = 0; }
const char *wide_fake_log(void) { return fake_log; }
int c7_wide_open(uint16_t gain, int sign) {
	(void)gain; (void)sign;
	if (!fake_on) return 0;
	if (fake_log_n < (int)sizeof fake_log - 1) fake_log[fake_log_n++] = 'O';
	fake_active = 1;
	return 1;
}
int c7_wide_read(int16_t out[256]) {
	if (!fake_on || !fake_src || fake_pos >= fake_n) return 0;
	int k = fake_n - fake_pos > 256 ? 256 : fake_n - fake_pos;
	for (int i = 0; i < k; i++) out[i] = fake_src[fake_pos + i];
	fake_pos += k;
	return k;
}
int c7_wide_info(wide_info_t *info) { info->rate_hz = 32000; info->lost_blocks = 0; info->counts_per_khz = 0; info->polarity = 0; return fake_on; }
void c7_wide_close(void) { if (fake_on && fake_active && fake_log_n < (int)sizeof fake_log - 1) { fake_log[fake_log_n++] = 'C'; fake_active = 0; } }
void c7_wide_block(void) {}
#else
#include "board.h"
#include "c7000.h"
#include "rf.h"
#ifdef WIDETAP_TEST
uint32_t wide_read_reg(unsigned off);
void wide_write_reg(unsigned off, uint32_t v);
#else
#include "hw.h"
static uint32_t wide_read_reg(unsigned off) { return REG(SYS + off); }
static void wide_write_reg(unsigned off, uint32_t v) { REG(SYS + off) = v; }
#endif

// The timer polls FM_ADDR_SW. Leave the interrupt mask and write-only
// acknowledgements alone so pending interrupts survive a change of mode.
enum { DIV = 0x01c, PLAY = 0x080, PTT = 0x560, TXRX = 0x408 };
static const struct { uint16_t offset; uint32_t value; } setup[] = {
	{TXRX, 0}, {0x404, 0}, {0x400, 0xc0}, {PTT, 0},
	{PLAY, 0}, {0x500, 0}, {0x504, 0x40a25}, {DIV, 0}, {0x100, 0x80}
};
enum { STEPS = sizeof setup / sizeof setup[0] };
static uint32_t saved_reg[STEPS];
static volatile uint32_t rate;
static uint32_t since, lost_start;
static uint16_t saved_if, gain;
// The pump counts at most 126 blocks. Keep both bounded counters byte-sized.
_Static_assert(STEPS <= UINT8_MAX, "wide input register count");
static volatile uint8_t active;
static uint8_t changed, blocks;
static int8_t sign;

void c7_wide_close(void)
{
	if (!changed) return;
	active = 0;
	c7_audio_off();
	c7_audio_flush();
	while (changed) {
		unsigned i = --changed;
		wide_write_reg(setup[i].offset, saved_reg[i]);
	}
	rf_if_write(saved_if);
}

int c7_wide_open(uint16_t counts_per_khz, int polarity)
{
	if (active || !rf_wide_ready() || wide_read_reg(PTT) || wide_read_reg(TXRX)) return 0;
	if (polarity < -1 || polarity > 1 || (!counts_per_khz != !polarity)) return 0;
	c7_audio_off();
	c7_audio_flush();
	saved_if = rf_if_read();
	for (unsigned i = 0; i < STEPS; i++) saved_reg[i] = wide_read_reg(setup[i].offset);
	rf_if_write(0x3028); // FD6818 wide IF, same as wide FM
	if (rf_if_read() != 0x3028) { rf_if_write(saved_if); return 0; }
	for (unsigned i = 0; i < STEPS; i++) {
		unsigned off = setup[i].offset;
		uint32_t old = saved_reg[i], value = setup[i].value;
		if (off == DIV) value = (old & ~(0x7ffu << 16)) | ((0x600u / 4) << 16);
		if (off == PLAY) value = old & ~(1u << 6);
		changed++;
		wide_write_reg(off, value);
		if (wide_read_reg(off) != value) { c7_wide_close(); return 0; }
	}
	gain = counts_per_khz;
	sign = (int8_t)polarity;
	lost_start = c7_tap_lost;
	blocks = rate = 0;
	active = 1;
	return 1;
}

void c7_wide_block(void)
{
	if (!active) return;
	if (!blocks) since = millis();
	if (++blocks == 126) {
		uint32_t now = millis(), elapsed = now - since;
		rate = elapsed ? 125u * 256u * 1000u / elapsed : 0;
		since = now;
		blocks = 1;
	}
}

int c7_wide_read(int16_t out[256]) { return active ? c7_audio_half(out) : 0; }

int c7_wide_info(wide_info_t *info)
{
	if (!active) return 0;
	*info = (wide_info_t){ rate, c7_tap_lost - lost_start, gain, sign };
	return 1;
}
#endif
