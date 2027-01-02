// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: P25 Phase 1. A frame opens with the 24-symbol sync (5575F5FF77FF) and the NID (NAC 12 bits, DUID 4);
// voice comes in LDU1 / LDU2 (DUID 5 / A), 864 symbols, 180 ms, nine IMBE code words of 144 bits each. A code word:
// four Golay (23,12) words (the last three scrambled from the first's data), three Hamming (15,11) words (scrambled),
// seven plain bits; the 88 data bits go to the IMBE decoder.
#include "p25.h"
#include "board.h"
#include "p25_bits.h"
#include "fsk4.h"
#include "rf.h"
#include "voice.h"
#include "imbe/imbe_state.h"
#include "mini.h"
#include "p25fec.h"
#include "conceal.h"
#include "golay23_tab.h"

p25_state_t p25;
// A trunked call joined through a grant update, which doesn't say whether it is encrypted, was played
// until its first good link control: a chirp now and then. On a trunked system nothing is played
// before the call has said it; after three frames without a word (a weak signal) it plays, as before.
static uint8_t trunked;
void p25_trunked(int on) { trunked = (uint8_t)(on != 0); }
int p25_unsure(void) { return trunked && !p25.known && p25.unk <= 3; }
static const int8_t fs[24] = { 3,3,3,3,3,-3,3,3,-3,-3,3,3,-3,-3,-3,-3,3,-3,3,-3,-3,-3,-3,-3 };	// 5575F5FF77FF

#define NVF 27			// three LDUs
static int16_t vf[NVF][8];
static uint8_t vf_e0[NVF], vf_et[NVF];	// 1.4: the errors corrected in u0, and in the whole code word
static uint8_t vf_enc[NVF];		// 1.7 (#178): the frame came in an encrypted call (decided as it came in)
conceal_t p25_conceal;
uint32_t p25_vf_drop, p25_dec_us;	// 1.1.2 diag: frames dropped (decoder behind), slowest decode in us		// IMBE parameter vectors waiting for the decoder
static volatile uint32_t vf_head, vf_tail;

static uint32_t par23(uint32_t d)
{
	uint32_t r = (d & 0xFFF) << 11;
	for (int b = 22; b >= 11; b--) if (r & (1u << b)) r ^= 0xC75u << (b - 11);
	return r & 0x7FF;
}
static int ones(uint32_t v) { int n = 0; while (v) { v &= v - 1; n++; } return n; }
// 1.4: Golay (23,12) is a perfect code: every word is within three bits of one code word, so a word with four or more
// errors "decodes" to a wrong one without a sign. What tells a damaged frame is how many bits were corrected (ne gets
// them): the frame repeat rules (conceal.c) work on those counts, as the standard's decoders do
static int g3;		// Golay words corrected by three bits in the code word being decoded (see cw_decode)
static uint32_t golay23(uint32_t cw, int *ne)	// up to three errors corrected; the data (12 bits)
{
	// EA7JRS: the error pattern straight from the syndrome (golay23_tab.h): it tried up to 298 patterns a word
	uint32_t d = (cw >> 11) & 0xFFF, e = golay23_err[(cw & 0x7FF) ^ par23(d)];
	int w = ones(e);
	*ne += w; if (w == 3) g3++;
	return ((cw ^ e) >> 11) & 0xFFF;
}
// EA7JRS: soft decision (Chase): r[b] is how sure bit b is (fsk4.c, 0..15, 5 a clean symbol's). The four least sure
// bits are tried both ways, each try decoded, and the code word that needs the least sureness changed is kept. A word
// that comes out wrong by hard decision (four or more errors) often comes out right this way. Errors counted for the
// repeat rules: the bits changed that were sure (P25_SURE or more); a word changed in three or more sure bits is damaged
#ifndef P25_SURE
#define P25_SURE 3
#endif
#ifndef P25_MAXM
#define P25_MAXM 8
#endif
static uint32_t golay23s(uint32_t y, const uint8_t *r, int *ne)
{
	if (!r) return golay23(y, ne);
	int lb[4] = { 0, 1, 2, 3 };
	for (int i = 0; i < 4; i++) for (int j = i + 1; j < 4; j++) if (r[lb[j]] < r[lb[i]]) { int t = lb[i]; lb[i] = lb[j]; lb[j] = t; }
	for (int b = 4; b < 23; b++) if (r[b] < r[lb[3]]) {	// keep lb sorted, least sure first
		int k = 3; while (k > 0 && r[b] < r[lb[k - 1]]) { lb[k] = lb[k - 1]; k--; } lb[k] = b;
	}
	uint32_t best = y; int bm = 1 << 30;
	for (int t = 0; t < 16; t++) {
		uint32_t z = y;
		for (int k = 0; k < 4; k++) if (t >> k & 1) z ^= 1u << lb[k];
		uint32_t c = z ^ golay23_err[(z & 0x7FF) ^ par23((z >> 11) & 0xFFF)];
		uint32_t dif = c ^ y; int m = 0;
		while (dif) { int b = __builtin_ctz(dif); m += r[b] + 1; dif &= dif - 1; }
		if (m < bm) { bm = m; best = c; }
	}
	uint32_t dif = best ^ y; int sure = 0;
	while (dif) { int b = __builtin_ctz(dif); if (r[b] >= P25_SURE) sure++; dif &= dif - 1; }
	*ne += sure; if (sure >= 3 || bm > P25_MAXM) g3++;
	return (best >> 11) & 0xFFF;
}
static uint32_t pn(uint32_t *p, int n)	// the scrambling sequence, n bits
{
	uint32_t v = 0;
	for (int i = 0; i < n; i++) { *p = (173u * *p + 13849u) & 0xFFFF; v = v << 1 | (*p >> 15); }
	return v;
}
// Hamming (15,11): data in bits 14..4, parity in 3..0; each parity bit covers the data bits of its row
static const uint16_t hgen[4] = { 0x7F08, 0x78E4, 0x66D2, 0x55B1 };
static int ham_votes;		// > 0: syndromes agree with clean Golay words, so correcting is safe (see codeword())
static uint32_t ham_syn(uint32_t w)
{
	uint32_t s = 0;
	for (int r = 0; r < 4; r++) s = s << 1 | (uint32_t)(ones(w & hgen[r]) & 1);
	return s;
}
static uint32_t ham_fix(uint32_t w, int *ne)	// one bit corrected: the bit whose column matches the syndrome
{
	uint32_t s = ham_syn(w);
	if (s) (*ne)++;
	if (!s || ham_votes <= 0) return w >> 4;
	for (int b = 0; b < 15; b++) {
		uint32_t col = 0;
		for (int r = 0; r < 4; r++) col = col << 1 | ((hgen[r] >> b) & 1);
		if (col == s) { w ^= 1u << b; break; }
	}
	return w >> 4;
}
static uint32_t take(const uint8_t *cw, int a, int b) { uint32_t v = 0; for (int i = a; i < b; i++) v = v << 1 | cw[i]; return v; }

