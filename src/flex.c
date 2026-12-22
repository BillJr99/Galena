// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: FLEX, receive only, 1600 bps 2-level FSK (P2000). Written from multimon-ng's demod_flex.c (the sync,
// frame information word, interleaving, vector and message words) and demod_flex_next.c (fragments, groups); each
// part below says which. 3200/6400 bps and 4-level frames are skipped, as are numeric pages and long addresses.
// A frame (1.875 s, 3000 bits): 32 dotting, 64 sync, 16 dotting, 32 FIW, 40 sync 2, 2816 bits of 88 code words.
#include "flex.h"
#include "pocsag.h"
#include "ui.h"
#include "mini.h"

#define NW 88			// code words in a frame: 11 blocks of 8, interleaved (demod_flex.c PHASE_WORDS)
#define MARKER 0xA6C6AAAAu	// the middle of the sync (FLEX_SYNC_MARKER); its ends are the mode and its complement
#define MODE_1600_2 0x870C	// decode_mode(): 1600 bps, 2-level
#define NFRAG 3			// fragmented messages waiting for their next part
#ifndef FLEX_DEDUP
#define FLEX_DEDUP 1		// the same text to many capcodes in one minute (an alarm for 15 units) is listed once
#endif
#define CYCLE 1920		// frames in the 15 cycles of 128 (FIW cycle and frame numbers)
#define BAD 0x80000000u		// a code word that could not be fixed
uint32_t flex_syncs;

enum { HUNT, FIW, SYNC2, DATA };
static int st, pol, cnt;	// state, polarity (1: inverted), symbols into the state
int flex_busy(void) { return st != 0; }	// (HUNT is 0)
static uint32_t sh, sl, fiw;	// the last 64 sync-word bits (high, low), the FIW being read
static uint32_t buf[NW];	// the code words; then, fixed: 21 data bits (first received in bit 0), or BAD
static uint16_t synt[32];	// BCH syndrome of an error in each bit of a word (bit 0, parity, is not in it)
static unsigned curf;		// the frame's number, cycle * 128 + frame

typedef struct { uint32_t cap; uint16_t at, len; uint8_t n, nf, used; char t[PAGER_TXT]; } frag_t;
static frag_t fr[NFRAG];
static struct { uint32_t cap; uint16_t at; } grp[16];	// temporary (group) addresses: the first capcode enrolled

static int pop(uint32_t x) { int n = 0; while (x) { x &= x - 1; n++; } return n; }
static uint32_t rev(uint32_t x)
{
	x = (x >> 1 & 0x55555555u) | (x & 0x55555555u) << 1; x = (x >> 2 & 0x33333333u) | (x & 0x33333333u) << 2;
	x = (x >> 4 & 0x0F0F0F0Fu) | (x & 0x0F0F0F0Fu) << 4; x = (x >> 8 & 0x00FF00FFu) | (x & 0x00FF00FFu) << 8;
	return x >> 16 | x << 16;
}
static unsigned age(unsigned at) { return (curf + CYCLE - at) % CYCLE; }

// A code word is POCSAG's (21 data, 10 BCH, parity), sent the other way round: the first bit is data bit 0. It is
// read with the first bit on top, so pocsag.c's BCH applies; up to two bit errors are fixed (bch_flex_correct)
static int word_fix(uint32_t *wp)
{
	uint32_t w = *wp, s = pocsag_syn(w); int e = 0, a, b;
	if (!synt[1]) for (a = 1; a < 32; a++) synt[a] = (uint16_t)pocsag_syn(1u << a);
	if (s) {
		for (a = 1; a < 32; a++) if (synt[a] == s) { w ^= 1u << a; e = 1; break; }
		for (a = 1; !e && a < 31; a++) for (b = a + 1; b < 32; b++) if ((synt[a] ^ synt[b]) == s) { w ^= 1u << a | 1u << b; e = 2; break; }
		if (!e) return 0;
	}
	if (!pocsag_bch_ok(w)) { if (e == 2) return 0; w ^= 1; if (!pocsag_bch_ok(w)) return 0; }	// a wrong parity bit
	*wp = rev(w) & 0x1FFFFF;
	return 1;
}
static int sum_ok(uint32_t d)	// the 4-bit check in the FIW and the vector words: five nibbles and bit 20 add up to 0xF
{
	return (((d & 15) + (d >> 4 & 15) + (d >> 8 & 15) + (d >> 12 & 15) + (d >> 16 & 15) + (d >> 20 & 1)) & 15) == 15;
}

