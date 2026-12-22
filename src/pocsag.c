// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: POCSAG 512, 1200 and 2400 baud. Fork: the decoder of the RT-950 port (md_pocsag.c of Portsdown 4,
// after HTMOD's Pocsag.java) in integers. The radio feeds it the flat discriminator audio (radio.c, tap 10): the
// speaker audio it had before has the chip's 300 Hz high pass, which takes most of a 512 baud signal away.
// Each speed: a short moving average, a threshold that follows the peaks (with hysteresis), a bit clock pulled by
// the edges, the sum over the whole bit; sync with one wrong bit (two between batches), BCH(31,21) with up to two
// bits corrected; numeric or text chosen by the content, as multimon-ng's auto mode does.
#include "pocsag.h"
// EA7JRS: the MESSAGES inbox (inbox.c), weak: host tests link without it
#include "inbox.h"
extern void inbox_add(int type, const char *from, const char *text) __attribute__((weak));
#include "ui.h"
#include "mini.h"

#define SYNC 0x7CD215D8u
#define IDLE 0x7A89C197u
#define GEN  0x769u			// x^10+x^9+x^8+x^6+x^5+x^3+1
#define PMAX 20				// message words kept: 52 characters of text
page_t pages[NPAGERMSG];
int npages;
uint32_t pocsag_syncs;
static int changed;
int pocsag_new(void) { int c = changed; changed = 0; return c; }

static int pc32(uint32_t v) { int n = 0; while (v) { v &= v - 1; n++; } return n; }

// ---- BCH(31,21): the syndrome of each one-bit error; two errors are the pair whose syndromes add up ----
static uint32_t rem31(uint32_t v) { for (int i = 30; i >= 10; i--) if (v >> i & 1) v ^= GEN << (i - 10); return v; }
uint32_t pocsag_syn(uint32_t w) { return rem31(w >> 1); }	// FLEX (flex.c) uses the same code
int pocsag_bch_ok(uint32_t w) { return !rem31(w >> 1) && !(pc32(w) & 1); }	// code word and even parity
static uint16_t syn1[31];
static int bch_fix(uint32_t cw, uint32_t *out)	// the bits corrected (0 to 2), or -1
{
	uint32_t c = cw >> 1, s = rem31(c), m = 0;
	if (s) {
		if (!syn1[0]) for (int i = 0; i < 31; i++) syn1[i] = (uint16_t)rem31(1u << i);
		for (int i = 0; i < 31 && !m; i++) if (syn1[i] == s) m = 1u << i;
		for (int i = 0; i < 31 && !m; i++) for (int j = i + 1; j < 31; j++) if ((uint32_t)(syn1[i] ^ syn1[j]) == s) { m = 1u << i | 1u << j; break; }
		if (!m) return -1;
	}
	c ^= m;
	uint32_t par = (uint32_t)pc32(c) & 1;
	int e = pc32(m) + (par != (cw & 1));
	if (e > 2) return -1;
	*out = c << 1 | par;
	return e;
}

// ---- one decoder per speed ----
typedef struct {
	uint32_t step, ph;		// the bit clock: a turn (2^32) per bit
	uint8_t ma_sh, decay, ri, state, synced, inv, building, bits, idx, bad_batch, np, bad;
	int32_t ring[4], ma_sum, peak, integ;
	uint32_t sr, ric; uint8_t func;
	uint16_t baud;
	uint32_t pay[PMAX];
} dec_t;
static dec_t dec[3] = {		// step: baud / 8000 of a turn per sample; the average over a quarter bit; peaks kept ~32 bits
	{ .step = 274877907u,  .ma_sh = 2, .decay = 9, .baud = 512 },
	{ .step = 644245094u,  .ma_sh = 1, .decay = 8, .baud = 1200 },
	{ .step = 1288490189u, .ma_sh = 0, .decay = 7, .baud = 2400 },
};
int pocsag_busy(void) { return dec[0].synced || dec[1].synced || dec[2].synced; }