// One IMBE code word (144 bits in order: u0 Golay, u1-u3 Golay scrambled, u4-u6 Hamming scrambled, u7 plain) to the
// vocoder's u0..u7; e0 gets the errors corrected in u0, et all of them. YSF VW (ysf.c) uses it too.
static const uint8_t *rel23(const uint8_t *rel, int a, uint8_t *r)	// the sureness of cw[a..a+22], by bit number
{
	if (!rel) return 0;
	for (int b = 0; b < 23; b++) r[b] = rel[a + 22 - b];
	return r;
}
static void cw_decode(const uint8_t *cw, const uint8_t *rel, int16_t *v, int *e0, int *et)
{
	int n0 = 0, n = 0;
	uint8_t r[23];
	g3 = 0;
	uint32_t u0 = golay23s(take(cw, 0, 23), rel23(rel, 0, r), &n0);
	uint32_t p = u0 << 4;
	uint32_t u1 = golay23s(take(cw, 23, 46) ^ pn(&p, 23), rel23(rel, 23, r), &n);
	uint32_t u2 = golay23s(take(cw, 46, 69) ^ pn(&p, 23), rel23(rel, 46, r), &n);
	uint32_t u3 = golay23s(take(cw, 69, 92) ^ pn(&p, 23), rel23(rel, 69, r), &n);
	uint32_t h4 = take(cw, 92, 107) ^ pn(&p, 15), h5 = take(cw, 107, 122) ^ pn(&p, 15), h6 = take(cw, 122, 137) ^ pn(&p, 15);
	// A safety net for the parity table: on code words whose Golay words were clean (a good signal), the Hamming
	// syndromes should be zero too. If they mostly aren't, the table doesn't match the air and correcting would add
	// errors, so it stays off; votes go up and down with what clean code words show.
	if (!n0 && !n) {
		int z = !ham_syn(h4) + !ham_syn(h5) + !ham_syn(h6);
		if (z == 3 && ham_votes < 20) ham_votes++;
		else if (z == 0 && ham_votes > -20) ham_votes -= 2;
	}
	int nh = 0;
	v[0] = (int16_t)u0; v[1] = (int16_t)u1; v[2] = (int16_t)u2; v[3] = (int16_t)u3;
	v[4] = (int16_t)ham_fix(h4, &nh); v[5] = (int16_t)ham_fix(h5, &nh); v[6] = (int16_t)ham_fix(h6, &nh);
	v[7] = (int16_t)take(cw, 137, 144);
	if (ham_votes <= 0) nh = 0;		// (the table unproven: its syndromes say nothing)
	// 1.4: four or more errors in a Golay word come out as a wrong word "corrected" by three (or fewer) bits; a word
	// corrected by three is taken as damaged, so the frame repeats (with a good signal that is rare: ~1 frame in 30 at
	// 2 % bit errors). Reported as e0 2, the standard's repeat test
	*e0 = g3 && n0 < 2 ? 2 : n0; *et = n0 + n + nh;
}
int p25_codeword_vector(const uint8_t *cw, int16_t *v, int *e0) { int a = 0, t = 0; cw_decode(cw, 0, v, &a, &t); if (e0) *e0 = a; return t; }
static void codeword(const uint8_t *cw, const uint8_t *rel)
{
	int e0 = 0, et = 0;
	int16_t t[8];
	cw_decode(cw, rel, t, &e0, &et);
#ifdef P25_AIRTEST
	{ void p25_airtest_cw(const int16_t *v, int e0, int et); p25_airtest_cw(t, e0, et); }	// tests/p25_air_test.c (EA7JRS)
#endif
	if (e0 >= 2 || et >= 10) p25.bad++;
	if (vf_head - vf_tail >= NVF) { p25_vf_drop++; return; }	// diag: the decoder fell behind
	memcpy(vf[vf_head % NVF], t, sizeof t);
	vf_e0[vf_head % NVF] = (uint8_t)e0; vf_et[vf_head % NVF] = (uint8_t)et; vf_enc[vf_head % NVF] = (uint8_t)(p25_encrypted() || p25_unsure());
	WX_SYNC(); vf_head++;
	p25.voice++;
}

