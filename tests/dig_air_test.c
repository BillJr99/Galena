// Copyright (C) 2026 Manuel - EA7JRS. SPDX-License-Identifier: GPL-3.0-or-later
// M17 and NXDN over the air, on the PC: the firmware's own transmitters (m17tx, nxdntx) make the symbols; they are shaped
// (M17: root raised cosine 0.5; NXDN: root raised cosine 0.2), frequency modulated at 48 kHz (M17 +-2.4 kHz, NXDN 4800
// +-1.05 kHz, NXDN 9600 +-2.4 kHz at the outer symbols), white noise added at a carrier-to-noise ratio in the channel,
// then the radio's way: a channel filter, an FM discriminator, 3.4 kHz audio, 8 kHz; into the firmware's receivers.
// M17: the stream frames whose Viterbi passed (voice); NXDN: the frames whose SACCH or FACCH1 passed its CRC.
// Usage: dig_air_test m17|nxdn48|nxdn96 [cn_db ...]   or   dig_air_test -c  (make test)
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <math.h>
#include "../src/m17.h"
#include "../src/nxdn.h"
#include "../src/nxdntx.h"

int voice_room(void) { return 1; }
void voice_out(const int16_t *p) { (void)p; }
void voice_idle_check(void) {}
static uint32_t tk; uint32_t board_ticks(void) { return tk; }
int codec_ready(void) { return 1; }
void codec_encode(const int16_t *pcm, uint8_t *bits) { (void)pcm; for (int i = 0; i < 49; i++) bits[i] = (uint8_t)(i & 1); }
void codec_decode(const uint8_t *bits, int16_t *pcm) { (void)bits; memset(pcm, 0, 320); }


extern uint32_t nxdn_fec_ok;
// M17: the frames as sent (their data by frame number), and what the receiver's accepted frames got wrong
static uint8_t ref[4096][16]; static uint8_t have[4096];
long m17_bits_bad, m17_frames_seen, m17_frames_wrong;
void m17_ref_from(const uint8_t *sym, int ns)	// the frames as sent: their data by frame number
{
	memset(have, 0, sizeof have);
	for (int f = 0; f + 192 <= ns; f += 192) {
		int8_t p[184]; for (int k = 0; k < 184; k++) { int d = sym[f + 8 + k]; p[k] = (int8_t)(d == 1 ? 3 : d == 0 ? 1 : d == 2 ? -1 : -3); }
		uint8_t l[6], d[16]; uint16_t fn;
		if (m17_decode_stream(p, l, &fn, d) & 1) { memcpy(ref[fn & 4095], d, 16); have[fn & 4095] = 1; }
	}
}
static uint16_t last_fn;
void m17_test_data(int r, const uint8_t *d)
{
	if (!(r & 1)) return;
	m17_frames_seen++;
	int best = 999;
	for (int k = 0; k < 4096; k++) if (have[k]) { int b = 0; for (int i = 0; i < 16; i++) b += __builtin_popcount(ref[k][i] ^ d[i]); if (b < best) best = b; }
	m17_bits_bad += best; if (best) m17_frames_wrong++;
	(void)last_fn;
}

static double gauss(void) { double u = (rand() + 1.0) / (RAND_MAX + 2.0), v = (rand() + 1.0) / (RAND_MAX + 2.0); return sqrt(-2 * log(u)) * cos(2 * M_PI * v); }
typedef struct { int n; double h[257], zr[257], zi[257]; int p; } fir_t;
static void fir_make(fir_t *f, int n, double fc, double fs)
{
	f->n = n; f->p = 0; double s = 0;
	for (int i = 0; i < n; i++) { double t = i - (n - 1) / 2.0, x = 2 * fc / fs;
		f->h[i] = (t == 0 ? x : sin(M_PI * x * t) / (M_PI * t)) * (0.54 - 0.46 * cos(2 * M_PI * i / (n - 1))); s += f->h[i]; }
	for (int i = 0; i < n; i++) f->h[i] /= s;
	memset(f->zr, 0, sizeof f->zr); memset(f->zi, 0, sizeof f->zi);
}
static void fir_run(fir_t *f, double *re, double *im)
{
	f->zr[f->p] = *re; f->zi[f->p] = im ? *im : 0;
	double a = 0, b = 0; int k = f->p;
	for (int i = 0; i < f->n; i++) { a += f->h[i] * f->zr[k]; b += f->h[i] * f->zi[k]; if (--k < 0) k = f->n - 1; }
	if (++f->p >= f->n) f->p = 0;
	*re = a; if (im) *im = b;
}
static double rrc(double t, double a)
{
	if (fabs(t) < 1e-9) return 1 - a + 4 * a / M_PI;
	if (fabs(fabs(t) - 1 / (4 * a)) < 1e-9) return a / sqrt(2) * ((1 + 2 / M_PI) * sin(M_PI / (4 * a)) + (1 - 2 / M_PI) * cos(M_PI / (4 * a)));
	return (sin(M_PI * t * (1 - a)) + 4 * a * t * cos(M_PI * t * (1 + a))) / (M_PI * t * (1 - 16 * a * a * t * t));
}

