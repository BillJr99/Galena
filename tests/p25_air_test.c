// Copyright (C) 2026 Manuel - EA7JRS. SPDX-License-Identifier: GPL-3.0-or-later
// P25 over the air, on the PC: LDU1 / LDU2 frames with random IMBE code words, C4FM (TIA-102.BAAA's pulse, +-600 / +-1800 Hz)
// at 48 kHz, white noise at a carrier-to-noise ratio in 12.5 kHz (and, with -f, Rayleigh fading at a Doppler in Hz),
// the radio's way: a 12.5 kHz channel filter, an FM discriminator, 8 kHz. Then the firmware's own fsk4.c and p25.c.
// For each C/N: how many code words came out right (u0-u3 as sent), wrong, or not at all, and what conceal.c plays.
// Usage: p25_air_test [-r] [-f doppler_hz] [-s seconds] [cn_db ...]   (default 4 to 16 dB; -r: raised cosine alone)
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <math.h>
#include "p25.h"
#include "p25fec.h"
#include "conceal.h"
#include "p25_bits.h"
#ifdef GATE_DROP	// the channel keeps this call from the speaker: build the same source with a strong gate
static int gate_block(void) { return 0; }
int (*voice_gate)(void) = gate_block;
#endif
const uint16_t *p25_test_lc_pos(void);	// src/p25.c (P25_AIRTEST): the decoder's own lc_pos

// what p25.c needs around it
uint32_t board_ticks(void) { return 0; }
static int vout;	// voice_out frames: the gate drop test counts them
void voice_out(const int16_t *p) { (void)p; vout++; }
int voice_room(void) { return 1; }
void voice_idle_check(void) {}
void imbe_decode(const int16_t *f, int16_t *p) { (void)f; (void)p; } void imbe_init(void) {}
uint32_t rf_rx_max(void) { return 0xFFFFFFFFu; }

static const uint16_t wmax[8] = { 4095, 4095, 4095, 4095, 2047, 2047, 2047, 127 };
#define MAXCW 200000
static int16_t sent[MAXCW][8]; static int nsent;
static int nout, ngood, nwrong, played, wplayed, at;
static int ncw_enc, ncw_all;	// 1.7 (#178): code words that came while the call was taken as encrypted
static conceal_t cc;
void p25_airtest_cw(const int16_t *v, int e0, int et)
{
	nout++; ncw_all++; if (p25_encrypted()) ncw_enc++;
	int hit = -1;
	for (int k = at; k < nsent && k < at + 3000; k++) if (!memcmp(sent[k], v, 4 * sizeof v[0])) { hit = k; break; }
	if (hit >= 0) { ngood++; at = hit + 1; } else nwrong++;
	if (conceal_imbe(&cc, (int16_t *)v, e0, et) == CONCEAL_PLAY) { played++; if (hit < 0) wplayed++; }
}

