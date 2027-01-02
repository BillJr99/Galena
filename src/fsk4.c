// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: 4FSK from the discriminator tap, integer arithmetic only (the CK803S has no floating point, and the
// hunt runs at every sample). The 8 kHz samples go to 24 kHz through a windowed-sinc interpolator (the 4FSK audio is
// under 3 kHz, so this rebuilds it; straight lines between samples smeared neighbouring symbols together), so a symbol
// is a whole number of samples. Hunting: the frame sync correlated at every sample (either polarity), the peak refined
// to 1/256 sample. The sync gives the level and the DC offset (least squares, so a sync with more highs than lows
// doesn't shift the slicer). The frame is sliced at the spacing between its sync and the next one, which is looked
// for a symbol either side of where it should be.
#include "fsk4.h"
#include "mini.h"

#define RING 8192			// 24 kHz samples: 340 ms
static int16_t up[RING];
static uint32_t wr;			// samples written, free running
static const fsk4_cfg_t *c;
int fsk4_pol;			// 1.1.2 diag: the last sync's polarity (+1 / -1)
static int16_t hist[8];			// the last 8 input samples (8 kHz) for the interpolator
static int state;			// 0 hunting, 1 in a frame
static int idle;			// 1.8 (#213): the channel is empty: no hunt (a frame being read still finishes)
static uint32_t sync_at; static int32_t sync_fr;	// the sync's last symbol centre: sample and 1/256 fraction
static int misses, slot;		// (EA7JRS: slot: the frame within the sync period, sync_every)
static int cur_len, head_done;		// this frame's length (symbols), its head handed over
static int start_ok;			// this frame began with a sync really found (not counted on through a miss)
static int8_t lock_pol;			// EA7JRS: the polarity of the last sync really found
static int8_t syms[1024];
// EA7JRS: how sure each symbol is, for decoders that use it (P25): high nibble the sign bit (the symbol's distance
// from the centre), low nibble the size bit (its distance from the +-2 level), 0..15 with 5 = a clean symbol's
static uint8_t rel[1024];
const uint8_t *fsk4_rel_of(const int8_t *s) { return rel + (s - syms); }
static int8_t decide(int32_t v, int32_t g, uint8_t *r)
{
	int32_t a = v < 0 ? -v : v, m = a - 2 * g; if (m < 0) m = -m;
	int32_t rs = a * 5 / g, rm = m * 5 / g;
	if (a > 4 * g) rs = rm = 2;		// past the outer level by a level: a discriminator click, not a sure symbol
	*r = (uint8_t)((rs > 15 ? 15 : rs) << 4 | (rm > 15 ? 15 : rm));
	return (int8_t)(v > 2 * g ? 3 : v > 0 ? 1 : v > -2 * g ? -1 : -3);
}
static int32_t s1, s2;			// the sync's sum and sum of squares
uint32_t fsk4_syncs, fsk4_lost;
int fsk4_next_ok;			// the frame being handed over was followed by a sync exactly where its length says (EA7JRS: 2 a weak one, sync_every)

// 3x interpolator: 8 taps per phase, sinc at 4 kHz, Hann window, each phase's taps summing to 1 (Q14)
static const int16_t ph[3][8] = {	// phase p: the point p/3 of a sample after hist[3]
	{      0,      0,      0,  16384,      0,      0,      0,      0 },
	{   -213,    911,  -2705,  13365,   6414,  -1891,    604,   -101 },
	{   -101,    604,  -1891,   6414,  13365,  -2705,    911,   -213 },
};

int (*fsk4_pre)(const int8_t *sym, int n);
int fsk4_pre_syms;
void fsk4_start(const fsk4_cfg_t *cfg)
{
	c = cfg; idle = 0; state = 0; misses = 0; wr = 0; cur_len = cfg->frame_syms; head_done = 0; lock_pol = 0;	// (1.6: no mode's polarity carried into the next)
	fsk4_pre = 0; fsk4_pre_syms = 0;	// (EA7JRS: the mode sets its own after this)
	memset(hist, 0, sizeof hist);
	s1 = s2 = 0;
	for (int k = 0; k < c->nsync; k++) { s1 += c->sync[k]; s2 += c->sync[k] * c->sync[k]; }
}
int fsk4_locked(void) { return state; }
void fsk4_idle(int on) { idle = on; }
void fsk4_resync(void) { state = 0; }	// a shorter frame came: hunt for the next sync

static inline int32_t at(uint32_t i) { return up[i & (RING - 1)]; }
static int32_t at_fr(uint32_t i, int32_t f) { return (at(i) * (256 - f) + at(i + 1) * f) >> 8; }

