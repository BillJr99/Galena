// SPDX-License-Identifier: GPL-3.0-or-later
// dPMR on the PC (GitHub #83): the CCH's 12-bit halves make the called ID (frames 0 and 1) and the caller's own ID
// (frames 2 and 3), taken only from a CCH whose CRC is good and shown once both halves are in.
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "../src/dpmr.c"

// what dpmr.c calls besides the CCH
void conceal_reset(conceal_t *c) { (void)c; }
#ifdef VOICE_AMBE	// (without: the stand-ins of digivoice.h, as the radio has them)
int conceal_ambe(conceal_t *c, uint8_t bits[49], int r, int e0) { (void)c; (void)bits; (void)r; (void)e0; return 0; }
#endif
uint32_t fsk4_syncs;
void fsk4_resync(void) {}
int fsk4_span(int8_t *out, int from, int n, const int8_t *sync, int ns) { return 0; }
void fsk4_start(const fsk4_cfg_t *c) { (void)c; }
void fsk4_samples(const int16_t *x, int n) { (void)x; (void)n; }
int fsk4_locked(void) { return 1; }
#ifdef VOICE_AMBE	// (without: the stand-ins of digivoice.h, as the radio has them)
int ambe_decode_e0(const uint8_t v[9], uint8_t bits[49], int *e0) { (void)v; (void)bits; *e0 = 0; return 0; }
void codec_decode(const uint8_t bits[49], int16_t pcm[CODEC_FRAME]) { (void)bits; memset(pcm, 0, CODEC_FRAME * sizeof *pcm); }
#endif
static int played, loud;
void voice_out(const int16_t *pcm) { played++; for (int i = 0; i < CODEC_FRAME; i++) loud += pcm[i] != 0; }
int voice_room(void) { return 1; }
void voice_idle_check(void) {}

static int fails, n;
static void check(int ok, const char *what) { n++; printf("%s %s\n", ok ? "ok  " : "FAIL", what); if (!ok) fails++; }

// a CCH on the air: 6 data bytes (frame number, 12 bits of an ID, mode 0 voice, the CRC-7 in the last 7 bits), each
// a Hamming (12,8) word, column interleaved, PN9 whitened
static void build(uint8_t air[9], int fn, uint16_t half, int bad_crc)
{
	static const uint8_t syn[12] = { 14, 7, 10, 5, 11, 12, 6, 3, 8, 4, 2, 1 };
	uint8_t d[6] = { 0 };
	d[0] = (uint8_t)(fn << 6 | (half >> 6));
	d[1] = (uint8_t)((half & 0x3F) << 2);		// mode bits 14-15 zero
	for (int c = 0; c < 128; c++) {			// the CRC field: bits 41-47 (the low 7 bits of d[5])
		d[5] = (uint8_t)((d[5] & 0x80) | c);
		uint8_t crc = 0;
		for (int i = 0; i < 6; i++) for (int j = 0; j < 8; j++) { int fb = ((crc >> 6) ^ (d[i] >> (7 - j))) & 1; crc = (uint8_t)(((crc << 1) & 0x7F) ^ (fb ? 0x09 : 0)); }
		if (crc == 0) break;
	}
	if (bad_crc) d[3] ^= 0x10;
	uint16_t w[6];
	for (int i = 0; i < 6; i++) { uint8_t p = 0; for (int j = 0; j < 8; j++) if (d[i] & (0x80 >> j)) p ^= syn[j]; w[i] = (uint16_t)(d[i] << 4 | p); }
	memset(air, 0, 9);
	uint16_t pn = 0x1FF;
	for (int i = 0; i < 72; i++) {
		unsigned bit = (w[i % 6] >> (11 - i / 6)) & 1u;
		bit ^= pn & 1u;
		pn = (uint16_t)((pn >> 1) | (((pn ^ (pn >> 4)) & 1u) << 8));
		air[i / 8] |= (uint8_t)(bit << (7 - i % 8));
	}
}

int main(void)
{
	uint8_t air[9], fn;
	const uint32_t called = 0x123456, own = 0x0ABCDE;
	dpmr_start();
	build(air, 0, called >> 12, 0); check(cch(air, &fn) == 1 && fn == 0, "frame 0 decodes, frame number 0");
	check(dpmr.to == 0 && dpmr.id == 0, "half an ID: nothing shown yet");
	build(air, 1, called & 0xFFF, 0); cch(air, &fn);
	check(dpmr.to == called, "frames 0 + 1: the called ID");
	check(dpmr.id == 0, "the caller's own ID not yet");
	build(air, 2, 0x777, 1); check(cch(air, &fn) == 0, "a CCH with a bad CRC is refused");
	check(dpmr.id == 0, "and gives no half");
	build(air, 2, own >> 12, 0); cch(air, &fn);
	build(air, 3, own & 0xFFF, 0); cch(air, &fn);
	check(dpmr.id == own, "frames 2 + 3: the caller's own ID");
	build(air, 0, 0x0FF, 1); cch(air, &fn);
	check(dpmr.to == called && dpmr.id == own, "a damaged frame later changes neither");
	dpmr.active = 1; dpmr_poll();			// (fsk4_locked() is 1 here: still in the call)
	check(dpmr.id == own, "still the same call: kept");
	memset(vf, 0xA5, sizeof vf); vf_head = vf_tail + 4;	// four voice frames received
	dpmr_poll(); dpmr_poll();
	check(played == 4 && !loud, "received voice with no codec: played as silence");
	dpmr_start();
	check(dpmr.id == 0 && dpmr.to == 0, "a new start: cleared");
	printf("%d checks, %d failed\n", n, fails);
	return fails != 0;
}