static void emit(uint32_t cap, const char *t)
{
	uint32_t ric = cap;
	if (cap >= 2029568 && cap <= 2029583) {		// a group call: show the first capcode enrolled, if known
		unsigned g = cap - 2029568;
		if (grp[g].cap && age(grp[g].at) <= 128) ric = grp[g].cap;
		grp[g].cap = 0;
	}
#if FLEX_DEDUP
	int now = rv.hour * 60 + rv.minute;
	for (int i = 0; i < npages; i++) if (pages[i].baud == 16 && !strcmp(pages[i].text, t)) {
		int d = (now - (pages[i].hour * 60 + pages[i].minute) + 1440) % 1440;
		if (d <= 1) return;
	}
#endif
	pager_add(ric, 3, 0, 16, t);
}
static frag_t *fnd(uint32_t cap, int n) { for (int i = 0; i < NFRAG; i++) if (fr[i].used && fr[i].cap == cap && fr[i].n == n) return &fr[i]; return 0; }
static void app(frag_t *f, const char *s) { while (*s && f->len < PAGER_TXT - 1) f->t[f->len++] = *s++; f->t[f->len] = 0; }
static void gone(frag_t *f)	// a part that never came (demod_flex_next.c FLEX_FRAG_TIMEOUT: 128 frames): what we have
{
	app(f, "..."); emit(f->cap, f->t); f->used = 0;
}

// An alphanumeric message (demod_flex.c parse_alphanumeric; the header: demod_flex_next.c, bits 0-9 check, 10 more to
// come, 11-12 fragment (3: first), 13-18 message number). Then 7-bit characters, three to a word; the first word of a first
// fragment starts with the 7-bit signature. 0x03 is filler. Fragments are joined by capcode and message number.
static void alpha(uint32_t cap, int mw1, int len)
{
	uint32_t h = buf[mw1];
	if (h & BAD) return;
	int cont = h >> 10 & 1, frag = h >> 11 & 3, n = h >> 13 & 63;
	char t[PAGER_TXT]; int tl = 0;
	for (int k = 1; k < len; k++) {
		uint32_t w = buf[mw1 + k];
		if (w & BAD) { if (tl < PAGER_TXT - 1) t[tl++] = '?'; continue; }
		for (int c = (k == 1 && frag == 3) ? 1 : 0; c < 3; c++) {
			int ch = w >> (7 * c) & 0x7F;
			if (ch == 9 || ch == 10 || ch == 13) ch = ' ';
			if (ch >= 32 && ch < 127 && tl < PAGER_TXT - 1) t[tl++] = (char)ch;
		}
	}
	t[tl] = 0;
	frag_t *f = fnd(cap, n);
	if (frag == 3) {			// the first part, or all of it
		if (f) f->used = 0;
		if (!cont) { emit(cap, t); return; }
		f = 0; for (int i = 0; i < NFRAG && !f; i++) if (!fr[i].used) f = &fr[i];
		if (!f) { f = &fr[0]; for (int i = 1; i < NFRAG; i++) if (age(fr[i].at) > age(f->at)) f = &fr[i]; gone(f); }
		f->used = 1; f->cap = cap; f->n = (uint8_t)n; f->nf = 0; f->len = 0; f->t[0] = 0;
		app(f, t); f->at = (uint16_t)curf;
		return;
	}
	if (!f) {				// its first part was missed: <...> (as demod_flex_next.c marks a gap)
		for (int i = 0; i < NFRAG && !f; i++) if (!fr[i].used) f = &fr[i];
		if (!f) { f = &fr[0]; gone(f); }
		f->used = 1; f->cap = cap; f->n = (uint8_t)n; f->nf = 3; f->len = 0; f->t[0] = 0;
	}
	if (frag != f->nf) app(f, "<...>");	// F follows 3 as 0, 1, 2, 0, ... (a missing part)
	app(f, t); f->at = (uint16_t)curf; f->nf = (uint8_t)((frag + 1) % 3);
	if (!cont) { emit(cap, f->t); f->used = 0; }
}

