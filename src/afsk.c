// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: 1200 baud AFSK receive (see afsk.h). The correlators and the bit clock are WaveX's (from aprs.c);
// the slicers, the decoders behind them and the duplicate check: Copyright (C) 2026 Manuel - EA7JRS
#include "afsk.h"
#include "mini.h"

afsk_stats_t afsk_stats;
static afsk_frame_fn user_cb;

static const int16_t sintab[64] = { 0,1606,3196,4756,6270,7723,9102,10393,11585,12664,13622,14449,15136,15678,16068,16304,16383,16304,16068,15678,15136,14449,13622,12664,11585,10393,9102,7723,6270,4756,3196,1606,0,-1606,-3196,-4756,-6270,-7723,-9102,-10393,-11585,-12664,-13622,-14449,-15136,-15678,-16068,-16304,-16383,-16304,-16068,-15678,-15136,-14449,-13622,-12664,-11585,-10393,-9102,-7723,-6270,-4756,-3196,-1606 };
#define SIN(p) sintab[((p) >> 26) & 63]
#define COS(p) sintab[(((p) >> 26) + 16) & 63]
#define STEP_MARK  644245094u	// 1200 / 8000 x 2^32
#define STEP_SPACE 1181116006u	// 2200 / 8000
#define WIN 7			// one bit is 6.67 samples

static int32_t mi[WIN], mq[WIN], si[WIN], sq[WIN];
static int32_t smi, smq, ssi, ssq, lp, hi, lo;
static int32_t mpk, spk, lp2, hi2, lo2;	// EA7JRS: each tone against its own level (the third slicer)
// EA7JRS: the same correlators on the audio high-passed at 1 kHz (two first-order stages), read each tone against its
// own level, for the third slicer. Audio under the tones (a receiver's hum, a voice channel's low end) leaks into the
// one-bit correlators' wide passbands, mostly the mark's; the high pass takes it out (the idea of RadioFoundry's second
// decision path, MIT; written here for these correlators). WA8LMF TNC Test CD at 8 kHz, tracks 1-4: 954, 751, 100,
// 89 frames with the slicers before it (0 and 2/8 of the gap, the tones each against its level); now (0 of the gap,
// the tones each against its level, this one) 949, 918, 100, 90 (Dire Wolf 1.8: 978, 927, 100, 99; RadioFoundry:
// 962, 802, 100, 90), and more in the noise of tests/aprs_test.c (AX.25 27 of 40 at 0.5, 23 before). The first slicer
// carries FX.25 and IL2P: an offset there costs them most of their frames, so it has none. A fourth slicer (the
// offset one back: 5 more on track 1) and the plain high-passed reading are left out (RAM)
static int32_t hmi[WIN], hmq[WIN], hsi[WIN], hsq[WIN], hsmi, hsmq, hssi, hssq, hlp, hhi, hlo;
static int32_t hx[2], hy[2], hmpk, hspk, hlp2, hhi2, hlo2;
#define HP_A 18353		// Q15: 1 / (1 + 2 pi 1000 / 8000)
static uint32_t pm, ps, now;
static int widx;

typedef struct { uint32_t clk; int last; ax25_rx_t rx; } slicer_t;
static const int8_t off[5] = { 0, 0, 0, 2, 0 };	// the slicers' thresholds, in eighths of the mark-space gap
static const uint8_t by_tone[5] = { 0, 1, 3, 0, 2 };	// EA7JRS: 1 the tones each against its own level; 3 the same on the high-passed audio (2: plainly)
static slicer_t sl[AFSK_SLICERS];
static ax25_fec_t fec0;			// FX.25 and IL2P on the first slicer; the other plain AX.25 (RAM)

// the same frame from two slicers (or a digipeater's copy a moment later is a new frame: only 1 s here)
static struct { uint16_t fcs, len; uint32_t at; } seen[6];
static uint32_t pk_until; static uint8_t pk_done;	// (afsk_busy, below)
static void got(const uint8_t *f, int len, int kind, int fixed, void *ctx)
{
	(void)ctx;
	if (!pk_done) { pk_done = 1; pk_until = now + 1200; }	// 1.5: the packet ended here (afsk_busy)
	uint16_t c = ax25_fcs(f, len);
	for (int i = 0; i < 6; i++)
		if (seen[i].len == len && seen[i].fcs == c && now - seen[i].at < 8000) { afsk_stats.dupes++; return; }
	memmove(&seen[1], &seen[0], sizeof seen[0] * 5);
	seen[0].fcs = c; seen[0].len = (uint16_t)len; seen[0].at = now;
	afsk_stats.frames[kind < 3 ? kind : 0]++;
	if (fixed) afsk_stats.fixed++;
	if (user_cb) user_cb(f, len, kind, fixed);
}

