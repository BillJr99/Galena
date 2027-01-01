// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: the speaker side of digital voice. The prompt FIFO takes 32 samples (64 bytes, low byte first, byte
// writes) whenever AUDIO_CONTROL b31 is clear; a push waits 200 us after the bit clears, or it can land in the half
// being played. A 2 ms timer interrupt does the pushing from a sample queue.
#include "voice.h"
#include "hw.h"
#include "board.h"
#include "c7000.h"
#include "mini.h"
#include "rf.h"

#define C7(o)	REG(0x11000000u + (o))
#define FIFO	((volatile uint8_t *)0x16000980u)
#define T2(o)	REG(0x14000014u + (o))
#define N 2048
static int16_t q[N];
static volatile uint32_t head, tail, last_t;
static volatile int playing, ready;

static void t2_isr(void)
{
	(void)T2(0x0C);
	c7_audio_pump();			// 1.4: the receive audio's halves, taken here so none is lost (c7000.c)
	if (!playing || head - tail < 32 || (C7(0x080) & (1u << 31))) return;
	uint32_t t0 = board_ticks();
	while (board_ticks() - t0 < 84u * 200u) {}
	for (int i = 0; i < 32; i++) {
		int16_t v = q[(tail + (uint32_t)i) & (N - 1)];
		FIFO[2 * i] = (uint8_t)v;
		FIFO[2 * i + 1] = (uint8_t)(v >> 8);
	}
	WX_SYNC(); tail += 32;			// 1.5 (PR #81): the slot read before it is given back
}
void voice_init(void)
{
	if (ready) return;
	irq_set(2, t2_isr);
	T2(0x08) = 0;
	T2(0x00) = 84000000u / 500u;		// 2 ms
	T2(0x08) = 0x03;			// enabled, periodic, interrupt on
	irq_enable(2, 1);
	irq_on();
	ready = 1;
}
int voice_room(void) { return N - (head - tail) >= 160; }
static void on(int o)
{
	if (o == playing) return;
	playing = o;
	if (o) { C7(0x080) |= 1u << 7; pin_out(PIN_AMP, 1); }
	else { pin_out(PIN_AMP, 0); C7(0x080) &= ~(1u << 7); head = tail = 0; }
	rf_speaker_dirty();		// this wrote the amplifier behind speaker()'s back: it must write its switches again
}
// Digital level (Settings): an automatic gain on the decoded voice, quiet talkers up and loud ones down, within
// 0.25x .. 4x, toward a steady level; off: as decoded
static int agc_on; static int32_t agc_g = 256;	// gain x256
void voice_agc(int on) { agc_on = on; agc_g = 256; }
// EA7JRS (#76): with the AGC off, a fixed gain of your choice (Settings > Digital RX gain), x256
static int32_t fix_g = 256;
void voice_gain_db(int db) { static const int16_t g[] = { 128, 181, 256, 362, 511, 722, 1020 }; int i = (db + 6) / 3; fix_g = g[i < 0 ? 0 : i > 6 ? 6 : i]; }
void voice_out(const int16_t *pcm)
{
	voice_init();
	static int16_t tmp[160];
	if (agc_on) {
		int32_t pk = 0;
		for (int i = 0; i < 160; i++) { int32_t a = pcm[i] < 0 ? -pcm[i] : pcm[i]; if (a > pk) pk = a; }
		if (pk > 300) {				// speech: aim the peak at about 12000
			int32_t want = 12000 * 256 / pk;
			if (want > 1024) want = 1024;
			if (want < 64) want = 64;
			agc_g += want < agc_g ? (want - agc_g) / 2 : (want - agc_g) / 16;	// down fast, up slowly
		}
		for (int i = 0; i < 160; i++) { int32_t v = pcm[i] * agc_g / 256; tmp[i] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v); }
		pcm = tmp;
	} else if (fix_g != 256) {
		for (int i = 0; i < 160; i++) { int32_t v = pcm[i] * fix_g / 256; tmp[i] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v); }
		pcm = tmp;
	}
	for (int i = 0; i < 160; i++) q[(head + (uint32_t)i) & (N - 1)] = pcm[i];
	WX_SYNC(); head += 160;
	last_t = board_ticks();
	if (head - tail >= 320) on(1);
}
void voice_idle_check(void) { if (playing && head - tail < 32 && board_ticks() - last_t > 200u * 84000u) on(0); }
void voice_stop(void) { on(0); }