static void imbe_cw(const int16_t *u, uint8_t *cw)	// the encoder side, as p25tx.c builds it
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
static uint16_t info_air(uint16_t i) { uint16_t k = i >> 1; return (uint16_t)(2 * (k + k / 35) + (i & 1)); }
// 1.7 (GitHub #178): an LDU1 with a real link control, group voice with these service options (-1: random bits,
// as before: no link control read). 0x40 is "protected": an encrypted call, known from its first LDU1
static int lc_opts = -1;
// The transmitter (src/p25tx.c) puts the link-control codewords at these positions with put(), which is
// info_air(); the voice codewords are written first, so this call comes after them.
static void lc_put(uint8_t *a, uint8_t opts)
{
	uint8_t d[12] = { 0x00, 0x00, opts, 0x00, 0x0F, 0xA0, 0x12, 0x34, 0x56 }, hex[24];	// TG 4000 from 0x123456
	for (int i = 0; i < 12; i++) { uint8_t v = 0; for (int b = 0; b < 6; b++) { int bit = 6 * i + b; v = (uint8_t)(v << 1 | ((d[bit >> 3] >> (7 - (bit & 7))) & 1)); } hex[i] = v; }
	fec_rs(hex, 24, 12);
	const uint16_t *lcp = p25_test_lc_pos();
	for (int w = 0; w < 24; w++) {
		uint16_t v = fec_ham10(hex[w]);
		for (int b = 0; b < 10; b++) a[lcp[10 * w + b]] = (uint8_t)((v >> (9 - b)) & 1);	// the decoder's own lc_pos
	}
}
static void ldu(int duid, int8_t *sym)		// 864 symbols
{
	static const int8_t fs[24] = { 3,3,3,3,3,-3,3,3,-3,-3,3,3,-3,-3,-3,-3,3,-3,3,-3,-3,-3,-3,-3 };
	uint8_t a[1728];
	for (int i = 0; i < 1728; i++) a[i] = (uint8_t)(rand() & 1);
	uint64_t nid = fec_nid(0x293, (uint8_t)duid);
	for (int i = 0; i < 64; i++) a[info_air((uint16_t)(48 + i))] = (uint8_t)((nid >> (63 - i)) & 1);
	if (duid == 0x5 && lc_opts >= 0) lc_put(a, (uint8_t)lc_opts);
	for (int v = 0; v < 9; v++) {
		int16_t u[8]; uint8_t cw[144];
		for (int k = 0; k < 8; k++) u[k] = (int16_t)(rand() % (wmax[k] + 1));
		if (nsent < MAXCW) memcpy(sent[nsent++], u, sizeof u);
		imbe_cw(u, cw);
		for (int i = 0; i < 144; i++) a[voice_codeword_bits[v][i]] = cw[i];
	}
	if (duid == 0x5 && lc_opts >= 0) lc_put(a, (uint8_t)lc_opts);
	for (int k = 0; k < 864; k++) {
		int d = a[2 * k] << 1 | a[2 * k + 1];
		sym[k] = (int8_t)(d == 1 ? 3 : d == 0 ? 1 : d == 2 ? -1 : -3);
	}
	for (int k = 0; k < 24; k++) sym[k] = fs[k];
}

static double gauss(void) { double u = (rand() + 1.0) / (RAND_MAX + 2.0), v = (rand() + 1.0) / (RAND_MAX + 2.0); return sqrt(-2 * log(u)) * cos(2 * M_PI * v); }
// a windowed-sinc low-pass FIR
typedef struct { int n; double h[257]; double zr[257], zi[257]; int p; } fir_t;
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
// the raised-cosine pulse (alpha 0.2) at 10 samples a symbol, 8 symbols long
static double rc(double t) { double a = 0.2; if (fabs(t) < 1e-9) return 1; double d = 1 - 4 * a * a * t * t;
	if (fabs(d) < 1e-9) return M_PI / 4 * sin(M_PI * t) / (M_PI * t); return sin(M_PI * t) / (M_PI * t) * cos(M_PI * a * t) / d; }

// EA7JRS: the C4FM transmitter as TIA-102.BAAA has it: the raised cosine (alpha 0.2) times the shaping filter
// P(f) = (pi f / 4800) / sin(pi f / 4800), so that the receiver's integrate-and-dump over a symbol gives the raised
// cosine back. The pulse at 10 samples a symbol, +-4 symbols, scaled so its one-symbol average at the centre is 1.
// (-r: the raised cosine alone, as before)
static double c4fm[81]; static int plain_rc;
static void c4fm_make(void)
{
	for (int k = 0; k <= 80; k++) {
		double t = (k - 40) / 10.0 / 4800.0, h = 0, df = 0.5;
		for (double f = df / 2; f < 2880; f += df) {
			double H = f < 1920 ? 1 : 0.5 * (1 + cos(M_PI * (f - 1920) / 960)), x = M_PI * f / 4800;
			h += H * x / sin(x) * cos(2 * M_PI * f * t) * df;
		}
		c4fm[k] = h;
	}
	double a = 0; for (int k = 35; k <= 45; k++) a += (k == 35 || k == 45 ? 0.5 : 1) * c4fm[k]; a /= 10;
	for (int k = 0; k <= 80; k++) c4fm[k] /= a;
}
static double pulse(double t)	// t in symbols from the centre
{
	if (plain_rc) return rc(t);
	double x = t * 10 + 40; int i = (int)floor(x); if (i < 0 || i >= 80) return 0;
	return c4fm[i] + (x - i) * (c4fm[i + 1] - c4fm[i]);
}