// NXDN's receive filter: root raised cosine (0.2) for 10 samples a symbol, +-3 symbols, half of the symmetric taps,
// summing to 1 (Q12). Applied only where a symbol is decided (2400 times a second); P25's C4FM audio is already
// raised-cosine shaped and is sampled as it is.
static const int16_t rrc10[31] = { 418, 410, 388, 351, 304, 249, 189, 129, 72, 21, -21, -53, -73, -83, -82, -73,
	-58, -39, -18, 1, 18, 31, 39, 42, 40, 34, 25, 14, 3, -7, -15 };
// M17's: root raised cosine (0.5) for 5 samples a symbol (4800/s), +-4 symbols, the transmitter's match
static const int16_t rrc5[21] = { 931, 845, 617, 328, 72, -87, -132, -95, -28, 22, 35, 19, -4, -16, -11, 2, 13, 12, 4, -5, -8 };
// EA7JRS: NXDN at 9600 bit/s: its root raised cosine (0.2) at 5 samples a symbol, +-4 symbols (it was sampled as it was,
// with no filter: the noise above the symbol rate came through)
static const int16_t rrc5b[21] = { 873, 809, 634, 395, 151, -43, -153, -172, -121, -38, 39, 82, 83, 51, 6, -31, -48, -41, -19, 6, 23 };
// EA7JRS: P25's C4FM receiver (TIA-102.BAAA): integrate and dump over the symbol. The transmitter's shaping filter
// (raised cosine times x / sin x) is made for it: the average over a symbol gives the raised cosine back, free of
// the neighbours, and it takes out the discriminator's noise above the symbol rate. Each sample is first held within
// +-4 levels of the frame's sync (an outer symbol is at 3): the discriminator's clicks near threshold, which a mean
// would spread over the symbol. On the PC (tests/p25_air_test.c) voice played at C/N 6 dB goes 38 % -> 74 %, at
// 7 dB 70 % -> 92 %, at 8 dB 90 % -> 97 %.
static int32_t clip_lo, clip_hi;	// the click limits while a frame is sliced (equal: none)
static int32_t dump(uint32_t p, int32_t f)
{
	int32_t a = 0;
	for (int t = -2; t <= 2; t++) {
		int32_t v = at_fr(p + (uint32_t)t, f);
		if (clip_hi > clip_lo) v = v > clip_hi ? clip_hi : v < clip_lo ? clip_lo : v;
		a += v;
	}
	return a * 205 >> 10;		// / 5
}
static int32_t val(uint32_t p, int32_t f)	// the value a symbol is decided on, at sample p + f/256
{
	if (c->idump) return dump(p, f);
	if (c->rrc5) {				// 1: M17's (0.5); 2: NXDN 9600's (0.2)
		const int16_t *h = c->rrc5 == 2 ? rrc5b : rrc5;
		int32_t acc = h[0] * at_fr(p, f);
		for (int t = 1; t <= 20; t++) acc += h[t] * (at_fr(p + (uint32_t)t, f) + at_fr(p - (uint32_t)t, f));
		return acc >> 12;
	}
	if (c->sps < 10) return at_fr(p, f);
	int32_t acc = rrc10[0] * at_fr(p, f);
	for (int t = 1; t <= 30; t++) acc += rrc10[t] * (at_fr(p + (uint32_t)t, f) + at_fr(p - (uint32_t)t, f));
	return acc >> 12;
}

// Correlation of the sync whose last symbol is at index i (DC taken off); e16: the energy / 16
static int32_t corr(uint32_t i, uint32_t *e16)
{
	const int sps = c->sps, n = c->nsync;
	uint32_t i0 = i - (uint32_t)((n - 1) * sps);
	int32_t sum = 0;
	for (int k = 0; k < n; k++) sum += at(i0 + (uint32_t)(k * sps));
	int32_t m = sum / n, cc = 0;
	uint32_t e = 0;
	for (int k = 0; k < n; k++) {
		int32_t v = at(i0 + (uint32_t)(k * sps)) - m;
		cc += v * c->sync[k];
		e += (uint32_t)(v * v) >> 4;
	}
	*e16 = e;
	return cc;
}
static int good(int32_t cc, uint32_t e16)	// normalized correlation squared > 0.72 (cc^2 > 0.72 e s2)
{
	if (!e16) return 0;
	return (int64_t)cc * cc * 25 > (int64_t)e16 * 16 * 18 * s2;
}
static int good_lock(int32_t cc, uint32_t e16)	// EA7JRS: where the sync must be: normalized correlation squared > 0.45
{
	if (!e16) return 0;
	return (int64_t)cc * cc * 20 > (int64_t)e16 * 16 * 9 * s2;
}
static int32_t refine(int32_t a, int32_t b, int32_t m)	// the parabola's peak through (-1 a, 0 m, +1 b), in 1/256
{
	int32_t d = a - 2 * m + b;
	if (d >= 0) return 0;
	int32_t f = (int32_t)(((int64_t)(a - b) * 128) / d);
	return f < -128 ? -128 : f > 128 ? 128 : f;
}

