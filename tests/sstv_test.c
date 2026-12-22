// Copyright (C) 2026 Manuel - EA7JRS. SPDX-License-Identifier: GPL-3.0-or-later
// SSTV on the PC: a test picture (colour bars and a gradient) sent in Martin M1, Scottie S1, Robot 36 and PD 120 (with
// its VIS header and leader, at 8 kHz, a sender's clock off by some parts per thousand, the audio's level and a noise
// floor), into the firmware's own sstv.c; how close the picture that comes out is (the mean error of the pixels, 0-255)
// and that it was taken as the right mode. -p writes the pictures (PPM) to /tmp.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <math.h>
#include "sstv.h"

static uint16_t got[SSTV_H][SSTV_W];
static int rows_seen;
void sstv_row(const uint16_t *px, int y0, int y1) { for (int y = y0; y < y1 && y < SSTV_H; y++) { memcpy(got[y], px, sizeof got[y]); rows_seen++; } }

#define FS 8000.0
static int16_t *buf; static size_t n, cap;
static double ph, clk = 1.0, amp = 12000, noise = 0;
static double gauss(void) { double u = (rand() + 1.0) / (RAND_MAX + 2.0), v = (rand() + 1.0) / (RAND_MAX + 2.0); return sqrt(-2 * log(u)) * cos(2 * M_PI * v); }
static double carry;			// fractional samples, for exact timing
static void tone(double hz, double ms)
{
	double want = ms / 1000.0 * FS * clk + carry; int k = (int)want; carry = want - k;
	for (int i = 0; i < k; i++) {
		if (n == cap) { cap = cap ? cap * 2 : 65536; buf = realloc(buf, cap * sizeof *buf); }
		ph += 2 * M_PI * hz / FS;
		double v = amp * sin(ph) + noise * gauss();
		buf[n++] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
	}
}
static double lum(int v) { return 1500 + v * 800.0 / 255.0; }
static void vis(int code)
{
	tone(1900, 300); tone(1200, 10); tone(1900, 300); tone(1200, 30);
	int par = 0;
	for (int b = 0; b < 7; b++) { int bit = code >> b & 1; par ^= bit; tone(bit ? 1100 : 1300, 30); }
	tone(par ? 1100 : 1300, 30); tone(1200, 30);
}
// the test picture: 8 colour bars over the top half, a grey gradient below (R, G, B 0-255)
static void pic(int x, int y, int w, int h, int *r, int *g, int *b)
{
	static const int bars[8][3] = { { 255, 255, 255 }, { 255, 255, 0 }, { 0, 255, 255 }, { 0, 255, 0 }, { 255, 0, 255 }, { 255, 0, 0 }, { 0, 0, 255 }, { 0, 0, 0 } };
	if (y < h / 2) { const int *c = bars[x * 8 / w]; *r = c[0]; *g = c[1]; *b = c[2]; }
	else { int v = x * 255 / (w - 1); *r = *g = *b = v; }
}
static void scan(int w, int y, int h, double ms, int ch)	// ch 0 R, 1 G, 2 B, 3 Y, 4 R-Y, 5 B-Y
{
	for (int x = 0; x < w; x++) {
		int r, g, b; pic(x, y, w, h, &r, &g, &b);
		double Y = 16 + (65.738 * r + 129.057 * g + 25.064 * b) / 256, ry = 128 + (112.439 * r - 94.154 * g - 18.285 * b) / 256, by = 128 + (-37.945 * r - 74.494 * g + 112.439 * b) / 256;
		double v = ch == 0 ? r : ch == 1 ? g : ch == 2 ? b : ch == 3 ? Y : ch == 4 ? ry : by;
		tone(lum((int)(v + 0.5)), ms / w);
	}
}
static void martin1(void) { vis(44); for (int y = 0; y < 256; y++) { tone(1200, 4.862); tone(1500, 0.572); scan(320, y, 256, 146.432, 1); tone(1500, 0.572); scan(320, y, 256, 146.432, 2); tone(1500, 0.572); scan(320, y, 256, 146.432, 0); tone(1500, 0.572); } }
static void scottie1(void) { vis(60); tone(1200, 9); for (int y = 0; y < 256; y++) { tone(1500, 1.5); scan(320, y, 256, 138.24, 1); tone(1500, 1.5); scan(320, y, 256, 138.24, 2); tone(1200, 9); tone(1500, 1.5); scan(320, y, 256, 138.24, 0); } }
static void robot36(void)
{
	vis(8);
	for (int y = 0; y < 240; y++) {
		tone(1200, 9); tone(1500, 3); scan(320, y, 240, 88, 3);
		tone(y % 2 ? 2300 : 1500, 4.5); tone(1900, 1.5); scan(320, y, 240, 44, y % 2 ? 5 : 4);
	}
}
static void pd120(void)
{
	vis(95);
	for (int y = 0; y < 496; y += 2) { tone(1200, 20); tone(1500, 2.08); scan(640, y, 496, 121.6, 3); scan(640, y, 496, 121.6, 4); scan(640, y, 496, 121.6, 5); scan(640, y + 1, 496, 121.6, 3); }
}

