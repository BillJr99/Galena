// SPDX-License-Identifier: GPL-3.0-or-later
// SSTV transmit (1.5) on the PC: each mode's tones (sstvtx.c) as the audio a receiving radio's FM discriminator gives
// (a continuous-phase tone, 8 kHz), into the SSTV receiver (sstv.c), and the picture it draws against the one sent.
// Checks the mode it finds, that the picture comes whole and from its first line (the VIS code), and the pixels' mean
// error; then the same with noise and a sample clock off by 150 ppm, without the VIS code (the receiver finds the mode
// from the line length), the Morse ID after a picture (no second picture), and noise alone.
//   build/sstvtx_test [dir]      (dir: the frames and the received pictures as PPM files, to look at)
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "sstvtx.h"
#include "sstv.h"
#include "fonts.h"
#include "port.h"

// ---- the data flash: a start-up picture (240 x 320, "WXBI") made up here ----
static uint8_t boot[16 + 240 * 320 * 2];
static int have_boot;
int flash_read(uint32_t addr, void *buf, uint32_t len)
{
	if (have_boot && addr >= BOOT_IMG_ADDR && addr + len <= BOOT_IMG_ADDR + sizeof boot) memcpy(buf, boot + (addr - BOOT_IMG_ADDR), len);
	else memset(buf, 0xFF, len);
	return 1;
}
static uint16_t rgb565(int r, int g, int b) { return (uint16_t)((r & 0xF8) << 8 | (g & 0xFC) << 3 | (b & 0xF8) >> 3); }
static void make_boot(void)		// a sky, a sun, hills, a house; sharp edges and soft gradients
{
	memcpy(boot, "WXBI", 4); boot[4] = 240; boot[5] = 0; boot[6] = 320 & 255; boot[7] = 320 >> 8;
	for (int y = 0; y < 320; y++)
		for (int x = 0; x < 240; x++) {
			int r = 40 + y * 120 / 320, g = 90 + y * 100 / 320, b = 230 - y * 60 / 320;	// sky
			int dx = x - 170, dy = y - 70;
			if (dx * dx + dy * dy < 30 * 30) { r = 255; g = 210; b = 40; }			// sun
			int hill = 200 + (int)(25 * sin(x / 30.0));
			if (y > hill) { r = 40; g = 140 - (y - hill) / 3; b = 50; }			// hills
			if (x > 40 && x < 110 && y > 170 && y < 240) { r = 200; g = 60; b = 50; }	// a house
			if (x > 60 && x < 80 && y > 205 && y < 240) { r = 90; g = 50; b = 20; }	// its door
			if (y >= 300) { int v = x * 255 / 239; r = g = b = v; }			// a grey ramp at the bottom
			uint16_t c = rgb565(r, g, b);
			boot[16 + (y * 240 + x) * 2] = (uint8_t)c; boot[17 + (y * 240 + x) * 2] = (uint8_t)(c >> 8);
		}
	have_boot = 1;
}

// ---- the receiver's screen ----
static uint16_t scr[SSTV_H][SSTV_W];
void sstv_row(const uint16_t *px, int y0, int y1) { for (int y = y0; y < y1 && y < SSTV_H; y++) if (y >= 0) memcpy(scr[y], px, sizeof scr[0]); }

// ---- the radio between: tones to 8 kHz audio ----
#define FS 8000.0
static int16_t *au; static long nau, cap;
static double t_now, ph, ppm, noise;	// the sender's time (s); the tone's phase; the receiver's clock error; noise (rms)
static uint32_t rnd = 12345;
static double gauss(void)
{
	double s = 0;
	for (int i = 0; i < 12; i++) { rnd = rnd * 1103515245u + 12345u; s += (rnd >> 8) / 16777216.0; }
	return s - 6.0;
}
static void put(double hz, double sec)	// a tone (0: silence) for sec, phase continuous
{
	double t1 = t_now + sec;
	for (;;) {
		double ts = nau / FS * (1.0 + ppm * 1e-6);	// the next sample's time, by the receiver's clock
		if (ts >= t1) break;
		if (nau >= cap) { cap = cap ? cap * 2 : 1 << 20; au = realloc(au, (size_t)cap * sizeof *au); }
		double v = hz > 0 ? 8000.0 * sin(ph + 2 * M_PI * hz * (ts - t_now)) : 0;
		if (noise > 0) v += noise * gauss();
		au[nau++] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
	}
	ph = fmod(ph + 2 * M_PI * hz * sec, 2 * M_PI);
	t_now = t1;
}
static void feed(void)			// the audio so far into the receiver, 256 samples at a time (as the radio does)
{
	static long done;
	if (nau < done) done = 0;
	for (; done + 256 <= nau; done += 256) sstv_samples(au + done, 256);
}
static void restart(void) { nau = 0; t_now = 0; ph = 0; feed(); }
static double drift;			// the radio's timer schedule against the exact times, seconds (the worst)
static int send(int vis)		// one picture's tones (vis 0: the leader and VIS code left out); returns the tones
{
	// each tone as long as the radio makes it: whole 84 MHz timer ticks, the fraction carried (sstvtx_ticks)
	sstvtx_tone_t t; int n = 0; uint32_t rem = 0; double exact = 0, ticks = 0;
	sstvtx_start();
	while (sstvtx_next(&t)) {
		n++;
		uint32_t k = sstvtx_ticks(t.ns, &rem);
		exact += t.ns * 1e-9; ticks += k;
		if (fabs(ticks / 84e6 - exact) > drift) drift = fabs(ticks / 84e6 - exact);
		if (!vis && t.line < 0) continue;
		put(t.hz, k / 84e6);
		if (n % 512 == 0) feed();
	}
	feed();
	return n;
}
static void morse_id(void)		// "DE N0CALL" at 20 wpm, a 700 Hz tone on and off (the gaps: the quiet carrier)
{
	static const char *const code[] = { "-..", ".", "", "-.", "-----", "-.-.", ".-", ".-..", ".-.." };
	double dot = 0.060;
	put(0, 0.3);
	for (unsigned i = 0; i < sizeof code / sizeof code[0]; i++) {
		if (!code[i][0]) { put(0, dot * 4); continue; }
		for (const char *c = code[i]; *c; c++) { put(700, *c == '-' ? dot * 3 : dot); put(0, dot); }
		put(0, dot * 2);
	}
	put(0, 1.0);
	feed();
}

