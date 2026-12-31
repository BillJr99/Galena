// SPDX-License-Identifier: GPL-3.0-or-later
// dPMR receive (WaveX 1.7) on the PC: the real fsk4 path, not a stand-in. Synthetic 8 kHz discriminator audio
// (root-raised-cosine symbols, 2400 a second, as a dPMR radio sends them) goes through src/fsk4.c into src/dpmr.c,
// so fsk4_span times and levels the header look-back and the frame re-slice for real. Checked: a valid call's
// header gives both IDs and the colour code at once, the call ends on its end frame, and a data pattern that looks
// like FS2 but carries no valid CCH is refused by head() and rescanned, after which the real call still locks.
// No transmitter, no radio, no RF, no encryption: the air symbols are built here from src/dpmrfec.c.
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <math.h>
#include "../src/dpmr.h"
#include "../src/dpmrfec.h"
#include "../src/fsk4.h"
#include "../src/digivoice.h"
#ifdef GATE_DROP	// the channel keeps this call from the speaker: build the same source with a strong gate
static int gate_block(void) { return 0; }
int (*voice_gate)(void) = gate_block;
#endif

#define NAIR 60000
#define NAU 400000
static uint8_t ad[NAIR];	// one dibit per air symbol
static uint8_t aon[NAIR];	// 1: carrier present on this symbol
static int nair;

static int fails, checks;
static int vout;	// voice_out frames: the gate drop test counts them
static void check(int ok, const char *what) { checks++; printf("%s %s\n", ok ? "ok  " : "FAIL", what); if (!ok) fails++; }

static uint8_t dib(int8_t lv) { return lv == 3 ? 1 : lv == 1 ? 0 : lv == -1 ? 2 : 3; }
static int8_t lvl(uint8_t d) { return d == 1 ? 3 : d == 0 ? 1 : d == 2 ? -1 : -3; }
static void put(uint8_t d, int on) { if (nair < NAIR) { ad[nair] = d; aon[nair] = (uint8_t)on; nair++; } }
static void put_lv(const int8_t *s, int n, int on) { for (int k = 0; k < n; k++) put(dib(s[k]), on); }
static void syms_of(const uint8_t *a, int n, int on)	// packed bits to symbols
{
	for (int k = 0; k < n; k++) put((a[k >> 2] >> (6 - 2 * (k & 3))) & 3, on);
}
static void idle(int n, int on) { for (int k = 0; k < n; k++) put((k & 1) ? 3 : 1, on); }	// no DC, no sync-like run
static void cc_put(int cc, int on)
{
	uint32_t v = dpmr_cc24(cc);
	for (int k = 0; k < 12; k++) put((uint8_t)((v >> (22 - 2 * k)) & 3), on);
}
// A CCH (36 symbols) with a chosen mode field: 0 voice, 2 a mode the receiver must refuse
static void cch_put(uint16_t half, int fn, int fmt, int mode, int on)
{
	uint8_t m[6] = { 0 }, a[9];
	dpmr_bits(m, 0, 2, (uint32_t)fn);
	dpmr_bits(m, 2, 12, half);
	dpmr_bits(m, 14, 3, (uint32_t)mode);
	dpmr_bits(m, 19, 2, (uint32_t)fmt);
	dpmr_bits(m, 41, 7, dpmr_crc7(m, 41));
	dpmr_code(m, 6, 1, a);
	syms_of(a, 36, on);
}
// The header frame (156 symbols) ending where the first FS2 begins: FS1, HI, CC, HI
static void header_put(uint32_t to, uint32_t id, int fmt, int cc)
{
	uint8_t m[10] = { 0 }, a[15];
	dpmr_bits(m, 4, 24, to);
	dpmr_bits(m, 28, 24, id);
	dpmr_bits(m, 57, 2, (uint32_t)fmt);
	m[9] = dpmr_crc8(m, 72);
	dpmr_code(m, 10, 1, a);
	put_lv(dpmr_fs1, 24, 1);
	syms_of(a, 60, 1);
	cc_put(cc, 1);
	syms_of(a, 60, 1);
}
static uint16_t half_for(int f, uint32_t to, uint32_t id)
{
	switch (f & 3) {
	case 0: return (uint16_t)(to >> 12);
	case 1: return (uint16_t)(to & 0xFFF);
	case 2: return (uint16_t)(id >> 12);
	default: return (uint16_t)(id & 0xFFF);
	}
}
// Whole superframes: frame 0 and 2 begin with FS2, frames 1 and 3 with the channel code, then the CCH
static void super_put(int nsuper, uint32_t to, uint32_t id, int cc, int fmt)
{
	for (int f = 0; f < 4 * nsuper; f++) {
		if ((f & 1) == 0) { put_lv(dpmr_fs2, 12, 1); cch_put(half_for(f, to, id), f, fmt, 0, 1); idle(192 - 12 - 36, 1); }
		else { cc_put(cc, 1); cch_put(half_for(f, to, id), f, fmt, 0, 1); idle(192 - 12 - 36, 1); }
	}
}
static void end_put(void)	// FS3, then the end information twice
{
	uint8_t m[3] = { 0 }, a[5];
	dpmr_bits(m, 17, 7, dpmr_crc7(m, 17));
	dpmr_code(m, 3, 0, a);
	put_lv(dpmr_fs3, 12, 1);
	syms_of(a, 18, 1);
	syms_of(a, 18, 1);
}