// 1.5 (Discord: "is there no APRS mute?"): a packet coming in, for APRS setup's Packet sound Off. Three flags 8 bits
// apart (a preamble: noise seldom makes them) start it; more flags and the frame's bits keep it going until the frame
// is read (got), or up to 3 s after the last flags when it isn't; it ends 150 ms of audio after that. The first slicer
static uint32_t pk_at;
static uint16_t pk_gap;
static uint8_t pk_sh, pk_run, pk_prev;
int afsk_busy(void) { return (int32_t)(pk_until - now) > 0; }
static void pk_bit(int sym, const ax25_hdlc_t *h)
{
	uint8_t b = sym == pk_prev; pk_prev = (uint8_t)sym;	// NRZI as the decoder reads it: no change is a 1
	pk_sh = (uint8_t)(pk_sh >> 1 | b << 7);
	if (pk_sh == 0x7E) {				// a flag: the one before it ended 8 bits ago?
		pk_run = pk_gap == 7 ? (uint8_t)(pk_run < 9 ? pk_run + 1 : 9) : 0; pk_gap = 0;
		if (pk_run >= 2) { pk_at = now; pk_until = now + 1200; pk_done = 0; }
	} else if (pk_gap < 999) pk_gap++;
	if (!pk_done && afsk_busy() && h->synced && h->nbits && now - pk_at < 24000) pk_until = now + 1200;
}

void afsk_init(afsk_frame_fn cb)
{
	user_cb = cb;
	pk_until = pk_at = now; pk_gap = 999; pk_sh = pk_run = pk_prev = 0; pk_done = 1;
	memset(mi, 0, sizeof mi); memset(mq, 0, sizeof mq); memset(si, 0, sizeof si); memset(sq, 0, sizeof sq);
	smi = smq = ssi = ssq = lp = hi = lo = 0; pm = ps = 0; widx = 0;
	mpk = spk = lp2 = hi2 = lo2 = 0;
	memset(hmi, 0, sizeof hmi); memset(hmq, 0, sizeof hmq); memset(hsi, 0, sizeof hsi); memset(hsq, 0, sizeof hsq);
	hsmi = hsmq = hssi = hssq = hlp = hhi = hlo = 0; hx[0] = hx[1] = hy[0] = hy[1] = 0; hmpk = hspk = hlp2 = hhi2 = hlo2 = 0;
	memset(seen, 0, sizeof seen);
	for (int i = 0; i < AFSK_SLICERS; i++) { memset(&sl[i], 0, sizeof sl[i]); ax25_rx_init(&sl[i].rx, i ? 0 : &fec0, got, 0); }
}