// The LDU bits that are neither the sync / NID, status symbols nor voice: 240 bits of 24 hex words (each a Hamming
// (10,6) word: 6 data bits, then 4 parity), then 32 bits of low-speed data. The hex words are an RS (24,12,13) code
// (LDU1) or RS (24,16,9) (LDU2) over GF(64). Only clean blocks are taken: the RS syndromes must all be zero (data bits
// as received, Hamming not used), so a noisy LC shows nothing rather than a wrong talkgroup.
static uint16_t lc_pos[240];
#if defined(P25_AIRTEST)
const uint16_t *p25_test_lc_pos(void) { return lc_pos; }
#endif
// (EA7JRS: the frame's bits, the header's and lc_init's marks in the shared digital voice RAM, dvmem.h: scratch, each
// call fills what it reads)
#define DVMEM_STORAGE
#include "dvmem.h"
_Static_assert(1728 + 720 <= DVMEM_N, "dvmem");
static uint8_t *p25_scratch(void) { dvmem_owner = DV_P25; return dvmem; }
static uint8_t gexp[126], glog[64];
static void lc_init(void)
{
	uint8_t *used = p25_scratch();
	memset(used, 0, 1728);
	for (int i = 0; i < 114; i++) used[i] = 1;
	for (int i = 70; i < 1728; i += 72) used[i] = used[i + 1] = 1;
	for (int v = 0; v < 9; v++) for (int i = 0; i < 144; i++) used[voice_codeword_bits[v][i]] = 1;
	int n = 0;
	for (int i = 0; i < 1728 && n < 240; i++) if (!used[i]) lc_pos[n++] = (uint16_t)i;
	int x = 1;					// GF(64), x^6 + x + 1
	for (int i = 0; i < 63; i++) { gexp[i] = gexp[i + 63] = (uint8_t)x; glog[x] = (uint8_t)i; x <<= 1; if (x & 64) x ^= 0x43; }
}
static int rs_clean(const uint8_t *w, int nroots)	// all syndromes zero, w[0] the highest power
{
	for (int r = 1; r <= nroots; r++) {
		int acc = 0;
		for (int j = 0; j < 24; j++) {		// Horner: acc = acc * a^r + w[j]
			if (acc) acc = gexp[(glog[acc] + r) % 63];
			acc ^= w[j];
		}
		if (acc) return 0;
	}
	return 1;
}
static void link_data(const uint8_t *bits, int ldu1)
{
	uint8_t w[24];
	for (int j = 0; j < 24; j++) { uint8_t v = 0; for (int b = 0; b < 6; b++) v = (uint8_t)(v << 1 | bits[lc_pos[10 * j + b]]); w[j] = v; }
	if (!rs_clean(w, ldu1 ? 12 : 8)) {	// either power order (the data words are sent first both ways)
		uint8_t r[24];
		for (int j = 0; j < 24; j++) r[j] = w[23 - j];
		if (!rs_clean(r, ldu1 ? 12 : 8)) { p25.lc_bad++; return; }
	}
	uint8_t d[12];					// the data words' bits as bytes
	int nd = ldu1 ? 12 : 16;
	uint32_t acc = 0; int nb = 0, k = 0;
	for (int j = 0; j < nd && k < 12; j++) { acc = acc << 6 | w[j]; nb += 6; while (nb >= 8 && k < 12) { d[k++] = (uint8_t)(acc >> (nb - 8)); nb -= 8; } }
	if (ldu1) {
		uint8_t lcf = d[0];
		// 1.7 (#178): the service options' "protected" bit (0x40) says the call is encrypted from its first LDU1,
		// before the LDU2 with the algorithm: its voice was played as loud noise until then. Only the two standard
		// voice formats (MFID 0 or 1) count
		if ((lcf == 0x00 || lcf == 0x03) && d[1] <= 1) { p25.prot = (d[2] & 0x40) != 0; p25.known = 1; }
		if (lcf == 0x00) {			// group voice: LCF, MFID, options, reserved, talkgroup (16), source (24)
			p25.tg = (uint16_t)(d[4] << 8 | d[5]); p25.group = 1;
		} else if (lcf == 0x03) {		// unit to unit: LCF, MFID, options, target (24), source (24)
			p25.tg = 0; p25.dst = (uint32_t)d[3] << 16 | d[4] << 8 | d[5]; p25.group = 0;
		}
		// the name belongs to the caller: a lost terminator and another radio keying up on the same channel
		// names a new source, and the old name must go until the new caller's own message comes. A block with
		// no source (0) is not a caller, so the owner stays the last nonzero one and the name still clears
		// when that changes.
		uint32_t src = (uint32_t)d[6] << 16 | d[7] << 8 | d[8];
		if (src && src != p25.src) { p25.name[0] = 0; p25.lsd_n = 0; p25.lsd_duid = 0; }
		if (src) p25.src = src;
		p25.lc_ok++;
	} else {					// MI (72), algorithm (8), key (16): 0x80 is clear
		p25.known = 1; p25.alg = d[9]; p25.key = (uint16_t)(d[10] << 8 | d[11]);
		p25.es_ok++;
	}
}