// ---- comparing ----
static uint16_t want[SSTV_H][SSTV_W];
static void expect(int h, int shift)	// what the receiver should show if its line 0 is the frame's line shift
{
	memset(want, 0, sizeof want);
	for (int yr = 0; yr < h; yr++) {
		int y = yr + shift;
		if (y < 0 || y >= h) continue;
		const uint16_t *px = sstvtx_row(y);
		uint16_t row[SSTV_W];
		for (int x = 0; x < SSTVTX_W; x++) row[x * SSTV_W / SSTVTX_W] = px[x];	// (the last pixel on a column, as sstv.c)
		int y0 = yr * SSTV_H / h, y1 = (yr + 1) * SSTV_H / h;
		if (y1 <= y0) y1 = y0 + 1;
		for (int r = y0; r < y1 && r < SSTV_H; r++) memcpy(want[r], row, sizeof row);
	}
}
static void rgb8(uint16_t c, int *r, int *g, int *b) { *r = (c >> 11) << 3 | c >> 13; *g = ((c >> 5) & 63) << 2 | ((c >> 9) & 3); *b = (c & 31) << 3 | ((c >> 2) & 7); }
static double err(int r0, int r1, int dx)	// mean absolute error a colour (0..255), rows r0..r1-1, the picture moved dx columns
{
	double s = 0; long n = 0;
	for (int y = r0; y < r1; y++)
		for (int x = 4; x < SSTV_W - 4; x++) {
			int a[3], b[3];
			rgb8(scr[y][x], &a[0], &a[1], &a[2]); rgb8(want[y][x - dx], &b[0], &b[1], &b[2]);
			for (int c = 0; c < 3; c++) s += abs(a[c] - b[c]);
			n += 3;
		}
	return n ? s / n : 999;
}
static void ppm_out(const char *dir, const char *name, int which, int h)	// 0 the screen, 1 the frame sent (320 x h)
{
	if (!dir) return;
	char fn[512]; snprintf(fn, sizeof fn, "%s/%s.ppm", dir, name);
	FILE *f = fopen(fn, "wb"); if (!f) return;
	int w = which ? SSTVTX_W : SSTV_W, hh = which ? h : SSTV_H;
	fprintf(f, "P6\n%d %d\n255\n", w, hh);
	for (int y = 0; y < hh; y++) {
		const uint16_t *px = which ? sstvtx_row(y) : scr[y];
		for (int x = 0; x < w; x++) { int r, g, b; rgb8(px[x], &r, &g, &b); fputc(r, f); fputc(g, f); fputc(b, f); }
	}
	fclose(f);
}

static int fails;
static void check(int ok, const char *what) { if (!ok) { fails++; printf("    FAIL: %s\n", what); } }
typedef struct { const char *mode; uint32_t count; int busy, shift, dx; double e0, e, top; } result_t;
static result_t receive(int mode, int pic, int vis, const char *dir, const char *tag)
{
	result_t r; memset(&r, 0, sizeof r);
	int h = sstvtx_lines(mode);
	sstvtx_setup(mode, pic, "N0CALL", &f_med, &f_big);
	memset(scr, 0, sizeof scr);
	sstv_reset();				// (each case on its own: nothing left over from the last)
	put(0, 0.5); feed();
	uint32_t before = sstv_count();
	send(vis);
	put(0, 0.3); feed();
	r.mode = sstv_mode(); r.count = sstv_count() - before; r.busy = sstv_busy();
	double best = 1e9;
	for (int s = -2; s <= 10; s++) {	// which frame line came out as the receiver's first
		expect(h, s);
		for (int dx = -3; dx <= 3; dx++) { double e = err(10, SSTV_H - 10, dx); if (e < best) { best = e; r.shift = s; r.dx = dx; } }
	}
	r.e = best;
	expect(h, 0); r.e0 = err(0, SSTV_H, 0);
	r.top = err(0, 8, 0);			// the first rows (the first lines of the frame)
	if (dir) { char n[64]; snprintf(n, sizeof n, "rx_%s", tag); ppm_out(dir, n, 0, h); }
	return r;
}