static uint8_t *sym; static int ns;
static void add_chunk(const uint8_t *c) { for (int i = 0; i < 36; i++) for (int j = 0; j < 4; j++) sym[ns++] = (c[i] >> (6 - 2 * j)) & 3; }
static int sent;		// frames sent
static void make(int mode)	// 0 M17, 1 NXDN 4800, 2 NXDN 9600: the symbols at 4800 a second
{
	ns = 0; sent = 0;
	static int16_t pcm[160];
	if (mode == 0) {
		m17tx_start("N7WAV", "@ALL", 0);
		for (int f = 0; f < 400; f++) {
			m17tx_pcm(pcm, 160); if (f == 395) m17tx_stop();
			m17tx_poll(); m17tx_poll();
			uint8_t c[36]; int r; while ((r = m17tx_chunk(c))) { add_chunk(c); if (r == 2) break; }
		}
		for (int k = 0; k < 30; k++) { m17tx_poll(); uint8_t c[36]; while (m17tx_chunk(c)) add_chunk(c); }
		sent = ns / 192;
		m17_ref_from(sym, ns);
	} else {
		nxdntx_cfg_t c = { 1234, 31672, 1, 1, (uint8_t)(mode == 2) };
		nxdntx_start(&c);
		for (int f = 0; f < 400; f++) {
			nxdntx_pcm(pcm, 160); if (f == 399) nxdntx_stop();
			for (int k = 0; k < 3; k++) nxdntx_poll();
			uint8_t ch[36]; int r; while ((r = nxdntx_chunk(ch))) { add_chunk(ch); if (r == 2) break; }
		}
		for (int k = 0; k < 40; k++) { nxdntx_poll(); uint8_t ch[36]; while (nxdntx_chunk(ch)) add_chunk(ch); }
		sent = (int)nxdntx_stats.frames;
	}
}
static long last_bits_bad;
static double run(int mode, double cn_db, int seed, int quiet)
{
	srand(seed);
	const double fs = 48000, rs = 4800, a = mode == 0 ? 0.5 : 0.2, dev = mode == 1 ? 350 : 800, bw = mode == 1 ? 3125 : 6250;
	double noise = sqrt(pow(10, -cn_db / 10) * fs / (2 * bw) / 2), ph = 0, lr = 1, li = 0;
	fir_t ch, au; fir_make(&ch, 129, bw, fs); fir_make(&au, 97, 3400, fs);
	if (mode == 0) m17_start(); else nxdn_start_rate(mode == 2);
	memset(&m17, 0, sizeof m17); nxdn_fec_ok = 0;
	int16_t out[80]; int on = 0, dec = 0, total = (int)(ns * fs / rs) + 4800;
	for (int n = 0; n < total; n++) {
		double t = n * rs / fs, f = 0; int k0 = (int)t;
		for (int k = k0 - 8; k <= k0 + 8; k++) { if (k < 0 || k >= ns) continue; int d = sym[k]; double v = d == 1 ? 3 : d == 0 ? 1 : d == 2 ? -1 : -3; f += v * rrc(t - k, a); }
		ph += 2 * M_PI * f * dev / fs;
		double re = cos(ph) + noise * gauss(), im = sin(ph) + noise * gauss();
		fir_run(&ch, &re, &im);
		double d = atan2(im * lr - re * li, re * lr + im * li) * fs / (2 * M_PI); lr = re; li = im;
		fir_run(&au, &d, 0);
		if (++dec == 6) { dec = 0; double v = d * 4; out[on++] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
			if (on == 80) { if (mode == 0) { m17_samples(out, on); tk += 840000; m17_poll(); } else { nxdn_samples(out, on); tk += 840000; nxdn_poll(); } on = 0; } }
	}
	int got = mode == 0 ? (int)m17.voice / 2 : (int)nxdn_fec_ok;	// (M17: two Codec 2 frames a stream frame)
	int want = mode == 0 ? sent - 1 : sent;		// (M17: the LSF frame isn't a stream frame)
	double pct = 100.0 * got / (want > 0 ? want : 1);
	if (!quiet) printf("  %-7s C/N %5.1f dB: %4d of %4d frames (%5.1f %%)", mode == 0 ? "M17" : mode == 1 ? "NXDN48" : "NXDN96", cn_db, got, want, pct);
	if (!quiet && mode == 0) printf("  data bits wrong %ld", m17_bits_bad);
	if (mode == 0) last_bits_bad = m17_bits_bad;
	m17_bits_bad = m17_frames_seen = m17_frames_wrong = 0;
	if (!quiet) printf("\n");
	return pct;
}
int main(int argc, char **argv)
{
	sym = malloc(400000);
	if (argc > 1 && !strcmp(argv[1], "-c")) {	// make test: what soft decision and the NXDN 9600 filter give (EA7JRS)
		int fails = 0;
		make(0); double m = run(0, 3, 103, 0); if (m < 70 || last_bits_bad > 12000) { printf("FAIL M17 at C/N 3 dB: %.1f %% (under 70 %%), %ld data bits wrong (over 12000; hard decision about 14000)\n", m, last_bits_bad); fails++; }
		make(1); double x = run(1, 6, 104, 0); if (x < 75) { printf("FAIL NXDN48 at C/N 6 dB: %.1f %% (under 75 %%)\n", x); fails++; }
		make(2); double y = run(2, 4, 102, 0); if (y < 55) { printf("FAIL NXDN96 at C/N 4 dB: %.1f %% (under 55 %%; before 28 %%)\n", y); fails++; }
		printf("%d failed\n", fails);
		return fails != 0;
	}
	int mode = argc > 1 && !strcmp(argv[1], "nxdn48") ? 1 : argc > 1 && !strcmp(argv[1], "nxdn96") ? 2 : 0;
	make(mode);
	if (argc <= 2) for (double c = 4; c <= 14; c += 2) run(mode, c, 100 + (int)c, 0);
	for (int i = 2; i < argc; i++) run(mode, atof(argv[i]), 100 + i, 0);
	return 0;
}