static uint16_t info_air(uint16_t i);	// (defined with the frame's head, below)

// ---- the caller's name in the low speed data (a Phase 1 call) ----
// Every LDU carries two low speed data octets, each in a (16,8,5) cyclic code word, and in the order sent
// (LDU1, LDU2, ...) they are a byte stream. A radio may repeat a 12-octet message in it: 02 08, eight ASCII
// characters padded with spaces, and two check octets (fec_lsd_name_check). The message is not from a published
// standard: it was learned from the air by lyra XE1POC and is ported from RadioFoundry's n2ugs-cps p25_lsd.c
// (MIT, The RadioFoundry Authors and lyra XE1POC, firmware-source 9240b786c).
static int lsd_octet(const uint8_t *bits, int at)	// the code word at information bit at; its octet, or -1
{
	uint16_t cw = 0;
	for (int b = 0; b < 16; b++) cw = (uint16_t)(cw << 1 | bits[info_air((uint16_t)(at + b))]);
	int best = 99, d = 0;
	for (int v = 0; v < 256; v++) {				// distance 5: at most one word within two
		uint16_t x = (uint16_t)(fec_lsd((uint8_t)v) ^ cw);
		int n = 0; while (x) { x &= x - 1; n++; }
		if (n < best) { best = n; d = v; }
	}
	return best <= 2 ? d : -1;
}
// One octet of the stream into the collector. A message may start at any octet, so the search goes octet by octet.
// 1: a whole copy's check octets held and p25.name is now that name.
static int lsd_name_octet(uint8_t b)
{
	if (p25.lsd_n >= 2) {
		int i = p25.lsd_n - 2;
		if (i < LSD_NAME_MAX && (b < 0x20 || b > 0x7E)) { p25.lsd_n = b == 0x02 ? 1 : 0; return 0; }
		p25.lsd_b[i] = b;
		if (++p25.lsd_n < LSD_NAME_BYTES) return 0;
		p25.lsd_n = 0;
		uint8_t k[2];
		fec_lsd_name_check(p25.lsd_b, k);
		if (k[0] != p25.lsd_b[LSD_NAME_MAX] || k[1] != p25.lsd_b[LSD_NAME_MAX + 1]) return 0;
		int len = LSD_NAME_MAX;
		while (len > 0 && p25.lsd_b[len - 1] == ' ') len--;
		if (!len) return 0;					// eight spaces: a radio with no name set
		if (strlen(p25.name) == (size_t)len && !memcmp(p25.name, p25.lsd_b, (size_t)len)) return 0;
		memcpy(p25.name, p25.lsd_b, (size_t)len);
		p25.name[len] = 0;
		return 1;
	}
	if (p25.lsd_n == 1 && b == 0x08) { p25.lsd_n = 2; return 0; }
	if (p25.lsd_n == 0 && b == 0x02) { p25.lsd_n = 1; return 0; }
	p25.lsd_n = b == 0x02 ? 1 : 0;
	return 0;
}
static void lsd_name(uint8_t duid, const uint8_t *bits)	// the two octets of this LDU, in the order sent
{
	if (duid == p25.lsd_duid) p25.lsd_n = 0;		// two LDUs of one kind: one was lost, the stream has a gap
	p25.lsd_duid = duid;
	int a = lsd_octet(bits, 1504), b = lsd_octet(bits, 1520);
	if (a < 0 || b < 0) { p25.lsd_n = 0; return; }	// an octet that failed its code: a gap
	lsd_name_octet((uint8_t)a);
	lsd_name_octet((uint8_t)b);
}

