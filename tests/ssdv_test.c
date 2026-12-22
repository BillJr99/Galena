// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Manuel - EA7JRS
// SSDV: the decoder against Philip Heron's (the mean colour of every 16x16 block), Reed-Solomon, lost packets, and the
// FSK receiver: the packets sent as the APRS LoRa+ tracker sends them (preamble, sync word 2D D4, the packet without
// its 0x55, GFSK BT 0.5, +/-1.2 kHz) turned into the discriminator's 8 kHz audio, with noise, at 4800 and 2400 Bd
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "../src/ssdv.h"
#include "ssdv_vec.h"
static int fails, checks;
#define CHECK(c, m) do { checks++; if (!(c)) { printf("FAIL %s\n", m); fails++; } else printf("ok   %s\n", m); } while (0)

static uint8_t img[240][320][3]; static int drawn_px;
static void px(int x, int y, int w, int h, const color_t *p)
{
	for (int j = 0; j < h; j++) for (int i = 0; i < w; i++) {
		color_t c = p[j * w + i]; uint8_t *o = img[y + j][x + i];
		o[0] = (uint8_t)((c >> 11) << 3 | (c >> 13)); o[1] = (uint8_t)(((c >> 5) & 63) << 2 | ((c >> 9) & 3)); o[2] = (uint8_t)((c & 31) << 3 | ((c >> 2) & 7));
		drawn_px++;
	}
}
static double block_err(int *worst)		// mean |difference| of the 16x16 block means, and the worst
{
	double sum = 0; *worst = 0;
	for (int by = 0; by < 15; by++) for (int bx = 0; bx < 20; bx++) for (int c = 0; c < 3; c++) {
		int s = 0;
		for (int y = 0; y < 16; y++) for (int x = 0; x < 16; x++) s += img[by * 16 + y][bx * 16 + x][c];
		int d = abs((s + 128) / 256 - vec_means[(by * 20 + bx) * 3 + c]);
		sum += d; if (d > *worst) *worst = d;
	}
	return sum / 900;
}
static int decode_all(int drop)
{
	memset(img, 0, sizeof img); drawn_px = 0;
	ssdv_dec_reset();
	for (int k = 0; k < VEC_PKTS; k++) {
		if (k == drop) continue;
		uint8_t p[256]; memcpy(p, vec_pkts + 256 * k, 256);
		if (ssdv_check(p) < 0) return -1;
		ssdv_dec_packet(p, px);
	}
	return drawn_px;
}

// ---- the air: GFSK as an SX126x sends it, the FM discriminator's flat audio at 8 kHz ----
static int16_t *au; static int nau, cau;
static double noise(void) { double u = (rand() + 1.0) / (RAND_MAX + 2.0), v = (rand() + 1.0) / (RAND_MAX + 2.0); return sqrt(-2 * log(u)) * cos(6.283185307 * v); }
static void air(int baud, double amp, double sigma, double clock_ppm, int corrupt)
{
	int nb = 0; static uint8_t bits[VEC_PKTS * 300 * 8];
	for (int k = 0; k < VEC_PKTS; k++) {
		uint8_t f[5 + 2 + 255]; memset(f, 0xAA, 5); f[5] = 0x2D; f[6] = 0xD4;
		memcpy(f + 7, vec_pkts + 256 * k + 1, 255);
		if (corrupt) for (int e = 0; e < corrupt; e++) f[7 + 3 + e * 13] ^= 0x5A;	// bytes Reed-Solomon has to put right
		for (int i = 0; i < (int)sizeof f; i++) for (int b = 7; b >= 0; b--) bits[nb++] = (f[i] >> b) & 1;
		for (int i = 0; i < 40; i++) bits[nb++] = (uint8_t)(i & 1);	// a gap between packets
	}
	int up = 96000 / baud * (1 + 0);		// 96 kHz: 20 (40) samples a bit
	double bt = 0.5, g[160]; int gl = up * 3, gs = 0;	// Gaussian, +-1.5 bits
	for (int i = 0; i < gl; i++) { double t = (i - gl / 2.0) / up, s = sqrt(log(2.0)) / (2 * 3.14159265 * bt); g[i] = exp(-t * t / (2 * s * s)); gs += 0; }
	double gsum = 0; for (int i = 0; i < gl; i++) gsum += g[i];
	int n96 = nb * up; double rate = 1 + clock_ppm * 1e-6;
	nau = n96 / 12 + 100; au = realloc(au, nau * sizeof *au); cau = 0;
	double lp = 0;
	for (int n = 0; n < n96; n += 12) {	// every 12th: 8 kHz
		double acc = 0;
		for (int i = 0; i < gl; i++) { int m = (int)((n - i + gl / 2) * rate); int b = m / up; if (b >= 0 && b < nb) acc += g[i] * (bits[b] ? 1 : -1); }
		double v = amp * acc / gsum + 300 + sigma * noise();	// a small DC offset too
		lp += 0.7 * (v - lp);		// the tap's own roll-off
		au[cau++] = (int16_t)(lp > 32767 ? 32767 : lp < -32768 ? -32768 : lp);
	}
}
static int receive(int baud)
{
	ssdvrx_start(baud);
	ssdvrx_frames = ssdvrx_good = ssdvrx_fixed = ssdvrx_bad = 0;
	memset(img, 0, sizeof img); drawn_px = 0; ssdv_dec_reset();
	int got = 0;
	for (int i = 0; i < cau; i += 80) {
		ssdvrx_samples(au + i, cau - i < 80 ? cau - i : 80);
		uint8_t p[256];
		while (ssdvrx_take(p)) { got++; ssdv_dec_packet(p, px); }
	}
	return got;
}