void afsk_samples(const int16_t *x, int n)
{
	for (int k = 0; k < n; k++, now++) {
		int32_t v = x[k] >> 4;
		smi -= mi[widx]; smq -= mq[widx]; ssi -= si[widx]; ssq -= sq[widx];
		mi[widx] = v * SIN(pm) >> 14; mq[widx] = v * COS(pm) >> 14;
		si[widx] = v * SIN(ps) >> 14; sq[widx] = v * COS(ps) >> 14;
		smi += mi[widx]; smq += mq[widx]; ssi += si[widx]; ssq += sq[widx];
		widx = (widx + 1) % WIN;
		pm += STEP_MARK; ps += STEP_SPACE;
		// tone amplitudes (|I| + |Q| / 2 style magnitude), their difference, low-passed; the mark and space levels
		// are averaged from the middle slicer's decisions
		int32_t am = smi < 0 ? -smi : smi, bm = smq < 0 ? -smq : smq, as = ssi < 0 ? -ssi : ssi, bs = ssq < 0 ? -ssq : ssq;
		int32_t m = am > bm ? am + bm / 2 : bm + am / 2, s = as > bs ? as + bs / 2 : bs + as / 2;
		lp += (m - s - lp) >> 1;
		int32_t mid = (hi + lo) / 2, q = (hi - lo) / 8;
		if (lp > mid) hi += (lp - hi) >> 5; else lo += (lp - lo) >> 5;
		// EA7JRS: each tone against its own recent peak (a quarter of the way up at once, down by 1/512 a sample:
		// about 64 ms), as Dire Wolf does. Audio with de-emphasis (a speaker output, or a receiver that rolls off the
		// treble) brings 2200 Hz in several dB below 1200 Hz, and the plain difference then reads spaces as marks. On
		// the WA8LMF TNC Test CD at 8 kHz, its de-emphasised track: 520 frames with the first two slicers, 751 with this
		// one too (flat track 1: 951, 954)
		if (m > mpk) mpk += (m - mpk) >> 2; else mpk -= mpk >> 9;
		if (s > spk) spk += (s - spk) >> 2; else spk -= spk >> 9;
		int32_t mn = mpk > 16 ? (m << 12) / mpk : 0, sn = spk > 16 ? (s << 12) / spk : 0;	// (m, s < 2^16: fits)
		lp2 += (mn - sn - lp2) >> 1;
		int32_t mid2 = (hi2 + lo2) / 2;
		if (lp2 > mid2) hi2 += (lp2 - hi2) >> 5; else lo2 += (lp2 - lo2) >> 5;
		// EA7JRS: the high-passed audio through its own correlators and levels
		int32_t h = x[k] >> 4;
		for (int st = 0; st < 2; st++) { int32_t y = (HP_A * (hy[st] + h - hx[st])) >> 15; hx[st] = h; hy[st] = y; h = y; }
		int hw = (widx + WIN - 1) % WIN;		// (the slot just written above)
		hsmi -= hmi[hw]; hsmq -= hmq[hw]; hssi -= hsi[hw]; hssq -= hsq[hw];
		uint32_t pm0 = pm - STEP_MARK, ps0 = ps - STEP_SPACE;
		hmi[hw] = h * SIN(pm0) >> 14; hmq[hw] = h * COS(pm0) >> 14; hsi[hw] = h * SIN(ps0) >> 14; hsq[hw] = h * COS(ps0) >> 14;
		hsmi += hmi[hw]; hsmq += hmq[hw]; hssi += hsi[hw]; hssq += hsq[hw];
		{
			int32_t a1 = hsmi < 0 ? -hsmi : hsmi, b1 = hsmq < 0 ? -hsmq : hsmq, a2 = hssi < 0 ? -hssi : hssi, b2 = hssq < 0 ? -hssq : hssq;
			int32_t hm = a1 > b1 ? a1 + b1 / 2 : b1 + a1 / 2, hs = a2 > b2 ? a2 + b2 / 2 : b2 + a2 / 2;
			hlp += (hm - hs - hlp) >> 1;
			if (hlp > (hhi + hlo) / 2) hhi += (hlp - hhi) >> 5; else hlo += (hlp - hlo) >> 5;
			if (hm > hmpk) hmpk += (hm - hmpk) >> 2; else hmpk -= hmpk >> 9;
			if (hs > hspk) hspk += (hs - hspk) >> 2; else hspk -= hspk >> 9;
			int32_t hmn = hmpk > 16 ? (hm << 12) / hmpk : 0, hsn = hspk > 16 ? (hs << 12) / hspk : 0;
			hlp2 += (hmn - hsn - hlp2) >> 1;
			if (hlp2 > (hhi2 + hlo2) / 2) hhi2 += (hlp2 - hhi2) >> 5; else hlo2 += (hlp2 - hlo2) >> 5;
		}
		for (int j = 0; j < AFSK_SLICERS; j++) {
			slicer_t *z = &sl[j];
			int sym = by_tone[j] == 3 ? hlp2 > (hhi2 + hlo2) / 2 : by_tone[j] == 2 ? hlp > (hhi + hlo) / 2
				: by_tone[j] ? lp2 > mid2 : lp > mid + q * off[j];	// 1 = mark
			// the bit clock: a turn per bit, read as it wraps; a transition should come half a turn later, and
			// each one pulls the clock a quarter of the way there
			uint32_t before = z->clk;
			z->clk += 644245094u;
			if (sym != z->last) { int32_t e = (int32_t)(z->clk - 0x80000000u); z->clk -= (uint32_t)(e / 4); z->last = sym; }
			if (z->clk < before) { ax25_rx_bit(&z->rx, sym); if (!j) pk_bit(sym, &z->rx.h); }
		}
	}
}