static uint8_t dibit(int8_t s) { return s == 3 ? 1 : s == 1 ? 0 : s == -1 ? 2 : 3; }
static void frame_(const int8_t *s, int n);
static void frame(const int8_t *s, int n) { uint32_t t0 = board_ticks(); frame_(s, n); p25_t_fec += board_ticks() - t0; }
static void frame_(const int8_t *s, int n)
{
	uint8_t *bits = p25_scratch();
#ifdef P25_DEBUG
	{ extern int printf(const char *, ...); for (int k = 0; k < 60; k++) printf("%d,", s[k]); printf("\n"); }
#endif
	for (int k = 0; k < 864; k++) { uint8_t d = dibit(s[k]); bits[2 * k] = d >> 1; bits[2 * k + 1] = d & 1; }
	p25.frames++;
#ifdef P25_DEBUG
	{ extern int printf(const char *, ...); uint64_t v = 0; for (int i = 0; i < 64; i++) v = v << 1 | bits[i]; printf("frame head %016llx\n", (unsigned long long)v); }
#endif
	uint16_t nac = (uint16_t)take(bits, 48, 60);
	uint8_t duid = (uint8_t)take(bits, 60, 64);
	// Mid-call, the frame type alternates LDU1 / LDU2. One bit off the expected one, with the NAC no more than two
	// bits off, is a noisy LDU (the NID's own BCH code isn't decoded); a clean terminator still ends the call.
	if (!p25.active && fsk4_next_ok && duid != 0x5 && duid != 0xA) {	// 864 symbols to the next sync: an LDU
		if (ones((uint32_t)(duid ^ 0x5)) <= 1 && duid != 0x7) duid = 0x5;
		else if (ones((uint32_t)(duid ^ 0xA)) <= 1) duid = 0xA;
	}
	if (p25.active && duid != 0x3 && duid != 0xF) {
		uint8_t want = p25.duid == 0x5 ? 0xA : 0x5;
		if (ones((uint32_t)(duid ^ want)) <= 1 && ones((uint32_t)(nac ^ p25.nac)) <= 2) { duid = want; nac = p25.nac; }
	}
	p25.nac = nac;
	p25.duid = duid;
	if (p25.duid != 0x5 && p25.duid != 0xA) {	// a header, a terminator, signalling: the head step handled it
		// (1.7, GitHub #178: at a call's end its encryption is forgotten, so the next call, clear, plays from its
		// first frame; the frames still queued keep their own mark, vf_enc)
		if (p25.duid == 0x3 || p25.duid == 0xF) { p25.active = 0; p25.prot = 0; p25.alg = 0x80; p25.known = p25.unk = 0; }
		return;
	}
	int was_active = p25.active;
	p25.ldus++; p25.active = 1;
	if (!was_active) { p25.name[0] = 0; p25.lsd_n = 0; p25.lsd_duid = 0; }	// a new call: no name yet
	link_data(bits, p25.duid == 0x5);
	lsd_name(p25.duid, bits);
	if (!p25.known && p25.unk < 9) p25.unk++;
	static uint8_t cw[144], cr[144];
	const uint8_t *sr = fsk4_rel_of(s);		// EA7JRS: each bit's sureness, for the soft Golay decoding
	for (int v = 0; v < 9; v++) {
		for (int i = 0; i < 144; i++) { uint16_t a = voice_codeword_bits[v][i]; uint8_t q = sr[a >> 1]; cw[i] = bits[a]; cr[i] = (uint8_t)(a & 1 ? q & 15 : q >> 4); }
#ifdef P25_HARD
		codeword(cw, 0);
#else
		codeword(cw, cr);
#endif
	}
	(void)n;
}

// ---- the frame's head: its type and length; a control channel's blocks ----
p25_trunk_t p25t;
void p25t_grant(uint32_t ch, uint16_t tg, uint32_t src, int full, uint8_t svc);
static uint16_t info_air(uint16_t i) { uint16_t k = i >> 1; return (uint16_t)(2 * (k + k / 35) + (i & 1)); }