// One frame (demod_flex.c decode_phase). Word 0 is the block information word: bits 8-9 the first address (less 1),
// 10-15 the first vector; the addresses, then their vectors (the same order), then the messages
static void frame(void)
{
	for (int i = 0; i < NW; i++) { uint32_t w = buf[i]; buf[i] = word_fix(&w) ? w : BAD; }
	for (int i = 0; i < NFRAG; i++) if (fr[i].used && age(fr[i].at) > 128) gone(&fr[i]);
	uint32_t biw = buf[0];
	if ((biw & BAD) || biw == 0 || biw == 0x1FFFFF) return;
	int a0 = (biw >> 8 & 3) + 1, v0 = biw >> 10 & 63;
	if (v0 < a0 || v0 + (v0 - a0) > NW) return;
	for (int i = a0; i < v0; i++) {
		uint32_t aw = buf[i], vw = buf[v0 + i - a0];
		if ((aw & BAD) || aw == 0 || aw == 0x1FFFFF) continue;
		if (aw <= 0x8000 || aw >= 0x1F7FFF) { i++; continue; }	// a long address: two words (not decoded)
		if (aw > 0x1E0000 && (aw < 0x1F7800 || aw > 0x1F780F)) continue;	// not a pager: network, information service
		uint32_t cap = aw - 0x8000;
		if ((vw & BAD) || !sum_ok(vw)) continue;
		int type = vw >> 4 & 7, mw1 = vw >> 7 & 0x7F, len = vw >> 14 & 0x7F;
		if (type == 1) {		// short instruction 0: a group call's temporary address and who is on it
			if ((vw >> 7 & 7) == 0) { int g = vw >> 17 & 15; if (!grp[g].cap || age(grp[g].at) > 128) grp[g].cap = cap; grp[g].at = (uint16_t)curf; }
			continue;
		}
		if (type != 5 || mw1 == 0 || mw1 >= NW || len < 1) continue;	// alphanumeric only
		if (mw1 + len > NW) len = NW - mw1;
		alpha(cap, mw1, len);
	}
}

// The symbol (1: the higher frequency) at 1600 bps: the state machine of demod_flex.c flex_sym()
static void sym_in(int b)
{
	switch (st) {
	case HUNT: {	// the sync is sent inverted: the 64 bits are the mode, the marker, the mode's complement (flex_sync)
		sh = sh << 1 | sl >> 31; sl = sl << 1 | (uint32_t)!b;
		for (int p = 0; p < 2; p++) {
			uint32_t h = p ? ~sh : sh, l = p ? ~sl : sl;
			uint32_t mk = h << 16 | l >> 16, code = h >> 16, cc = ~l & 0xFFFF;
			if (pop(mk ^ MARKER) < 4 && pop(cc ^ code) < 4 && pop(code ^ MODE_1600_2) < 4) { pol = p; st = FIW; cnt = 0; fiw = 0; }
		}
		break; }
	case FIW:	// 16 of dotting, then the 32 bits of the FIW
		if (++cnt > 16) fiw = fiw << 1 | (uint32_t)(b ^ pol);
		if (cnt == 48) {
			if (word_fix(&fiw) && sum_ok(fiw)) { curf = ((fiw >> 4 & 15) * 128 + (fiw >> 8 & 127)) % CYCLE; st = SYNC2; cnt = 0; flex_syncs++; }
			else st = HUNT;
		}
		break;
	case SYNC2:	// 25 ms (40 bits) of sync 2, not looked at
		if (++cnt == 40) { memset(buf, 0, sizeof buf); st = DATA; cnt = 0; }
		break;
	case DATA: {	// 8 words interleaved: bit i of each word in turn, a block of 8 words after another (read_data)
		int idx = (cnt >> 8) * 8 + (cnt & 7);
		buf[idx] = buf[idx] << 1 | (uint32_t)(b ^ pol);
		if (++cnt == NW * 32) { st = HUNT; sh = sl = 0; frame(); }
		break; }
	}
}

// 8 kHz audio: DC off (only followed between frames, as in demod_flex.c buildSymbol), a little smoothing, a clock
// of 5 samples a symbol that follows the edges, and the symbol voted from the three samples round its middle
static int32_t dc, lpf;
static uint32_t clk;
static int last, s1, s2;
void flex_samples(const int16_t *x, int n)
{
	for (int k = 0; k < n; k++) {
		int32_t v = x[k];
		if (st == HUNT) dc += (v - dc) >> 6;
		lpf += ((v - dc) - lpf) >> 1;
		int s = lpf > 0;
		uint32_t before = clk;
		clk += 858993459u;	// 1600 / 8000 of a turn
		int wrap = clk < before;
		if (s != last) { int32_t e = (int32_t)(clk - 0x80000000u); clk -= (uint32_t)(e / 4); last = s; }
		if (wrap) sym_in(s + s1 + s2 >= 2);
		s2 = s1; s1 = s;
	}
}