int main(int argc, char **argv)
{
	const char *dir = argc > 1 ? argv[1] : 0;
	make_boot();
	sstv_reset();
	printf("SSTV transmit loopback (sstvtx.c -> 8 kHz FM audio -> sstv.c)\n");
	printf("%-11s %-7s %6s  %-11s %5s %5s %3s %6s %6s %6s\n", "mode", "picture", "time", "found", "whole", "line0", "dx", "err", "err@0", "top");
	static const char *const pn[SSTVTX_NPICS] = { "whole", "fill", "card" };
	for (int m = 0; m < SSTVTX_NMODES; m++)
		for (int p = 0; p < SSTVTX_NPICS; p++) {
			char tag[48]; snprintf(tag, sizeof tag, "%s_%s", sstvtx_name(m), pn[p]);
			for (char *q = tag; *q; q++) if (*q == ' ') *q = '_';
			restart();
			result_t r = receive(m, p, 1, dir, tag);
			printf("%-11s %-7s %5.1fs  %-11s %5u %5d %3d %6.2f %6.2f %6.2f\n", sstvtx_name(m), pn[p], sstvtx_ms(m) / 1000.0, r.mode, r.count, r.shift, r.dx, r.e, r.e0, r.top);
			if (dir) { char n[64]; snprintf(n, sizeof n, "tx_%s", tag); ppm_out(dir, n, 1, sstvtx_lines(m)); }
			check(!strcmp(r.mode, sstvtx_name(m)), "the mode found");
			check(r.count == 1 && !r.busy, "the picture received whole");
			check(r.shift == 0 && r.dx >= -1 && r.dx <= 1, "the picture from its first line, in place");
			check(r.e0 < (p == SSTVTX_CARD ? 8.0 : 5.0), "mean error under 5 (of 255; the test card's sharp colour edges 8)");
		}
	// the same through a poorer path: noise (about 20 dB below the tone) and the receiver's clock 150 ppm off
	printf("with noise and a 150 ppm clock error:\n");
	noise = 800; ppm = 150;
	for (int m = 0; m < SSTVTX_NMODES; m++) {
		restart();
		result_t r = receive(m, SSTVTX_WHOLE, 1, 0, "");
		printf("%-11s %-7s %5.1fs  %-11s %5u %5d %3d %6.2f %6.2f %6.2f\n", sstvtx_name(m), "whole", sstvtx_ms(m) / 1000.0, r.mode, r.count, r.shift, r.dx, r.e, r.e0, r.top);
		check(!strcmp(r.mode, sstvtx_name(m)) && r.count == 1, "noisy: the mode found, the picture whole");
		check(r.e0 < 16.0, "noisy: mean error under 16");
	}
	noise = 0; ppm = 0;
	// no VIS code (the receiver came in after it): the mode from the line length, the first lines missed
	printf("without the VIS code (the mode from the line length):\n");
	for (int m = 0; m < SSTVTX_NMODES; m++) {
		restart();
		result_t r = receive(m, SSTVTX_CARD, 0, 0, "");
		printf("%-11s %-7s %5.1fs  %-11s %5u %5d %3d %6.2f\n", sstvtx_name(m), "card", sstvtx_ms(m) / 1000.0, r.mode, r.count, r.shift, r.dx, r.e);
		check(!strcmp(r.mode, sstvtx_name(m)), "no VIS: the mode found");
		check(r.e < 8.0, "no VIS: mean error under 8 (lines matched)");
	}
	// a picture, then its Morse ID: the ID must not start a second picture
	printf("a picture and its Morse ID, then noise alone:\n");
	for (int m = 0; m < SSTVTX_NMODES; m++) {
		restart();
		result_t r = receive(m, SSTVTX_CARD, 1, 0, "");
		uint32_t c = sstv_count();
		morse_id();
		int started = sstv_busy();
		printf("%-11s picture %s, after the ID: %s\n", sstvtx_name(m), r.count == 1 ? "whole" : "NOT whole", started || sstv_count() != c ? "a picture STARTED" : "nothing started");
		check(!started && sstv_count() == c, "Morse ID: no second picture");
	}
	restart(); noise = 3000;
	{ uint32_t c = sstv_count(); int busy = 0; for (int i = 0; i < 60; i++) { put(0, 1.0); feed(); busy |= sstv_busy(); }
	  printf("noise alone, 60 s: %s\n", busy || sstv_count() != c ? "a picture started" : "nothing started"); }
	noise = 0;
	printf("the radio's timer schedule (whole ticks, the rest carried) against the exact times: %.1f ns at worst\n", drift * 1e9);
	check(drift < 1.0 / 84e6, "the timer schedule within a tick of the exact times");
	printf(fails ? "sstvtx_test: %d FAILED\n" : "sstvtx_test: all passed\n", fails);
	return fails ? 1 : 0;
}
