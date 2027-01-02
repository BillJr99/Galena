// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: M17 (m17.h). Written from the M17 specification; the tables (puncture patterns, the randomizer, the
// Golay matrix) are the specification's. Codec 2 3200 in integer arithmetic (src/c2, LGPL-2.1).
#include "m17.h"
#include "fsk4.h"
#include "voice.h"
#include "mbe/miclimit.h"
#include "board.h"
#include "mini.h"
#include "c2/codec2_hifi_3200_dec.h"
#include "c2/codec2_fixed_3200.h"

m17_state_t m17;
static miclimit_t tx_mic_lim;
#define DIG_MIC_GAIN_Q8 1019u	/* +12 dB, as the P25 chain */
static const uint8_t P1[61] = { 1,1,0,1,1,1,0,1,1,1,0,1,1,1,0,1,1, 1,0,1,1,1,0,1,1,1,0,1,1,1,0,1,1, 1,0,1,1,1,0,1,1,1,0,1,1,1,0,1,1, 1,0,1,1,1,0,1,1,1,0,1,1 };
static const uint8_t P2[12] = { 1,1,1,1,1,1,1,1,1,1,1,0 };
static const uint8_t RAND[46] = { 0xD6, 0xB5, 0xE2, 0x30, 0x82, 0xFF, 0x84, 0x62, 0xBA, 0x4E, 0x96, 0x90, 0xD8, 0x98, 0xDD, 0x5D, 0x0C, 0xC8,
	0x52, 0x43, 0x91, 0x1D, 0xF8, 0x6E, 0x68, 0x2F, 0x35, 0xDA, 0x14, 0xEA, 0xCD, 0x76, 0x19, 0x8D, 0xD5, 0x80, 0xD1, 0x33, 0x87, 0x13,
	0x57, 0x18, 0x2D, 0x29, 0x78, 0xC3 };
static const uint16_t GM[12] = { 0x8EB, 0x93E, 0xA97, 0xDC6, 0x367, 0x6CD, 0xD99, 0x3DA, 0x7B4, 0xF68, 0x63B, 0xC75 };
#define SYNC_LSF 0x55F7
#define SYNC_STR 0xFF5D
#define EOT 0x555D

static int gb(const uint8_t *p, int i) { return (p[i >> 3] >> (7 - (i & 7))) & 1; }
static void pb(uint8_t *p, int i, int b) { if (b) p[i >> 3] |= (uint8_t)(0x80 >> (i & 7)); else p[i >> 3] &= (uint8_t)~(0x80 >> (i & 7)); }
static uint16_t qpp(int i) { return (uint16_t)((45u * (unsigned)i + 92u * (unsigned)i * (unsigned)i) % 368u); }

// ---- callsigns, CRC, the LSF ----
static const char B40[] = " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-/.";
int m17_call_encode(const char *s, uint8_t out[6])
{
	uint64_t v = 0;
	if (!s[0] || !strcmp(s, "@ALL")) v = 0xFFFFFFFFFFFFull;
	else {
		int n = 0; while (s[n]) n++;
		if (n > 9) return 0;
		for (int i = n - 1; i >= 0; i--) {
			char c = s[i]; if (c >= 'a' && c <= 'z') c = (char)(c - 32);
			int k = 0; while (B40[k] && B40[k] != c) k++;
			if (!B40[k]) k = 0;
			v = v * 40 + (uint64_t)k;
		}
	}
	for (int i = 0; i < 6; i++) out[i] = (uint8_t)(v >> (40 - 8 * i));
	return 1;
}
void m17_call_decode(const uint8_t in[6], char out[10])
{
	uint64_t v = 0; for (int i = 0; i < 6; i++) v = v << 8 | in[i];
	if (v == 0xFFFFFFFFFFFFull) { strcpy(out, "@ALL"); return; }
	if (v >= 262144000000000ull) { strcpy(out, "#?"); return; }	// a hash address, not a callsign
	int n = 0; while (v && n < 9) { out[n++] = B40[v % 40]; v /= 40; }
	out[n] = 0;
}
uint16_t m17_crc(const uint8_t *p, int n)
{
	uint16_t c = 0xFFFF;
	for (int i = 0; i < n; i++) { c ^= (uint16_t)(p[i] << 8); for (int k = 0; k < 8; k++) c = c & 0x8000 ? (uint16_t)((c << 1) ^ 0x5935) : (uint16_t)(c << 1); }
	return c;
}
void m17_lsf(uint8_t l[30], const char *src, const char *dst, uint8_t can)
{
	memset(l, 0, 30);
	m17_call_encode(dst, l); m17_call_encode(src, l + 6);
	uint16_t type = (uint16_t)(1 | 2 << 1 | (can & 15) << 7);	// stream, voice (3200), no encryption, CAN
	l[12] = (uint8_t)(type >> 8); l[13] = (uint8_t)type;
	uint16_t c = m17_crc(l, 28); l[28] = (uint8_t)(c >> 8); l[29] = (uint8_t)c;
}