static double r_play, r_right; static int r_wrongplay, r_sent;
static void run(double cn_db, double doppler, int seconds, int seed)
{
	srand(seed);
	nsent = nout = ngood = nwrong = played = wplayed = at = 0; conceal_reset(&cc); vout = 0;
	memset(&p25, 0, sizeof p25);
	p25_start();
	const double fs = 48000, sps = 10;
	int nldu = seconds * 1000 / 180;
	static int8_t sym[864];
	double ph = 0, noise = sqrt(pow(10, -cn_db / 10) * fs / 12500.0 / 2);	// per component, carrier power 1, noise in 12.5 kHz
	fir_t ch, au; fir_make(&ch, 129, 6250, fs); fir_make(&au, 97, 3400, fs);
	double lr = 1, li = 0;			// the last channel-filtered sample, for the discriminator
	// Rayleigh fading: a sum of 8 sinusoids at the Doppler (Jakes)
	double fa[8], fp[8], fq[8];
	for (int k = 0; k < 8; k++) { fa[k] = 2 * M_PI * doppler * cos(2 * M_PI * (k + 0.5) / 32); fp[k] = 2 * M_PI * rand() / RAND_MAX; fq[k] = 2 * M_PI * rand() / RAND_MAX; }
	static double hist[8]; int hn = 0;	// the last 8 symbols' deviation, for the pulse shaping
	int16_t out[64]; int on = 0; long t = 0; int dec = 0;
	for (int l = 0; l < nldu; l++) {
		ldu(l & 1 ? 0xA : 0x5, sym);
		for (int k = 0; k < 864; k++) {
			for (int j = 0; j < 7; j++) hist[j] = hist[j + 1];
			hist[7] = sym[k] * 600.0; hn++;
			for (int s = 0; s < sps; s++, t++) {
				double f = 0;
				for (int j = 0; j < 8; j++) f += hist[j] * pulse((s / sps) + (3.5 - j));	// centred four symbols back
				ph += 2 * M_PI * f / fs;
				double re = cos(ph), im = sin(ph);
				if (doppler > 0) {
					double gr = 0, gi = 0, tt = t / fs;
					for (int q = 0; q < 8; q++) { gr += cos(fa[q] * tt + fp[q]); gi += sin(fa[q] * tt + fq[q]); }
					gr /= 2; gi /= 2;		// mean power 1
					double r2 = re * gr - im * gi; im = re * gi + im * gr; re = r2;
				}
				re += noise * gauss(); im += noise * gauss();
				fir_run(&ch, &re, &im);
				double d = atan2(im * lr - re * li, re * lr + im * li) * fs / (2 * M_PI);	// Hz
				lr = re; li = im;
				fir_run(&au, &d, 0);
				if (++dec == 6) {			// 8 kHz
					dec = 0;
					double v = d * 4;			// 1800 Hz -> 7200
					out[on++] = (int16_t)(v > 32767 ? 32767 : v < -32768 ? -32768 : v);
					if (on == 64) { p25_samples(out, on); on = 0; }
				}
			}
		}
	}
	for (int k = 0; k < 200; k++) p25_poll();	// the guard is in p25_poll, which the sweep does not otherwise call
	printf("  C/N %5.1f dB%s: %6d sent, %6d right (%5.1f %%), %5d wrong, %5d lost; played %5.1f %% (%d wrong)\n",
	       cn_db, doppler > 0 ? " fading" : "", nsent, ngood, 100.0 * ngood / nsent, nwrong, nsent - nout,
	       100.0 * played / nsent, wplayed);
	r_play = 100.0 * played / nsent; r_right = 100.0 * ngood / nsent; r_wrongplay = wplayed; r_sent = nsent;
}
static int fails;
#define CHECK(c, ...) do { if (c) printf("ok   "); else { printf("FAIL "); fails++; } printf(__VA_ARGS__); printf("\n"); } while (0)