int main(void)
{
	int worst; char m[160];
	// the decoder
	CHECK(decode_all(-1) == 320 * 240, "decoder: every pixel of the 20 packets drawn");
	double e = block_err(&worst);
	snprintf(m, sizeof m, "decoder: block colours as Philip Heron's ssdv (mean %.2f, worst %d)", e, worst);
	CHECK(e < 3 && worst <= 12, m);
	CHECK(ssdv_dec_done(), "decoder: the image's last MCU");
	ssdv_info_t inf; ssdv_header(vec_pkts, &inf);
	CHECK(!strcmp(inf.call, "EA7JRS") && inf.width == 320 && inf.height == 240 && inf.quality == 4 && inf.mode == 0, "header: EA7JRS, 320x240, quality 4 (the field holds it XOR 4), 2x2");
	int n = decode_all(7);
	CHECK(n > 320 * 240 * 8 / 10 && n < 320 * 240, "a lost packet: the rest of the image still decodes");
	{	// Reed-Solomon: 16 bytes wrong in a packet are put right, 17 are not
		uint8_t p[256]; memcpy(p, vec_pkts + 256 * 3, 256);
		for (int i = 0; i < 16; i++) p[20 + 11 * i] ^= (uint8_t)(0x11 + i);
		int r = ssdv_check(p);
		CHECK(r == 16 && !memcmp(p, vec_pkts + 256 * 3, 256), "Reed-Solomon: 16 bytes corrected");
		memcpy(p, vec_pkts + 256 * 3, 256);
		for (int i = 0; i < 17; i++) p[20 + 11 * i] ^= 0x33;
		CHECK(ssdv_check(p) < 0, "Reed-Solomon: 17 bytes wrong, the packet is refused");
	}
	// the receiver
	srand(7);
	air(4800, 4000, 300, 0, 0);
	n = receive(4800);
	e = block_err(&worst);
	snprintf(m, sizeof m, "FSK 4800 Bd: %d of 20 packets (good %u, corrected %u), image mean error %.2f", n, ssdvrx_good, ssdvrx_fixed, e);
	CHECK(n == 20 && e < 3, m);
	air(2400, 4000, 300, 0, 0);
	n = receive(2400);
	snprintf(m, sizeof m, "FSK 2400 Bd: %d of 20 packets", n);
	CHECK(n == 20, m);
	air(4800, 4000, 300, 0, 0);
	for (int i = 0; i < cau; i++) au[i] = (int16_t)-au[i];
	n = receive(4800);
	snprintf(m, sizeof m, "FSK 4800 Bd, the discriminator the other way round: %d of 20", n);
	CHECK(n == 20, m);
	air(4800, 4000, 300, 300, 0);
	n = receive(4800);
	snprintf(m, sizeof m, "FSK 4800 Bd, the sender's clock 300 ppm off: %d of 20", n);
	CHECK(n == 20, m);
	air(4800, 4000, 300, 0, 6);
	n = receive(4800);
	snprintf(m, sizeof m, "FSK 4800 Bd, 6 bytes wrong in every packet: %d of 20 (corrected %u)", n, ssdvrx_fixed);
	CHECK(n == 20 && ssdvrx_fixed == 20, m);
	air(4800, 4000, 1000, 0, 0);
	n = receive(4800);
	snprintf(m, sizeof m, "FSK 4800 Bd, noise 1000 on a signal of 4000: %d of 20 (corrected %u)", n, ssdvrx_fixed);
	CHECK(n >= 19, m);
	for (int s = 1200; s <= 1600; s += 200) {	// where it stops, for the record
		air(4800, 4000, s, 0, 0);
		n = receive(4800);
		printf("     noise %d: %d of 20 packets (%u corrected, %u synced, %u refused)\n", s, n, ssdvrx_fixed, ssdvrx_frames, ssdvrx_bad);
	}
	printf(fails ? "%d of %d FAILED\n" : "all %d passed\n", fails ? fails : checks, checks);
	return fails;
}