// ---- the K=5 code (G1 = 1 + D^3 + D^4, G2 = 1 + D + D^2 + D^4) with a puncture pattern over the coded bits ----
static int conv(uint8_t *out, int out_len, const uint8_t *in, int in_bits, const uint8_t *P, int pl)
{
	unsigned sr = 0; int p = 0, n = 0;
	for (int i = 0; i < in_bits + 4; i++) {
		int b = i < in_bits ? gb(in, i) : 0;
		int g[2] = { b ^ (int)((sr >> 2) & 1) ^ (int)((sr >> 3) & 1), b ^ (int)(sr & 1) ^ (int)((sr >> 1) & 1) ^ (int)((sr >> 3) & 1) };
		sr = ((sr << 1) | (unsigned)b) & 15;
		for (int k = 0; k < 2; k++) { if (P[p] && n < out_len) out[n++] = (uint8_t)g[k]; if (++p == pl) p = 0; }
	}
	return n;
}
// Viterbi, punctured positions as erasures; out: in_bits bits (packed). EA7JRS: soft decision: a bit that disagrees
// with a path costs how sure the demodulator was of it (w, 1..16; without weights every bit costs 1, as before), so a
// doubtful bit is the first the code corrects. Returns the path's count of hard bits that disagree (as before)
static int viterbi(uint8_t *out, int in_bits, const uint8_t *rx, const uint8_t *w, int rx_len, const uint8_t *P, int pl)
{
	static int8_t c[2 * 248];
	static uint8_t cw[2 * 248];
	static uint16_t surv[248];
	int steps = in_bits + 4, p = 0, k = 0;
	for (int i = 0; i < 2 * steps; i++) { if (P[p] && k < rx_len) { cw[i] = w ? w[k] : 1; c[i] = (int8_t)rx[k++]; } else { c[i] = -1; cw[i] = 0; } if (++p == pl) p = 0; }
	uint32_t m[16], nm[16];
	for (int s = 0; s < 16; s++) m[s] = s ? 0x3FFFFFFF : 0;
	for (int i = 0; i < steps; i++) {
		uint16_t sv = 0;
		for (int s = 0; s < 16; s++) {			// state: the last four inputs, the newest in bit 0
			int b = s & 1; uint32_t best = 0xFFFFFFFF; int pick = 0;
			for (int h = 0; h < 2; h++) {
				int ps = (s >> 1) | (h << 3);	// sr before this bit: bit 0 newest
				int g1 = b ^ ((ps >> 2) & 1) ^ ((ps >> 3) & 1), g2 = b ^ (ps & 1) ^ ((ps >> 1) & 1) ^ ((ps >> 3) & 1);
				uint32_t d = m[ps] + (c[2 * i] >= 0 && c[2 * i] != g1 ? cw[2 * i] : 0) + (c[2 * i + 1] >= 0 && c[2 * i + 1] != g2 ? cw[2 * i + 1] : 0);
				if (d < best) { best = d; pick = h; }
			}
			nm[s] = best; if (pick) sv |= (uint16_t)(1u << s);
		}
		memcpy(m, nm, sizeof m); surv[i] = sv;
	}
	int s = 0;
	for (int i = steps - 1; i >= 0; i--) { if (i < in_bits) pb(out, i, s & 1); int h = (surv[i] >> s) & 1; s = (s >> 1) | (h << 3); }
	// the hard bits the decoded path disagrees with (the frame's quality, as the hard decoder's metric was)
	uint8_t *re = cw;		// (1.7: cw is free once the forward pass is done; RAM)
	int n = conv(re, rx_len, out, in_bits, P, pl), bad = 0;
	for (int i = 0; i < n && i < rx_len; i++) bad += re[i] != rx[i];
	return bad;
}
static uint32_t golay(uint16_t d) { uint16_t c = 0; for (int i = 0; i < 12; i++) if (d & (1u << i)) c ^= GM[i]; return (uint32_t)d << 12 | c; }
static int popc(uint32_t v) { int n = 0; while (v) { v &= v - 1; n++; } return n; }
static int golay_dec(uint32_t w, uint16_t *d)	// up to 3 errors; -1 more
{
	uint32_t syn = (w ^ golay((uint16_t)(w >> 12))) & 0xFFF;
	if (!syn) { *d = (uint16_t)(w >> 12); return 0; }
	if (popc(syn) <= 3) { *d = (uint16_t)(w >> 12); return popc(syn); }	// the errors are in the check bits
	for (int a = 0; a < 12; a++) {			// one or two in the data, the rest in the check bits
		uint32_t e = 1u << (12 + a), x = w ^ e;
		if (popc((x ^ golay((uint16_t)(x >> 12))) & 0xFFF) <= 2) { *d = (uint16_t)(x >> 12); return 1; }
		for (int b = a + 1; b < 12; b++) { uint32_t y = x ^ (1u << (12 + b)); if (popc((y ^ golay((uint16_t)(y >> 12))) & 0xFFF) <= 1) { *d = (uint16_t)(y >> 12); return 2; } }
	}
	for (int a = 0; a < 12; a++) for (int b = a + 1; b < 12; b++) for (int c2 = b + 1; c2 < 12; c2++) {
		uint32_t x = w ^ (1u << (12 + a)) ^ (1u << (12 + b)) ^ (1u << (12 + c2));
		if (!((x ^ golay((uint16_t)(x >> 12))) & 0xFFF)) { *d = (uint16_t)(x >> 12); return 3; }
	}
	return -1;
}