uint8_t pager_mode;
uint32_t pager_pfx; uint8_t pager_pfxn;
int pager_match(uint32_t ric)	// the capcode starts with the typed digits (as 7 digits: 1503691, 0911234)
{
	if (!pager_pfxn) return 1;
	if (ric > 9999999u) return 0;
	uint32_t d = 1;
	for (int i = pager_pfxn; i < 7; i++) d *= 10;
	return ric / d == pager_pfx;
}
uint32_t pager_seq;
void pager_add(uint32_t ric, uint8_t func, uint8_t numeric, uint8_t baud, const char *text)	// newest first; also FLEX's (flex.c)
{
	if (!pager_match(ric)) return;
	memmove(&pages[1], &pages[0], sizeof pages[0] * (NPAGERMSG - 1));
	page_t *p = &pages[0];
	p->ric = ric; p->func = func; p->numeric = numeric; p->hour = rv.hour; p->minute = rv.minute; p->baud = baud;
	int k = 0;
	for (; text[k] && k < PAGER_TXT - 1; k++) p->text[k] = text[k] == 0x7F ? '?' : text[k];
	p->text[k] = 0;
	if (npages < NPAGERMSG) npages++;
	if (inbox_add) { char c[12]; uint32_t v = ric; int n = 0; char r[12]; do { r[n++] = (char)('0' + v % 10); v /= 10; } while (v && n < 10); for (int i = 0; i < n; i++) c[i] = r[n - 1 - i]; c[n] = 0; inbox_add(baud >= 16 ? IN_FLEX : IN_POCSAG, c, p->text); }	// (EA7JRS: the capcode)
	changed = 1; pager_seq++;
}
static void rtrim(char *s) { int n = (int)strlen(s); while (n > 0 && s[n - 1] == ' ') s[--n] = 0; }
static uint32_t rev(uint32_t v, int n) { uint32_t r = 0; for (int i = 0; i < n; i++) if (v >> i & 1) r |= 1u << (n - 1 - i); return r; }
static void finish(dec_t *d)
{
	if (!d->building) return;
	d->building = 0;
	static char num[PMAX * 5 + 1], al[PMAX * 3 + 1];
	static const char digits[] = "0123456789*U -)(";
	int nn = 0, na = 0, odd = 0, bad = 0;
	uint32_t acc = 0; int nb = 0;
	for (int i = 0; i < d->np; i++) {
		for (int k = 4; k >= 0; k--) num[nn++] = digits[rev((d->pay[i] >> (k * 4)) & 15, 4)];
		for (int b = 19; b >= 0; b--) {
			acc = acc << 1 | (d->pay[i] >> b & 1);
			if (++nb < 7) continue;
			uint32_t c = rev(acc, 7); acc = 0; nb = 0;
			if (na >= (int)sizeof al - 1) continue;
			if (c == 10) al[na++] = ' ';
			else if (c >= 32 && c <= 126) al[na++] = (char)c;
			else if (c && c != 3 && c != 4 && c != 0x17 && c != 13) al[na++] = 0x7F;	// a doubtful one: '?'
		}
	}
	num[nn] = 0; al[na] = 0;
	rtrim(num); rtrim(al);
	const char *n0 = num; while (*n0 == ' ') n0++;
	int ln = (int)strlen(n0), la = (int)strlen(al);
	for (const char *s = n0; *s; s++) if (!((*s >= '0' && *s <= '9') || *s == ' ' || *s == '-')) odd++;
	for (const char *s = al; *s; s++) if (*s == 0x7F) bad++;
	int numeric;			// the fewer odd characters wins: odd / ln against bad / la
	if (!la) numeric = 1;
	else if (odd * la != bad * (ln ? ln : 1)) numeric = odd * la < bad * (ln ? ln : 1);
	else numeric = d->func == 0 && ln <= 16;
	if (d->np && d->bad && !numeric && bad * 4 >= la) return;	// the end of a burst, unreadable: not shown
	pager_add(d->ric, d->func, (uint8_t)numeric, (uint8_t)(d->baud / 100), !d->np ? "(tone only)" : numeric ? n0 : al);
}
static void lose(dec_t *d) { finish(d); d->synced = 0; d->idx = 0; d->bits = 0; }
static void start(dec_t *d, int inv) { d->synced = 1; d->inv = (uint8_t)inv; d->bits = 0; d->idx = 0; d->bad_batch = 0; pocsag_syncs++; }
static void word_in(dec_t *d, uint32_t raw, int idx)
{
	uint32_t w;
	int e = bch_fix(raw, &w);
	if (e < 0) {
		if (++d->bad_batch >= 6) { lose(d); return; }	// too many bad words: noise
		if (d->building) { d->bad++; if (d->np < PMAX) d->pay[d->np++] = (raw >> 11) & 0xFFFFF; }
		return;
	}
	if (w == IDLE) { finish(d); return; }
	if (!(w & 0x80000000u)) {	// an address: the frame (word pair) gives the low 3 bits
		finish(d);
		d->building = 1; d->ric = ((w >> 13) & 0x3FFFF) << 3 | (uint32_t)(idx / 2);
		d->func = (uint8_t)((w >> 11) & 3); d->np = 0; d->bad = 0;
	} else if (d->building && d->np < PMAX) d->pay[d->np++] = (w >> 11) & 0xFFFFF;
}
static void bit_in(dec_t *d, int b)
{
	d->sr = d->sr << 1 | (uint32_t)b;
	if (!d->synced) {
		if (pc32(d->sr ^ SYNC) <= 1) start(d, 0);
		else if (pc32(d->sr ^ ~SYNC) <= 1) start(d, 1);
		return;
	}
	if (++d->bits < 32) return;
	d->bits = 0;
	uint32_t cw = d->inv ? ~d->sr : d->sr;
	if (d->idx == 16) {		// between batches: the sync word again, or the end
		if (pc32(cw ^ SYNC) <= 2) { d->idx = 0; d->bad_batch = 0; } else lose(d);
		return;
	}
	word_in(d, cw, d->idx);
	d->idx++;
}
static void sample(dec_t *d, int32_t x)
{
	d->ma_sum += x - d->ring[d->ri]; d->ring[d->ri] = x;
	if (++d->ri >= 1 << d->ma_sh) d->ri = 0;
	int32_t v = d->ma_sum >> d->ma_sh, a = v < 0 ? -v : v;
	if (a > d->peak) d->peak = a; else d->peak -= d->peak >> d->decay;
	int32_t thr = (d->peak * 45) >> 7;		// 0.35 of the peak, either side
	int ns = d->state ? v > -thr : v > thr;
	if (ns != d->state) {			// an edge: it belongs on a bit boundary (the clock at 0)
		d->state = (uint8_t)ns;
		uint32_t p = d->ph, k = d->synced ? 16 : 5;
		d->ph = p < 0x80000000u ? p - p / k : p + (0u - p) / k;
	}
	d->integ += v;				// the bit: the sum over it (better under noise than a vote of the sliced samples)
	uint32_t p = d->ph + d->step;
	int wrap = p < d->ph;
	d->ph = p;
	if (wrap) { bit_in(d, d->integ > 0); d->integ = 0; }
}

static int32_t hp_x, hp_y;		// DC blocker (the carrier's offset), y x256, ~0.25 s
void pocsag_samples(const int16_t *x, int n)
{
	for (int k = 0; k < n; k++) {
		hp_y += (x[k] - hp_x) * 256 - (hp_y >> 11);
		hp_x = x[k];
		int32_t v = hp_y >> 8;
		if (v > 32767) v = 32767; else if (v < -32768) v = -32768;
		for (int i = 0; i < 3; i++) sample(&dec[i], v);
	}
}