int main(int argc, char **argv)
{
	double dop = 0; int secs = 20, n = 0; double cn[32];
	for (int i = 1; i < argc; i++) {
		if (!strcmp(argv[i], "-f") && i + 1 < argc) dop = atof(argv[++i]);
		else if (!strcmp(argv[i], "-s") && i + 1 < argc) secs = atoi(argv[++i]);
		else if (!strcmp(argv[i], "-r")) plain_rc = 1;
		else if (n < 32) cn[n++] = atof(argv[i]);
	}
	fec_init(); c4fm_make();
	if (argc > 1 && !strcmp(argv[1], "-c")) {	// make test: what the soft decoding, the table and the flywheel give (EA7JRS)
		run(30, 0, 20, 1); CHECK(r_play > 98 && !r_wrongplay, "a clean signal: every frame after the first plays");
#ifdef GATE_DROP
		CHECK(vout == 0, "a gated call plays nothing");
#else
		CHECK(vout > 0, "the call's voice plays");
#endif
		run(9, 0, 60, 2); CHECK(r_play > 93 && r_wrongplay * 100 <= r_sent, "C/N 9 dB: over 93 %% plays (79 %% by hard decision), under 1 %% of it wrong");
		run(8, 0, 60, 3); CHECK(r_play > 80 && r_wrongplay * 100 <= r_sent, "C/N 8 dB: over 80 %% plays (57 %% by hard decision), under 1 %% of it wrong");
		run(7, 0, 60, 5); CHECK(r_play > 85 && r_wrongplay * 100 <= r_sent, "C/N 7 dB: over 85 %% plays (70 %% sampling the symbol centre), under 1 %% of it wrong");
		run(12, 10, 60, 4); CHECK(r_play > 75 && r_wrongplay * 100 <= r_sent, "fading at 10 Hz, C/N 12 dB: over 75 %% plays, under 1 %% of it wrong");
		// 1.7 (GitHub #178): the link control's "protected" bit: every code word of the call is muted, the first LDU1's
		// own included; a clear one plays. Red first: p25_encrypted() and p25.prot do not exist yet.
		lc_opts = 0x40; ncw_enc = ncw_all = 0; run(30, 0, 20, 6);
		printf("DBG lc_ok=%u lc_bad=%u ncw_all=%d prot=%d frames=%u ldus=%u\n", p25.lc_ok, p25.lc_bad, ncw_all, p25.prot, p25.frames, p25.ldus);
		CHECK(ncw_all > 150 && ncw_enc == ncw_all && p25.prot, "an encrypted call by its link control: %d of %d code words muted, from the first", ncw_enc, ncw_all);
		lc_opts = 0x00; ncw_enc = ncw_all = 0; run(30, 0, 20, 7);
		CHECK(ncw_all > 150 && ncw_enc == 0 && !p25.prot && p25.lc_ok > 5, "a clear call with its link control: none muted (%d of %d)", ncw_enc, ncw_all);
		lc_opts = -1;
		printf("%d failed\n", fails);
		return fails != 0;
	}
	if (!n) for (double c = 4; c <= 16; c += 2) cn[n++] = c;
	for (int i = 0; i < n; i++) run(cn[i], dop, secs, 1234 + i);
	return 0;
}