// ---- frames: 368 type-3 bits -> interleaved, randomized -> dibits (01 +3, 00 +1, 10 -1, 11 -3) ----
static void sync_syms(uint8_t *sym, uint16_t sw) { for (int i = 0; i < 8; i++) sym[i] = (uint8_t)((sw >> (14 - 2 * i)) & 3); }
static void to_air(uint8_t *sym, const uint8_t *t3)
{
	uint8_t t4[368];
	for (int i = 0; i < 368; i++) t4[i] = (uint8_t)(t3[qpp(i)] ^ gb(RAND, i));
	for (int k = 0; k < 184; k++) sym[8 + k] = (uint8_t)(t4[2 * k] << 1 | t4[2 * k + 1]);
}
void m17_frame_lsf(uint8_t sym[192], const uint8_t lsf[30])
{
	uint8_t t3[368];
	conv(t3, 368, lsf, 240, P1, 61);
	sync_syms(sym, SYNC_LSF); to_air(sym, t3);
}
void m17_frame_stream(uint8_t sym[192], const uint8_t lsf[30], int cnt, uint16_t fn, const uint8_t data[16])
{
	uint8_t t3[368], l[6], d[18];
	memcpy(l, lsf + 5 * cnt, 5); l[5] = (uint8_t)(cnt << 5);
	for (int w = 0; w < 4; w++) {
		uint16_t v = 0; for (int i = 0; i < 12; i++) v = (uint16_t)(v << 1 | gb(l, 12 * w + i));
		uint32_t g = golay(v);
		for (int i = 0; i < 24; i++) t3[24 * w + i] = (uint8_t)((g >> (23 - i)) & 1);
	}
	d[0] = (uint8_t)(fn >> 8); d[1] = (uint8_t)fn; memcpy(d + 2, data, 16);
	conv(t3 + 96, 272, d, 144, P2, 12);
	sync_syms(sym, SYNC_STR); to_air(sym, t3);
}
// EA7JRS: how sure each symbol is (fsk4.c), set by the receiver for the frame it hands over; 0: hard decision (tests)
static const uint8_t *soft_rel;
static void from_air(const int8_t *pld, uint8_t *t3, uint8_t *w3)	// w3: each type-3 bit's weight for the Viterbi (1..5; 1.7: the caller's, on the stack for one frame)
{
	for (int k = 0; k < 184; k++) {
		int s = pld[k], b1 = s < 0, b0 = s == 3 || s == -3;	// +3 01, +1 00, -1 10, -3 11
		int i = 2 * k, r = soft_rel ? soft_rel[k] : 0x55;
		t3[qpp(i)] = (uint8_t)(b1 ^ gb(RAND, i));
		t3[qpp(i + 1)] = (uint8_t)(b0 ^ gb(RAND, i + 1));
		w3[qpp(i)] = (uint8_t)(((r >> 4) > 4 ? 4 : (r >> 4)) + 1);	// the sign bit: the symbol's distance from the centre
		w3[qpp(i + 1)] = (uint8_t)(((r & 15) > 4 ? 4 : (r & 15)) + 1);	// the size bit: its distance from +-2 levels (1..5: a sure
		// symbol weighs no more than five doubtful ones; past that the clicks of an FM discriminator near threshold, sure
		// and wrong, cost more than they give)
	}
}
int m17_decode_lsf(const int8_t *pld, uint8_t lsf[30])
{
	uint8_t t3[368], w3[368];
	from_air(pld, t3, w3);
	memset(lsf, 0, 30);
	viterbi(lsf, 240, t3, w3, 368, P1, 61);
	uint16_t c = m17_crc(lsf, 28);
	return lsf[28] == (uint8_t)(c >> 8) && lsf[29] == (uint8_t)c;
}
int m17_decode_stream(const int8_t *pld, uint8_t lich[6], uint16_t *fn, uint8_t data[16])
{
	uint8_t t3[368], w3[368], d[18];
	int r = 0, lok = 1;
	from_air(pld, t3, w3);
	memset(lich, 0, 6);
	for (int w = 0; w < 4; w++) {
		uint32_t g = 0; for (int i = 0; i < 24; i++) g = g << 1 | t3[24 * w + i];
		uint16_t v = 0; if (golay_dec(g, &v) < 0) lok = 0;
		for (int i = 0; i < 12; i++) pb(lich, 12 * w + i, (v >> (11 - i)) & 1);
	}
	memset(d, 0, sizeof d);
	int metric = viterbi(d, 144, t3 + 96, w3 + 96, 272, P2, 12);
	*fn = (uint16_t)(d[0] << 8 | d[1]); memcpy(data, d + 2, 16);
	if (metric < 40) r |= 1;			// about 15 % of the coded bits wrong at most
	if (lok) r |= 2;
	return r;
}