// ---- patches (supergroups), receive only ----
// A patch is a supergroup that carries several talk groups' calls. Motorola's control channel announces one with
// MFID 0x90 opcodes 0-3, Harris's Phase 1 with MFID 0xA4 opcode 0x30 (the layouts after sm00Z's work on
// RadioFoundry, n2ugs-cps 00375ec35). A patch whose member list holds the channel's talk group (p25t.want_tg)
// is followed: a grant to its supergroup is taken as that member's call. Receive only.
#define P25_PATCHES 4
static void patch_set(uint16_t sg, uint16_t mbr)
{
	if (!sg || !mbr || mbr == sg || mbr != p25t.want_tg) return;
	for (int i = 0; i < P25_PATCHES; i++) if (p25t.patch[i].sg == sg) { p25t.patch[i].mbr = mbr; return; }
	for (int i = 0; i < P25_PATCHES; i++) if (!p25t.patch[i].sg) { p25t.patch[i].sg = sg; p25t.patch[i].mbr = mbr; return; }
	p25t.patch[0].sg = sg; p25t.patch[0].mbr = mbr;			// every place taken: replace the first
}
static void patch_drop(uint16_t sg)
{
	for (int i = 0; i < P25_PATCHES; i++) if (sg && p25t.patch[i].sg == sg) { p25t.patch[i].sg = 0; p25t.patch[i].mbr = 0; }
}
uint16_t p25t_patch_member(uint16_t sg)
{
	for (int i = 0; sg && i < P25_PATCHES; i++) if (p25t.patch[i].sg == sg) return p25t.patch[i].mbr;
	return 0;
}
static void patch_member_grant(uint16_t tg)			// a grant to the member itself ends its patch
{
	for (int i = 0; i < P25_PATCHES; i++) if (p25t.patch[i].sg && p25t.patch[i].mbr == tg) { p25t.patch[i].sg = 0; p25t.patch[i].mbr = 0; }
}
static uint16_t patch_word(const uint8_t *p) { return (uint16_t)(p[0] << 8 | p[1]); }
static void patch_block(const uint8_t *b)
{
	int op = b[0] & 0x3F;
	if (b[1] == 0xA4 && op == 0x30) {			// Harris: a group regrouping command
		uint8_t opts = b[2];
		uint16_t sg = patch_word(b + 3), tg = patch_word(b + 8);
		if (!(opts & 0x20)) { patch_drop(sg); return; }	// not active: the patch is over
		if (sg && (opts & 0x40)) patch_set(sg, tg);
		return;
	}
	if (b[1] != 0x90) return;
	switch (op) {
	case 0: case 1: {					// patch group add, delete: supergroup, three members
		uint16_t sg = patch_word(b + 2);
		for (int i = 0; i < 3; i++) {
			uint16_t tg = patch_word(b + 4 + 2 * i);
			if (!tg) continue;
			if (!op) { if (tg != sg) patch_set(sg, tg); }
			else if (tg == sg || tg == p25t_patch_member(sg)) { patch_drop(sg); return; }
		}
		break;
	}
	case 2:							// patch group voice channel grant
		p25t_grant(patch_word(b + 3), patch_word(b + 5), (uint32_t)b[7] << 16 | b[8] << 8 | b[9], 1, b[2]);
		break;
	case 3: {							// patch group voice channel update: channel and supergroup, twice
		uint16_t sg = patch_word(b + 4);
		p25t_grant(patch_word(b + 2), sg, 0, 0, 0);
		if (!p25t_patch_member(sg) && patch_word(b + 6)) p25t_grant(patch_word(b + 6), patch_word(b + 8), 0, 0, 0);
		break;
	}
	}
}