// level and DC from the sync symbols: y = dc + g s (least squares)
static void level(uint32_t base, int32_t bf, int32_t *dc_out, int32_t *g_out, int *pol_out)
{
	const int n = c->nsync, sps = c->sps;
	int32_t y = 0; int64_t ys = 0;
	for (int k = 0; k < n; k++) {
		int32_t v = val(base + (uint32_t)(k * sps), bf);
		y += v; ys += (int64_t)v * c->sync[k];
	}
	int64_t den = (int64_t)n * s2 - (int64_t)s1 * s1;
	int32_t g = (int32_t)(((int64_t)n * ys - (int64_t)s1 * y) / den);
	if (!g) g = 1;
	*dc_out = (int32_t)(((int64_t)y - (int64_t)g * s1) / n);
	*pol_out = g < 0 ? -1 : 1;
	*g_out = g < 0 ? -g : g;
}

// EA7JRS: the symbols before the sync just found (fsk4_pre), at a symbol's spacing back from its first symbol
static void pre_slice(void)
{
	const int n = c->nsync, sps = c->sps, m = fsk4_pre_syms > (int)sizeof syms ? (int)sizeof syms : fsk4_pre_syms;
	uint32_t base = sync_at - (uint32_t)((n - 1) * sps);
	if (wr - (base - (uint32_t)(m * sps)) >= RING - 64) return;	// (not all of it in the ring yet)
	int32_t dc, g; int pol;
	level(base, sync_fr, &dc, &g, &pol);
	for (int j = 0; j < m; j++) {
		uint32_t p = base - (uint32_t)((m - j) * sps);
		syms[j] = decide((val(p, sync_fr) - dc) * pol, g, &rel[j]);
	}
	if (fsk4_pre(syms, m)) state = 0;	// (not a sync: hunt on)
}
// 1.7 (dPMR): the frame being handed over, kept while the mode's callback has it, for fsk4_span
static uint32_t fb_base; static int32_t fb_bf, fb_dc, fb_g, fb_pol; static int fb_in;
static void slice(uint32_t nx, int32_t nf)	// the frame between this sync and the next one, spaced to fit them
{
	const int n = c->nsync, sps = c->sps, fsyms = cur_len;
	// positions in 1/256 sample, relative to the first sync symbol of this frame
	int32_t span = (int32_t)(nx - sync_at) * 256 + (nf - sync_fr);	// fsyms symbols
	uint32_t base = sync_at - (uint32_t)((n - 1) * sps);
	int32_t bf = sync_fr;
	int32_t dc, g; int pol;
	static int32_t k_dc, k_g; static int k_pol;
	if (start_ok || !k_g) { level(base, bf, &dc, &g, &pol); k_dc = dc; k_g = g; k_pol = pol; fsk4_pol = pol; }
	else { dc = k_dc; g = k_g; pol = k_pol; }	// no sync where this frame starts: the levels of the last one that had it
	clip_lo = dc - 4 * g; clip_hi = dc + 4 * g;		// (EA7JRS: P25's click limits; only dump() uses them)
	for (int j = 0; j < fsyms && j < (int)sizeof syms; j++) {
		int64_t off = (int64_t)span * j / fsyms + bf;
		uint32_t p = base + (uint32_t)(off >> 8);
		int32_t f = (int32_t)(off & 255);
		int32_t v = (val(p, f) - dc) * pol;
		syms[j] = decide(v, g, &rel[j]);
	}
	clip_lo = clip_hi = 0;
	fb_base = base; fb_bf = bf; fb_dc = dc; fb_g = g; fb_pol = pol; fb_in = 1;
	c->frame(syms, fsyms);
	fb_in = 0;
}
// 1.7 (dPMR): n symbols from `from` symbols after the first sync symbol of the frame being handed over (negative:
// before it), at the nominal spacing; only from inside the frame or head callback (0 elsewhere). Given a sync of the
// caller's (ns symbols, where the span starts) they are timed on it, by its correlation on the filtered values to a
// 256th of a sample, and levelled on it; else at the frame's own timing and levels. The hunt and the search for the
// next sync go by the bare samples, which a weak signal puts a few samples off: with 1 % of the symbols wrong, one
// frame in ten came out with a fifth of them wrong. dPMR's header comes before the first superframe's sync, which is
// all the hunt looks for
int fsk4_span(int8_t *out, int from, int n, const int8_t *sync, int ns)
{
	const int sps = c ? c->sps : 0, w = sps > 16 ? 16 : sps;
	if (!fb_in || from * sps < -(RING / 2) || ns > 24) return 0;
	int32_t at = fb_bf + from * sps * 256;		// (the first symbol's place: 1/256 samples after fb_base)
	int32_t dc = fb_dc, g = fb_g;
	if (sync && ns > 1 && ns <= n) {
		int32_t cm[33], best = 0; int ob = 0;
		for (int o = -w; o <= w; o++) {
			int32_t cc = 0;
			for (int k = 0; k < ns; k++) { int32_t off = at + (k * sps + o) * 256; cc += val(fb_base + (uint32_t)(off >> 8), off & 255) * sync[k]; }
			cm[o + w] = cc * fb_pol;
			if (cm[o + w] > best) { best = cm[o + w]; ob = o; }
		}
		if (best > 0) {
			at += ob * 256 + (ob > -w && ob < w ? refine(cm[ob + w - 1], cm[ob + w + 1], best) : 0);
			int32_t y = 0, s1 = 0, s2 = 0; int64_t ys = 0;	// the levels: least squares on the sync, as level()
			for (int k = 0; k < ns; k++) {
				int32_t off = at + k * sps * 256, v = val(fb_base + (uint32_t)(off >> 8), off & 255);
				y += v; ys += (int64_t)v * sync[k]; s1 += sync[k]; s2 += sync[k] * sync[k];
			}
			int64_t den = (int64_t)ns * s2 - (int64_t)s1 * s1;
			int32_t gs = den ? (int32_t)(((int64_t)ns * ys - (int64_t)s1 * y) / den) : 0;
			if (gs * fb_pol > 0) { g = gs * fb_pol; dc = (int32_t)(((int64_t)y - (int64_t)gs * s1) / ns); }
		}
	}
	for (int j = 0; j < n; j++) {
		int32_t off = at + j * sps * 256; uint8_t r;
		out[j] = decide((val(fb_base + (uint32_t)(off >> 8), off & 255) - dc) * fb_pol, g, &r);
	}
	return n;
}