static double score(int w, int h)	// the mean error against the picture (the decoder's RGB565, rows scaled)
{
	double e = 0; int k = 0;
	for (int sy = 8; sy < SSTV_H - 8; sy += 4) for (int sx = 8; sx < SSTV_W - 8; sx += 3) {
		int y = sy * h / SSTV_H, x = sx * w / SSTV_W; int r, g, b; pic(x, y, w, h, &r, &g, &b);
		if (abs((sx * w / SSTV_W) * 8 / w - ((sx + 3) * w / SSTV_W) * 8 / w) || (sy * h / SSTV_H < h / 2) != ((sy + 4) * h / SSTV_H < h / 2)) continue;	// (not at a bar's edge)
		uint16_t p = got[sy][sx];
		int R = (p >> 11) << 3, G = ((p >> 5) & 63) << 2, B = (p & 31) << 3;
		e += (abs(R - r) + abs(G - g) + abs(B - b)) / 3.0; k++;
	}
	return k ? e / k : 255;
}
static int fails, checks;
static void run(const char *name, void (*send)(void), int w, int h, double clock, double snr_db, int want_ok, int dump)
{
	n = 0; carry = 0; ph = 0; clk = clock; noise = amp / sqrt(2) / pow(10, snr_db / 20);
	memset(got, 0, sizeof got); rows_seen = 0;
	tone(1500, 500); send(); tone(1500, 300);
	sstv_reset();
	for (size_t i = 0; i < n; i += 256) sstv_samples(buf + i, (int)(n - i < 256 ? n - i : 256));
	for (int k = 0; k < 2000; k++) { int16_t z[256] = { 0 }; sstv_samples(z, 256); }	// silence: the picture ends
	double s = score(w, h);
	int ok = !strcmp(sstv_mode(), name) && s < 40;
	checks++;
	if (ok != want_ok) fails++;
	printf("%s %-10s clock %+5.1f %%  S/N %4.0f dB: as %-10s %3d rows, error %5.1f\n", ok == want_ok ? "ok  " : "FAIL", name, (clock - 1) * 100, snr_db, sstv_mode()[0] ? sstv_mode() : "-", rows_seen, s);
	if (dump) {
		char f[64]; sprintf(f, "/tmp/sstv_%s.ppm", name); for (char *c = f; *c; c++) if (*c == ' ') *c = '_';
		FILE *o = fopen(f, "wb"); fprintf(o, "P6 %d %d 255\n", SSTV_W, SSTV_H);
		for (int y = 0; y < SSTV_H; y++) for (int x = 0; x < SSTV_W; x++) { uint16_t p = got[y][x]; fputc((p >> 11) << 3, o); fputc(((p >> 5) & 63) << 2, o); fputc((p & 31) << 3, o); }
		fclose(o);
	}
}
int main(int argc, char **argv)
{
	int dump = argc > 1 && !strcmp(argv[1], "-p");
	run("Martin M1", martin1, 320, 256, 1.0, 30, 1, dump);
	run("Scottie S1", scottie1, 320, 256, 1.0, 30, 1, dump);
	run("Robot 36", robot36, 320, 240, 1.0, 30, 1, dump);
	run("PD 120", pd120, 640, 496, 1.0, 30, 1, dump);
	run("Martin M1", martin1, 320, 256, 1.004, 30, 1, 0);
	run("Scottie S1", scottie1, 320, 256, 0.996, 30, 1, 0);
	run("PD 120", pd120, 640, 496, 1.003, 20, 1, 0);
	run("Robot 36", robot36, 320, 240, 1.0, 10, 1, 0);
	printf("%d checks, %d failed\n", checks, fails);
	return fails != 0;
}