static void tsbk(const uint8_t *b)
{
	p25t.tsbks++;
	int op = b[0] & 0x3F;
	if (!(b[0] & 0x40) && (b[1] == 0x90 || (b[1] == 0xA4 && op == 0x30))) { patch_block(b); p25t.seen = 1; return; }
	if (b[1] > 1 || (b[0] & 0x40)) return;		// a manufacturer's own, or protected
	uint32_t a[8];
	for (int i = 0; i < 8; i++) a[i] = b[2 + i];
	uint64_t v = 0;
	for (int i = 0; i < 8; i++) v = v << 8 | a[i];	// the 64 argument bits
#define ARG(at, n) ((uint32_t)((v >> (64 - (at) - (n))) & ((1ULL << (n)) - 1)))
	switch (op) {
	case 0x00:					// group voice grant: options, channel, group, source
		p25t_grant(ARG(8, 16), (uint16_t)ARG(24, 16), ARG(40, 24), 1, (uint8_t)ARG(0, 8));
		patch_member_grant((uint16_t)ARG(24, 16));
		break;
	case 0x02:					// group voice grant update: two channels and groups
		p25t_grant(ARG(0, 16), (uint16_t)ARG(16, 16), 0, 0, 0);
		p25t_grant(ARG(32, 16), (uint16_t)ARG(48, 16), 0, 0, 0);
		patch_member_grant((uint16_t)ARG(16, 16));
		patch_member_grant((uint16_t)ARG(48, 16));
		break;
	case 0x03:					// the explicit form: the site's transmit channel
		p25t_grant(ARG(16, 16), (uint16_t)ARG(48, 16), 0, 0, (uint8_t)ARG(0, 8));
		patch_member_grant((uint16_t)ARG(48, 16));
		break;
	case 0x33: case 0x34: case 0x3D: {		// channel identifier: base (5 Hz), spacing (125 Hz)
		int id = (int)ARG(0, 4);
		p25t.base[id] = ARG(32, 32) * 5u;
		p25t.spacing[id] = ARG(22, 10) * 125u;
		p25t.idens |= (uint16_t)(1u << id);
		// the TDMA form's channel type: 0-2 are FDMA (Phase 1, 12.5 / 6.25 kHz), 3-5 TDMA (Phase 2), which this
		// radio can't receive. (Types 0 and 2 used to count as Phase 2 here: their grants were never followed)
		if (op == 0x33 && ARG(4, 4) >= 3) p25t.tdma |= (uint16_t)(1u << id); else p25t.tdma &= (uint16_t)~(1u << id);
		break;
	}
	case 0x3B:					// network status: WACN, system, the control channel
		p25t.wacn = ARG(8, 20); p25t.sysid = (uint16_t)ARG(28, 12);
		break;
	case 0x39: {					// secondary control channels: up to two, kept to try if this one goes
		uint32_t h1 = p25t_hz(ARG(16, 16)), h2 = p25t_hz(ARG(40, 16));
		if (h1) p25t.alt[0] = h1;
		if (h2 && h2 != h1) p25t.alt[1] = h2;
		break;
	}
	case 0x3A:					// RFSS status: system, RFSS, site
		p25t.sysid = (uint16_t)ARG(12, 12); p25t.rfss = (uint8_t)ARG(24, 8); p25t.site = (uint8_t)ARG(32, 8);
		break;
	}
#undef ARG
	p25t.seen = 1;
}
uint32_t p25t_hz(uint32_t ch)		// a channel number (identifier 4 bits, channel 12) to Hz, 0 if not known yet
{
	int id = (int)(ch >> 12) & 15;
	if (!(p25t.idens & (1u << id)) || !p25t.base[id]) return 0;
	return p25t.base[id] + (ch & 0xFFF) * p25t.spacing[id];
}
void p25t_grant(uint32_t ch, uint16_t tg, uint32_t src, int full, uint8_t svc)
{
	if (!tg) return;
	p25t.grants++;
	if (svc & 0x40) { p25t.enc++; return; }			// an encrypted call: nothing to hear, the receiver stays here
	if (p25t.tdma & (1u << ((ch >> 12) & 15))) { p25t.phase2++; p25t.phase2_tg = tg; return; }	// Phase 2: can't follow
	uint32_t hz = p25t_hz(ch);
	if (!hz) return;
	if (hz > rf_rx_max()) { p25t.oob++; p25t.oob_hz = hz; return; }	// 700 / 800 MHz: beyond this receiver (unless Wide receive)
	if (p25t.g_head - p25t.g_tail < 8) {
		p25t.g[p25t.g_head % 8].hz = hz; p25t.g[p25t.g_head % 8].tg = tg; p25t.g[p25t.g_head % 8].src = full ? src : 0;
		p25t.g_head++;
	}
}