// ---- 8 kHz audio from the air symbols ----
static int16_t au[NAU]; static int na, nsamp;
static unsigned rnd = 1;
static double gauss(void) { double s = 0; for (int i = 0; i < 12; i++) { rnd = rnd * 1103515245u + 12345u; s += (rnd >> 16) / 65536.0; } return s - 6; }
static double rrc(double t)	// root raised cosine, roll-off 0.2, t in symbols
{
	const double a = 0.2;
	if (fabs(t) < 1e-9) return 1 - a + 4 * a / M_PI;
	if (fabs(fabs(4 * a * t) - 1) < 1e-9) return a / sqrt(2) * ((1 + 2 / M_PI) * sin(M_PI / (4 * a)) + (1 - 2 / M_PI) * cos(M_PI / (4 * a)));
	return (sin(M_PI * t * (1 - a)) + 4 * a * t * cos(M_PI * t * (1 + a))) / (M_PI * t * (1 - 16 * a * a * t * t));
}
static void render(double sd)	// a symbol is 10/3 samples at 8 kHz; the RRC reaches 8 symbols each way
{
	nsamp = (int)((long)nair * 8000 / 2400) + 800;
	na = 0;
	for (int n = 0; n < nsamp && na < NAU; n++) {
		double ts = (double)n * 2400.0 / 8000.0;
		int k0 = (int)ts;
		double v = 0;
		for (int k = k0 - 8; k <= k0 + 8; k++) if (k >= 0 && k < nair && aon[k]) v += lvl(ad[k]) * rrc(ts - k - 0.5);
		au[na++] = (int16_t)(2400 * v + gauss() * sd);
	}
}

// ---- what dpmr.c calls besides fsk4 and the coder ----
static uint32_t tk;
uint32_t board_ticks(void) { return tk; }
void voice_out(const int16_t *pcm) { (void)pcm; vout++; }
int voice_room(void) { return 1; }
void voice_idle_check(void) {}

typedef struct { int calls, both_ms; dpmr_state_t first; } run_t;
// Feeds the audio in 80-sample chunks. bound_sample: a snapshot there proves a false sync was refused (no frame,
// no active call, no IDs). call_sample: where the real call's first FS2 is, for the header-recovery timing.
static run_t run(int bound_sample, int *bound_ok, int call_sample)
{
	const uint32_t initial_syncs = fsk4_syncs;
	run_t r = { .both_ms = -1 };
	int was = 0, done = 0;
	for (int n = 0; n < na; n += 80) {
		int k = na - n < 80 ? na - n : 80;
		dpmr_samples(au + n, k);
		tk += 840000;		// 84 MHz ticks: 80 samples at 8 kHz is 10 ms
		dpmr_poll();
		if (r.both_ms < 0 && dpmr.active && n >= call_sample) {
			r.first = dpmr;
			r.both_ms = (n + k - call_sample) / 8;
		}
		if (dpmr.active && !was) r.calls++;
		was = dpmr.active;
		if (bound_sample > 0 && !done && n >= bound_sample) {
			done = 1;
			*bound_ok = fsk4_syncs > initial_syncs && !dpmr.active && !dpmr.to && !dpmr.id && dpmr.frames == 0;
		}
	}
	return r;
}

int main(void)
{
	const uint32_t called = 0x123456, own = 0x0ABCDE;
	const int cc = 9;
	int bound_ok = 0;
	run_t r;

	// ---- a clean call: header, six whole superframes, end frame ----
	nair = 0; idle(120, 1); idle(72, 1);
	header_put(called, own, 1, cc);
	super_put(6, called, own, cc, 1);
	end_put(); idle(160, 0);
	render(250);
	dpmr_start();
	r = run(0, &bound_ok, (120 + 72 + 156) * 8000 / 2400);
	printf("     call: both IDs at %d ms from the first FS2, %u frames, %u voice, %u headers, %u ends, %d calls\n",
		r.both_ms, dpmr.frames, dpmr.voice, dpmr.heads, dpmr.ends, r.calls);
	check(dpmr.heads == 1, "one call: its header read");
	check(r.first.to == called && r.first.id == own && r.first.cc == cc, "header: both IDs and colour code 9 at once");
	check(r.both_ms >= 0 && r.both_ms < 250, "header recovery beats the superframe IDs");
	check(dpmr.ends == 1 && !dpmr.active && !dpmr.to && !dpmr.id, "the end frame ends the call");
	check(dpmr.frames == 13 && dpmr.voice == 96, "the superframes were sliced and their voice taken");
	check(r.calls == 1, "exactly one call");

	// ---- two false FS2s, then silence, then the real call ----
	nair = 0; idle(120, 1);
	int false_start = nair;
	put_lv(dpmr_fs2, 12, 1); cch_put(0, 0, 1, 2, 1); idle(384 - 12 - 36, 1);
	put_lv(dpmr_fs2, 12, 1); cch_put(0, 2, 1, 2, 1); idle(384 - 12 - 36, 1);
	idle(120, 0);			// carrier off: the hunt must get past the false syncs
	int call_air = nair + 72 + 156;
	idle(72, 1);
	header_put(called, own, 1, cc);
	super_put(6, called, own, cc, 1);
	end_put(); idle(160, 0);
	render(250);
	dpmr_start();
	int bound_sample = (false_start + 2 * 384 + 96) * 8000 / 2400;	// after both false frames, before the real one
	r = run(bound_sample, &bound_ok, call_air * 8000 / 2400);
	check(bound_ok, "the receiver detects false syncs and starts no call");
	check(dpmr.heads == 1 && r.first.to == called && r.first.id == own && r.first.cc == cc, "after the false syncs the real call still locks and reads its header");
	check(dpmr.ends == 1 && !dpmr.active && !dpmr.to && !dpmr.id, "the real call's end frame is still found");
	check(r.calls == 1, "the false syncs did not become a call");
#ifdef GATE_DROP
	check(vout == 0, "a gated call plays nothing");
#else
	check(vout > 0, "the call's voice plays");
#endif

	printf("%d checks, %s\n", checks, fails ? "FAILED" : "all passed");
	return fails != 0;
}