static void level(uint32_t base, int32_t bf, int32_t *dc_out, int32_t *g_out, int *pol_out);
static void hunt(uint32_t i)	// the hunt at sample i (1.7: out of sample(), as it was there): a sync ending a sample before?
{
	uint32_t e;
	int32_t cc = corr(i - 1, &e);			// a sample behind: the peak test sees both sides
	if (!good(cc, e)) return;
	uint32_t e1;
	int32_t a = corr(i - 2, &e1), b = corr(i, &e1);
	int32_t ac = cc < 0 ? -cc : cc, aa = a < 0 ? -a : a, ab = b < 0 ? -b : b;
	if (ac < aa || ac < ab) return;		// not the peak yet
	int32_t f = refine(aa, ab, ac);
	sync_at = i - 1; sync_fr = 0;
	if (f < 0) { sync_at--; f += 256; }
	sync_fr = f;
	state = 1; misses = 0; slot = 0; fsk4_syncs++; start_ok = 1;
	lock_pol = (int8_t)(cc < 0 ? -1 : 1);	// 1.6: the polarity of the sync just found. D-STAR's checks go by it
	// (its frames between syncs clear start_ok, so it was never set there): they used another mode's polarity, or
	// +1 for a signal that arrives the other way up, never found the second sync and played no voice
	cur_len = c->frame_syms; head_done = 0;
	if (fsk4_pre && fsk4_pre_syms) pre_slice();	// (EA7JRS)
}
// 1.7 (dPMR): the head said the sync it was given was data that looked like one. The hunt goes over the samples that
// came in meanwhile, from a symbol after it: the real sync can be among them (dPMR's header ends right before it)
static void rescan(void)
{
	uint32_t last = wr - 1;				// (the newest sample)
	for (uint32_t j = sync_at + (uint32_t)c->sps; state == 0 && (int32_t)(last - j) >= 0; j++) hunt(j);
}
static void head_slice(void)	// the frame's first head_syms symbols at the nominal spacing, to the head callback
{
	const int n = c->nsync, sps = c->sps;
	uint32_t base = sync_at - (uint32_t)((n - 1) * sps);
	int32_t dc, g; int pol;
	level(base, sync_fr, &dc, &g, &pol);
	for (int j = 0; j < c->head_syms && j < (int)sizeof syms; j++) {
		int32_t v = (val(base + (uint32_t)(j * sps), sync_fr) - dc) * pol;
		syms[j] = decide(v, g, &rel[j]);
	}
	head_done = 1;
	fb_base = base; fb_bf = sync_fr; fb_dc = dc; fb_g = g; fb_pol = pol; fb_in = 1;	// (1.7: fsk4_span here too)
	int len = c->head(syms, c->head_syms);
	fb_in = 0;
	if (len < 0) { state = 0; rescan(); return; }	// 1.7 (dPMR): no sync after all: hunt again from just after it
	if (len <= 0) { state = 0; return; }		// used up: hunt for the next sync
	cur_len = len;
}