static int head(const int8_t *sy, int n)
{
	uint8_t *hb = p25_scratch() + 1728;
	for (int k = 0; k < n && k < 360; k++) { uint8_t d = dibit(sy[k]); hb[2 * k] = d >> 1; hb[2 * k + 1] = d & 1; }
	// The NID through its BCH code: the nearest code word of the received NAC or the last good one with each frame
	// type (the code corrects 11 bits, so a nearest word that close is the one sent)
	uint64_t rx = 0;
	for (int i = 48; i < 112; i++) rx = rx << 1 | hb[info_air((uint16_t)i)];
	static const uint8_t duids[7] = { 0x0, 0x3, 0x5, 0x7, 0xA, 0xC, 0xF };
	uint16_t nacs[2] = { (uint16_t)(rx >> 52), p25.nac };
	int best = 99; uint8_t duid = 0xFF; uint16_t nac = nacs[0];
	for (int a = 0; a < 2; a++) for (int d = 0; d < 7; d++) {
		uint64_t x = rx ^ fec_nid(nacs[a], duids[d]);
		int n = 0; while (x) { x &= x - 1; n++; }
		if (n < best) { best = n; duid = duids[d]; nac = nacs[a]; }
	}
	if (best > 11) {			// not a P25 frame after all: hunt again
#ifndef P25_NO_FLYWHEEL
		// EA7JRS: but in a call, where the sync was found, a NID too noisy to read is most likely the next LDU (they
		// alternate, 180 ms apart): taken as one, so a burst of noise costs that frame's damaged words, not the
		// frame and the hunt after it. frame() still checks the type, and the voice goes through the repeat rules
		if (p25.active && (p25.duid == 0x5 || p25.duid == 0xA)) return 864;
#endif
		return 0;
	}
	p25.nid_fixed += best;
	if (best <= 6) p25.nac = nac;
	switch (duid) {
	case 0x5: case 0xA: return 864;
	case 0x0: return 396;
	case 0x3: p25.active = 0; p25.prot = 0; p25.alg = 0x80; return 72;	// 1.7 (#178): a terminator clears the call's encryption
	case 0xF: p25.active = 0; p25.prot = 0; p25.alg = 0x80; return 216;
	case 0x7: {					// a trunking signalling unit: up to three blocks
		int nb = 0;
		for (int k = 0; k < 3; k++) {
			uint8_t in[98], out[48], blk[12];
			uint16_t at = (uint16_t)(112 + 196 * k);
			for (int i = 0; i < 98; i++) in[i] = (uint8_t)(hb[info_air((uint16_t)(at + 2 * i))] << 1 | hb[info_air((uint16_t)(at + 2 * i + 1))]);
			tr_decode(in, out);
			for (int i = 0; i < 12; i++) blk[i] = (uint8_t)(out[4 * i] << 6 | out[4 * i + 1] << 4 | out[4 * i + 2] << 2 | out[4 * i + 3]);
			if (fec_crc_ccitt(blk, 10) != (uint16_t)(blk[10] << 8 | blk[11])) { p25t.bad++; break; }
			nb = k + 1;
			tsbk(blk);
			if (blk[0] & 0x80) break;		// the last block
		}
		if (!nb) return 0;
		return (56 + 98 * nb + 34) / 35 * 36;	// a unit is a whole number of 36-symbol groups
	}
	default: return 0;				// a data unit or noise: hunt for the next sync
	}
}

static const fsk4_cfg_t cfg = { 5, fs, 24, 864, frame, head, 360, 0, 1, 0 };	// (EA7JRS: integrate and dump)
int p25_encrypted(void) { return p25.prot || (p25.es_ok && p25.alg != 0x80); }
void p25_start(void) { memset(&p25, 0, sizeof p25); fec_init(); p25.alg = 0x80; ham_votes = 0; lc_init(); vf_head = vf_tail = 0; conceal_reset(&p25_conceal); imbe_init(); fsk4_start(&cfg); }
void p25_rx_reset(void) { fsk4_start(&cfg); p25.active = 0; p25.alg = 0x80; p25.prot = 0; p25.known = p25.unk = 0; p25.name[0] = 0; p25.lsd_n = 0; p25.lsd_duid = 0; vf_tail = vf_head; conceal_reset(&p25_conceal); }	// (the last call's encryption forgotten)	// a new frequency
// EA7JRS: where the P25 time goes (84 MHz ticks, for Radio check): the demodulator, the frames' codes, the vocoder
uint32_t p25_t_dem, p25_t_fec, p25_t_voc;
void p25_samples(const int16_t *x, int n)
{
	uint32_t t0 = board_ticks(), f0 = p25_t_fec;
	fsk4_samples(x, n);
	p25_t_dem += board_ticks() - t0 - (p25_t_fec - f0);
}
void p25_poll(void)
{
	for (int k = 0; k < 2 && vf_head != vf_tail && voice_room(); k++) {	// at most two 20 ms frames a call
		static int16_t pcm[160];
		uint32_t t0 = board_ticks();
		// 1.4: a damaged frame is not decoded (it squawks): the last good one plays again, up to three in a row, then
		// the voice mutes until good frames come (TIA-102.BABA's frame repeat and mute, conceal.c). Until 1.3.1 this
		// looked for Golay words "beyond correction", which a perfect code never shows, so bad frames played as noise
		int16_t *f = vf[vf_tail % NVF];
		if (voice_gated()) { WX_SYNC(); vf_tail++; continue; }	// 1.7: not for this channel (NAC, talk group)
		int what = conceal_imbe(&p25_conceal, f, vf_e0[vf_tail % NVF], vf_et[vf_tail % NVF]);
		// 1.5 (Discord): an encrypted call (no P25 keys here) is silence, not the noise its frames decode to
		if (what == CONCEAL_MUTE || vf_enc[vf_tail % NVF]) memset(pcm, 0, sizeof pcm); else imbe_decode(f, pcm);
		{ uint32_t dt = board_ticks() - t0, us = dt / 84u; if (us > p25_dec_us) p25_dec_us = us; p25_t_voc += dt; }
		voice_out(pcm);
		WX_SYNC(); vf_tail++;
	}
	voice_idle_check();
	if (!fsk4_locked()) p25.active = 0;
}