// ---- receive ----
static const int8_t str_sync[8] = { -3, -3, -3, -3, 3, 3, -3, 3 };	// FF5D: dibits 11 11 11 11 01 01 11 01
#include "dvmem.h"
#define dec (*(struct codec2_hifi_dec *)dvmem)	// (EA7JRS: in the shared digital voice RAM, dvmem.h)
_Static_assert(sizeof(struct codec2_hifi_dec) <= DVMEM_N, "dvmem");
static void dec_take(void) { dvmem_owner = DV_M17; codec2_hifi_3200_dec_init(&dec); }
static uint8_t lsf_rx[30]; static uint8_t lich_have;
static m17_text_t meta_txt;		// (EA7JRS: the META text, put together block by block)
const char *m17_meta_text(void) { return meta_txt.done ? meta_txt.text : ""; }
// the call ended (EOT or the 400 ms stream timeout): drop a half-received text and LICH assembly, but keep a
// finished text and position of the same station until the next station's LSF
static void m17_rx_end(void)
{
	if (!meta_txt.done) { meta_txt.text[0] = 0; meta_txt.have = meta_txt.want = meta_txt.done = 0; }
	lich_have = 0;
}
#define VQ2 8
static uint8_t vq[VQ2][16]; static volatile uint32_t vq_h, vq_t;
static uint32_t last_frame_t;
static uint16_t fn_prev; static int fn_run;
// the LSF's contents: callsigns, CAN, and (EA7JRS) the META field: with no encryption, a GNSS position (subtype 1) or a
// text (subtype 0)
static void lsf_apply(const uint8_t *l)
{
	char was[10]; for (int i = 0; i < 10; i++) was[i] = m17.src[i];
	m17_call_decode(l, m17.dst); m17_call_decode(l + 6, m17.src);
	uint16_t type = (uint16_t)(l[12] << 8 | l[13]);
	m17.can = (uint8_t)(type >> 7 & 15); m17.lsf_ok++;
	int same = 1; for (int i = 0; i < 10 && (was[i] || m17.src[i]); i++) if (was[i] != m17.src[i]) { same = 0; break; }
	if (!same) { meta_txt.text[0] = 0; meta_txt.have = meta_txt.want = meta_txt.done = 0; memset(&m17.gps, 0, sizeof m17.gps); }
	if (!(type >> 3 & 3)) {
		int sub = type >> 5 & 3; m17_gnss_t g;
		if (sub == 1 && m17_gnss_decode(l + 14, &g)) { m17.gps = g; m17.gps_seq++; }
		else if (sub == 0) m17_text_add(&meta_txt, l + 14);
	}
}
static void frame(const int8_t *s, int n)
{
	uint8_t lich[6], data[16]; uint16_t fn;
	m17.frames++;
	soft_rel = fsk4_rel_of(s + 8);		// (EA7JRS: soft decision)
	int r = m17_decode_stream(s + 8, lich, &fn, data);
#ifdef M17_TEST
	{ extern void m17_test_data(int r, const uint8_t *d); m17_test_data(r, data); }	// (tests/dig_air_test.c)
#endif
	soft_rel = 0;
	if (r & 2) {
		int cnt = lich[5] >> 5;
		if (cnt < 6) { memcpy(lsf_rx + 5 * cnt, lich, 5); lich_have |= (uint8_t)(1 << cnt); m17.lich_ok++; }
		if (lich_have == 0x3F) {
			uint16_t c = m17_crc(lsf_rx, 28);
			if (lsf_rx[28] == (uint8_t)(c >> 8) && lsf_rx[29] == (uint8_t)c) lsf_apply(lsf_rx);
			lich_have = 0;
		}
	}
	if (!(r & 1)) { m17.bad++; fn_run = 0; return; }
	// Noise can pass the sync and the Viterbi now and then: a real stream counts its frames up one by one, so
	// nothing is played (and no call shows) until three frames in a row have numbers that follow on
	if ((fn & 0x7FFF) == ((fn_prev + 1) & 0x7FFF)) { if (fn_run < 8) fn_run++; } else fn_run = 0;
	fn_prev = fn & 0x7FFF;
	if (fn_run < 2 && !m17.active) return;
	m17.fn = fn; m17.active = 1; last_frame_t = board_ticks();
	if (vq_h - vq_t < VQ2) { memcpy(vq[vq_h % VQ2], data, 16); WX_SYNC(); vq_h++; }
	if (fn & 0x8000) { m17.active = 0; fn_run = 0; m17_rx_end(); }	// EOT: the call ends (below)
	(void)n;
}
// EA7JRS (Copyright (C) 2026 Manuel - EA7JRS): the LSF frame sent before the first stream frame (its sync 55F7, then
// the whole LSF): read when the first stream sync is found, the callsigns show at once (from the LICH they take six
// frames, 240 ms), and a good one proves the stream, so the voice plays from frame 0 (not from the third). The
// stream's sync is short (8 symbols), the LSF's is its upside down, and the hunt takes either polarity, so before the
// first stream frame a "sync" turns up now and then in the LSF frame or at its sync: one with the preamble
// (+3 -3 ...) anywhere in the 192 symbols before it is too early, and is passed over; the stream's comes later, with
// the LSF frame (and no preamble) before it
static int pre(const int8_t *s, int n)
{
	static const int8_t lsf_sync[8] = { 3, 3, 3, 3, -3, -3, 3, -3 };	// 55F7: dibits 01 01 01 01 11 11 01 11
	if (n != 192) return 0;
	int run = 0; for (int i = 0; i < 191; i++) { run = s[i] * s[i + 1] == -9 ? run + 1 : 0; if (run >= 32) return 1; }	// (the preamble)
	int bad = 0; for (int i = 0; i < 8; i++) bad += s[i] * lsf_sync[i] != 9;
	if (bad > 2) return 0;
	uint8_t l[30];
	if (!m17_decode_lsf(s + 8, l)) return 0;
	lsf_apply(l); m17.lsf_frames++;
	fn_prev = 0x7FFF; fn_run = 2;		// (the next frame, number 0, then plays)
	return 0;
}
static fsk4_cfg_t cfg = { 5, str_sync, 8, 192, frame, 0, 0, 1, 0, 0 };
void m17_start(void)
{
	memset(&m17, 0, sizeof m17); meta_txt.have = meta_txt.want = meta_txt.done = 0; meta_txt.text[0] = 0; lich_have = 0; vq_h = vq_t = 0; fn_prev = 0x7FFF; fn_run = 0;
	dec_take();
	fsk4_start(&cfg);
	fsk4_pre = pre; fsk4_pre_syms = 192;	// (EA7JRS: the LSF frame before the first stream frame)
}
void m17_samples(const int16_t *x, int n) { fsk4_samples(x, n); }
static int codec_ms10;
int m17_codec_ms(void) { return codec_ms10; }
void m17_poll(void)
{
	if (vq_h != vq_t && dvmem_owner != DV_M17) dec_take();	// (EA7JRS: another receiver had the RAM)
	while (vq_h != vq_t && voice_room()) {
		static int16_t pcm[160];
		if (voice_gated()) { WX_SYNC(); vq_t++; continue; }	// 1.7: another CAN
		for (int h = 0; h < 2; h++) {
			uint32_t t0 = board_ticks();
			codec2_hifi_3200_decode(&dec, pcm, vq[vq_t % VQ2] + 8 * h);
			codec_ms10 = (int)((board_ticks() - t0) / (TICK_MS / 10));
			voice_out(pcm);
			m17.voice++;
		}
		WX_SYNC(); vq_t++;
	}
	if (m17.active && board_ticks() - last_frame_t > 400u * TICK_MS) { m17.active = 0; fn_run = 0; m17_rx_end(); }
	voice_idle_check();	// 1.8: the speaker shuts 200 ms after the last frame
}