static void sample(int16_t v)
{
	up[wr & (RING - 1)] = v;
	uint32_t i = wr++;
	if (!c || i < (uint32_t)(c->nsync * c->sps + 4)) return;
	const int sps = c->sps;
	if (state == 0) { if (!idle) hunt(i); return; }
	// in a frame: its head first (if the mode sizes frames), then, once the next sync's window is in, find it and
	// slice the frame
	if (c->head && !head_done) {
		if (i < sync_at + (uint32_t)((c->head_syms - c->nsync) * sps + sps + 1)) return;
		head_slice();
		if (state == 0) return;
	}
	uint32_t want = sync_at + (uint32_t)(cur_len * sps);	// the next sync's last symbol
	if (i < want + (uint32_t)sps + 1) return;
	int32_t best = 0, bc = 0, bl = 0, br = 0; int d_best = 0, ok = 0;
	int every = c->sync_every > 1 ? c->sync_every : 1;	// (EA7JRS)
	slot = (slot + 1) % every;
	if (slot) {				// EA7JRS: no sync here (D-STAR's chunks between): the frame where it falls
		fsk4_next_ok = 0;
		slice(want, sync_fr);
		start_ok = 0;
		sync_at = want;
		cur_len = c->frame_syms; head_done = 0;
		return;
	}
	int32_t pol = 0;
	// EA7JRS: the sync's polarity, from where this frame began when that was a sync really found; else the last one
	// found (D-STAR has a sync every third frame: where the frames between begin is data, and its sign is anybody's,
	// so the sync was missed now and then, by what was being said or sent, and the superframe lost with the lock)
	if (start_ok) { uint32_t e; pol = corr(sync_at + (sync_fr >= 128), &e) < 0 ? -1 : 1; lock_pol = (int8_t)pol; }
	else pol = lock_pol ? lock_pol : 1;
	for (int d = -sps; d <= sps; d++) {		// a symbol either side: the sender's clock can be off
		uint32_t e;
		int32_t cc = corr(want + (uint32_t)d, &e) * pol;
		if (cc > best) { best = cc; d_best = d; ok = good(cc, e) ? 1 : every > 1 && good_lock(cc, e) ? 2 : 0; }
	}
	uint32_t nx = want; int32_t nf = sync_fr;
	if (ok) {
		uint32_t e;
		bc = best; bl = corr(want + (uint32_t)(d_best - 1), &e) * pol; br = corr(want + (uint32_t)(d_best + 1), &e) * pol;
		int32_t f = refine(bl, br, bc);
		nx = want + (uint32_t)d_best; nf = f;
		if (f < 0) { nx--; nf = f + 256; }
	}
	fsk4_next_ok = ok;
	slice(nx, nf);
	start_ok = ok;
	sync_at = nx; sync_fr = nf;
	cur_len = c->frame_syms; head_done = 0;
	if (ok) misses = 0;
	else if (++misses >= (every > 1 ? 4 : 3)) { state = 0; fsk4_lost++; }	// (EA7JRS: D-STAR: four superframes, 1.7 s)
}

void fsk4_samples(const int16_t *x, int n)
{
	for (int k = 0; k < n; k++) {
		for (int j = 0; j < 7; j++) hist[j] = hist[j + 1];
		hist[7] = (int16_t)(x[k] >> 1);			// half scale: headroom for the interpolator's overshoot
		// the output lags the input by 4 to 5 samples; phase 0 is hist[3] itself
		for (int p = 0; p < 3; p++) {
			int32_t acc = 0;
			for (int t = 0; t < 8; t++) acc += hist[t] * ph[p][t];
			acc >>= 14;
			sample((int16_t)(acc > 32767 ? 32767 : acc < -32768 ? -32768 : acc));
		}
	}
}
