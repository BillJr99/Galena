// 1.4: damaged voice frames are caught, not played (P25 IMBE code words through the real decoder with bit errors;
// AMBE+2 frames through ambe_decode, in a build with VOICE_DIR only). A wrongly decoded frame is what comes out as a loud squawk.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include "conceal.h"
#include "digivoice.h"
int p25_codeword_vector(const uint8_t *cw, int16_t *v, int *e0);
// the encoder side of an IMBE code word, as p25tx.c builds it
uint32_t fec_golay23(uint16_t d); uint32_t fec_ham15(uint16_t d); void fec_init(void);
static void imbe_cw(const int16_t *u, uint8_t *cw)
{
	uint32_t p = (uint32_t)(u[0] & 0xFFF) << 4, w[8];
	w[0] = fec_golay23((uint16_t)u[0]);
	for (int k = 1; k < 7; k++) { int len = k < 4 ? 23 : 15; uint32_t m = 0;
		for (int i = 0; i < len; i++) { p = (173u * p + 13849u) & 0xFFFF; m = m << 1 | (p >> 15); }
		w[k] = (k < 4 ? fec_golay23((uint16_t)u[k]) : fec_ham15((uint16_t)u[k])) ^ m; }
	w[7] = (uint32_t)(u[7] & 0x7F);
	static const uint8_t len[8] = { 23, 23, 23, 23, 15, 15, 15, 7 }; int o = 0;
	for (int k = 0; k < 8; k++) for (int b = len[k] - 1; b >= 0; b--) cw[o++] = (uint8_t)((w[k] >> b) & 1);
}
static int fails;
#define CHECK(c, ...) do { if (c) printf("ok   "); else { printf("FAIL "); fails++; } printf(__VA_ARGS__); printf("\n"); } while (0)
int main(void)
{
	fec_init(); srand(7);
	static const uint16_t wmax[8] = { 4095, 4095, 4095, 4095, 2047, 2047, 2047, 127 };
	for (int ber10 = 0; ber10 <= 120; ber10 += 20) {		// bit error rate in tenths of a percent
		conceal_t c; conceal_reset(&c);
		int played = 0, wrong_played = 0, wrong_all = 0, n = 4000;
		for (int f = 0; f < n; f++) {
			int16_t u[8], v[8]; uint8_t cw[144];
			for (int k = 0; k < 8; k++) u[k] = (int16_t)(rand() % (wmax[k] + 1));
			imbe_cw(u, cw);
			for (int i = 0; i < 144; i++) if (rand() % 1000 < ber10) cw[i] ^= 1;
			int e0 = 0, et = p25_codeword_vector(cw, v, &e0);
			int wrong = memcmp(u, v, 4 * sizeof u[0]) != 0;	// the Golay words: u0 (pitch, how many bands) and u1-u3 (the
								// loud parts); the Hamming and plain bits carry fine detail and are allowed to err
			wrong_all += wrong;
			int r = conceal_imbe(&c, v, e0, et);
			if (r == CONCEAL_PLAY) { played++; if (wrong) wrong_played++; }
		}
		printf("     P25 IMBE  BER %4.1f%%: %4d of %d played, %3d of them wrong (%.2f%%; until 1.3.1 %d wrong frames played), %u repeats, %u muted\n",
		       ber10 / 10.0, played, n, wrong_played, played ? 100.0 * wrong_played / played : 0, wrong_all, c.repeats, c.mutes);
		if (ber10 == 0) CHECK(played == n && !wrong_played, "P25: a clean signal plays every frame");
		else if (ber10 <= 20) CHECK(played > n * 85 / 100 && wrong_played * 100 <= played, "P25 BER %.1f%%: most frames play (repeats of good ones are not heard), wrong ones caught", ber10 / 10.0);
		else CHECK(wrong_played * 10 <= wrong_all, "P25 BER %.1f%%: at least 9 in 10 wrong frames caught", ber10 / 10.0);
	}
#ifdef VOICE_AMBE
	for (int ber10 = 0; ber10 <= 120; ber10 += 20) {
		conceal_t c; conceal_reset(&c);
		int played = 0, wrong_played = 0, n = 4000;
		for (int f = 0; f < n; f++) {
			uint8_t bits[49], fr[9], out[49];
			for (int i = 0; i < 49; i++) bits[i] = (uint8_t)(rand() & 1);
			ambe_encode(bits, fr);
			for (int i = 0; i < 72; i++) if (rand() % 1000 < ber10) fr[i >> 3] ^= (uint8_t)(0x80 >> (i & 7));
			int e0 = 0, r = ambe_decode_e0(fr, out, &e0);
			int wrong = memcmp(bits, out, 24) != 0;	// (the protected first two words: what carries the voice's shape)
			if (conceal_ambe(&c, out, r, e0) == CONCEAL_PLAY) { played++; if (wrong) wrong_played++; }
		}
		printf("     AMBE+2    BER %4.1f%%: %4d of %d played, %3d of them wrong, %u repeats, %u muted\n", ber10 / 10.0, played, n, wrong_played, c.repeats, c.mutes);
		if (ber10 == 0) CHECK(played == n && !wrong_played, "AMBE+2: a clean signal plays every frame");
		else if (ber10 <= 40) CHECK(played > n * 85 / 100 && wrong_played * 200 <= played, "AMBE+2 BER %.1f%%: most frames play, at most 1 in 200 wrong", ber10 / 10.0);
	}
#else
	{ conceal_t c; conceal_reset(&c); uint8_t bits[49], fr[9]; int16_t pcm[CODEC_FRAME]; int loud = 0, e0 = 9;
	  memset(bits, 1, sizeof bits); memset(fr, 0xFF, sizeof fr); memset(pcm, 0x55, sizeof pcm);
	  CHECK(!codec_ready() && !codec_start(), "no AMBE voice in this build: no codec ready, ever");
	  int r = ambe_decode_e0(fr, bits, &e0);
	  CHECK(conceal_ambe(&c, bits, r, e0) == CONCEAL_MUTE, "its frames are muted");
	  codec_decode(bits, pcm); for (int i = 0; i < CODEC_FRAME; i++) loud += pcm[i] != 0;
	  CHECK(!loud, "and decode to silence"); }
	printf("     AMBE+2 bit error checks: not run, they need the voice source (make VOICE_DIR=... test)\n");
#endif
	printf(fails ? "%d FAILED\n" : "all passed\n", fails);
	return fails != 0;
}