// ---- transmit: a preamble, the LSF, stream frames of two Codec 2 frames, the EOT ----
static struct CODEC2 enc;
static uint8_t lsf_tx[30];
#include "txq.h"
#define QN TXQ_N
#define q txq		// shared with the other digital transmitters (txq.h)
#define pend txpend
static volatile uint32_t q_head, q_tail, q_last;
static volatile uint32_t p_head, p_tail;
static uint8_t c2q[8][8]; static volatile uint32_t c_head, c_tail;
static int tfn, tcnt, tstate, twant_end;
static uint8_t sil[8];			// Codec 2 of silence, for a late microphone
static void push(const uint8_t *sym, int n) { for (int k = 0; k < n; k++) q[(q_head + (uint32_t)k) % QN] = sym[k]; WX_SYNC(); q_head += (uint32_t)n; }
void m17tx_start(const char *src, const char *dst, uint8_t can)
{	miclimit_reset(&tx_mic_lim, DIG_MIC_GAIN_Q8);
	m17_lsf(lsf_tx, src, dst, can);
	q_head = q_tail = q_last = 0; p_head = p_tail = 0; c_head = c_tail = 0;
	tfn = 0; tcnt = 0; tstate = 0; twant_end = 0;
	codec2_fixed_3200_init(&enc);
	{ static int16_t z[160]; static struct CODEC2 e2; codec2_fixed_3200_init(&e2); for (int i = 0; i < 3; i++) codec2_fixed_3200_encode(&e2, sil, z); }
	uint8_t s[192];
	for (int i = 0; i < 192; i++) s[i] = (uint8_t)(i & 1 ? 3 : 1);	// preamble: +3 -3 ... (before the LSF)
	push(s, 192);
	m17_frame_lsf(s, lsf_tx); push(s, 192);
}
void m17tx_pcm(const int16_t *x, int n)
{
	for (int i = 0; i < n; i++) pend[(p_head + (uint32_t)i) & 1023] = x[i];
	WX_SYNC(); p_head += (uint32_t)n;
	if (p_head - p_tail > 1024) p_tail = p_head - 1024;
}
void m17tx_stop(void) { twant_end = 1; }
void m17tx_poll(void)
{
	for (int ne = 0; ne < 2 && tstate == 0 && !twant_end && p_head - p_tail >= 160 && c_head - c_tail < 8; ne++) {	// 1.1.3: none after PTT up (as ysftx.c); 1.4: two a call when behind (Codec 2 is the slowest)
		static int16_t pcm[160];
		static int16_t raw[160]; for (int i = 0; i < 160; i++) raw[i] = pend[(p_tail + (uint32_t)i) & 1023]; miclimit_block(&tx_mic_lim, DIG_MIC_GAIN_Q8, raw, pcm, 160);
		WX_SYNC(); p_tail += 160;
		uint32_t t0 = board_ticks();
		codec2_fixed_3200_encode(&enc, c2q[c_head % 8], pcm);
		codec_ms10 = (int)((board_ticks() - t0) / (TICK_MS / 10));
		WX_SYNC(); c_head++;
	}
	if (tstate) return;
	uint32_t queued = q_head - q_tail;
	if (QN - queued > 2 * 192 && (c_head - c_tail >= 2 || queued < 2 * 144 || twant_end)) {
		uint8_t data[16], s[192];
		for (int h = 0; h < 2; h++) {
			if (c_head != c_tail) { memcpy(data + 8 * h, c2q[c_tail % 8], 8); WX_SYNC(); c_tail++; }
			else memcpy(data + 8 * h, sil, 8);
		}
		int last = twant_end && c_head == c_tail;
		m17_frame_stream(s, lsf_tx, tcnt, (uint16_t)(tfn | (last ? 0x8000 : 0)), data);
		push(s, 192);
		tfn = (tfn + 1) & 0x7FFF; tcnt = (tcnt + 1) % 6;
		if (last) {
			for (int i = 0; i < 24; i++) sync_syms(s + 8 * i, EOT);	// the EOT frame
			push(s, 192);
			while (q_head % 144) { q[q_head % QN] = (uint8_t)((q_head & 1) ? 3 : 1); WX_SYNC(); q_head++; }
			q_last = q_head; tstate = 1;
		}
	}
}
int m17tx_chunk(uint8_t out[36])
{
	if (q_head - q_tail < 144) return 0;
	for (int i = 0; i < 36; i++) {
		uint8_t b = 0;
		for (int j = 0; j < 4; j++) b = (uint8_t)(b << 2 | q[(q_tail + (uint32_t)(4 * i + j)) % QN]);
		out[i] = b;
	}
	WX_SYNC(); q_tail += 144;
	return q_last && q_tail >= q_last ? 2 : 1;
}
#ifdef M17_TEST
int golay_dec_t(uint32_t w, uint16_t *d) { return golay_dec(w, d); }
uint32_t golay_t(uint16_t d) { return golay(d); }
void m17_lsf_apply_t(const uint8_t *l) { lsf_apply(l); }	// (tests/m17_meta_test.c: the LSF read, without the demodulator)
void m17_rx_end_t(void) { m17_rx_end(); }	// (tests/m17_meta_test.c: the end-of-call cleanup EOT and the timeout share)
#endif
