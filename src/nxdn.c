// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: NXDN48. A frame is 192 symbols: FSW (10), LICH (8), SACCH (30), four VCH of 36 symbols (72 bits each).
// Everything after the FSW is scrambled on each dibit's high bit (X^9 + X^4 + 1). A VCH is the DMR AMBE+2 frame
// bit for bit. The LICH: RF channel type (2), functional channel (2), steal option (2), direction (1), even parity
// over the first four; each bit an outer symbol (0 = +3, 1 = -3).
#include "conceal.h"
static conceal_t nxdn_conceal;	// 1.4: frame repeat and mute (conceal.c)
#include "nxdn.h"
#include "fsk4.h"
#include "digivoice.h"
#include "voice.h"
#include "mini.h"
#include "nxdnfec.h"

nxdn_state_t nxdn;
extern const uint8_t *nx_soft_rel;	// (nxdnfec.c, EA7JRS: soft decision)
uint32_t nxdn_fec_ok;		// (EA7JRS: the frames whose SACCH or FACCH1 passed: the PC's air test counts them)
static const int8_t fsw[10] = { -3, 1, -3, 3, -3, -3, 3, 3, -1, 3 };	// CDF59
static uint8_t pn[182];

static uint8_t dibit(int8_t s) { return s == 3 ? 1 : s == 1 ? 0 : s == -1 ? 2 : 3; }	// 01 +3, 00 +1, 10 -1, 11 -3

#define NVF 16
static uint8_t vf[NVF][9];
static volatile uint32_t vf_head, vf_tail;

// 1.4: a call is on from a frame that proves itself (its LICH and a SACCH or FACCH1 with a good CRC) until TX_REL or
// two frames in a row that don't: noise frames that slipped through the sync search no longer play (the hiss after
// PTT up, and the stray RAN / talk group / ID shown with nothing on the air: GitHub video IMG_0036)
static int call_on, call_bad, released, vcall_now;
static uint8_t ran_heard;	// shown once a call is on (a RAN from a lone SACCH of noise was shown before)
static void call_msg(const uint8_t *m)	// VCALL (0x01) or TX_REL (0x08): source and destination
{
	int t = m[0] & 0x3F;
	if (t != 0x01 && t != 0x08) return;
	if (t == 0x08 && !call_on) return;	// (a release with no call: nothing to end, nothing to show)
	if (t == 0x01) vcall_now = 1;
	nxdn.src = (uint16_t)(m[3] << 8 | m[4]);
	nxdn.dst = (uint16_t)(m[5] << 8 | m[6]);
	nxdn.group = (m[2] >> 5) == 1;
	nxdn.ids++;
	if (t == 0x08) { nxdn.active = 0; call_on = 0; released = 1; }
	else released = 0;
}
static void frame2(const int8_t *s, int n);
static void frame(const int8_t *s, int n) { nx_soft_rel = fsk4_rel_of(s); frame2(s, n); nx_soft_rel = 0; }
static void frame2(const int8_t *s, int n)
{
	static uint8_t bits[384];
	nxdn.frames++;
	for (int k = 0; k < 192; k++) {
		uint8_t d = dibit(s[k]);
		uint8_t hi = (uint8_t)(d >> 1), lo = d & 1;
		if (k >= 10) hi ^= pn[k - 10];
		bits[2 * k] = hi; bits[2 * k + 1] = lo;
	}
	uint8_t l[8];
	int inner = 0;
	for (int k = 0; k < 8; k++) { l[k] = bits[2 * (10 + k)]; inner += !bits[2 * (10 + k) + 1]; }	// the high bit of each LICH symbol
	int par = (l[0] + l[1] + l[2] + l[3]) & 1;
	// 1.4: the LICH's symbols are all outer ones (+3 or -3: the low bit 1; one may slip on a weak signal); with the
	// parity alone half of all noise passed. In a call, one damaged LICH doesn't end it: the frame is taken as the
	// call's frames are (voice in all four VCH), and the voice FEC and the frame repeat rules deal with it
	static uint8_t last_l[8];
	if (par != l[7] || inner > 1) {
		nxdn.bad_lich++;
		if (!call_on || ++call_bad >= 2) { if (call_on) { call_on = 0; nxdn.active = 0; } return; }
		memcpy(l, last_l, 8);
		goto voice;
	}
	if (call_on) memcpy(last_l, l, 8);
	int proven = 0;			// this frame's SACCH or a FACCH1 passed its CRC
	vcall_now = 0;
	// who is calling: the VCALL in FACCH1 (a call's first frame) or across a superframe's four SACCH parts
	{
		static uint8_t fr[192];
		for (int k = 0; k < 192; k++) fr[k] = dibit(s[k]);
		int usc0 = l[2] << 1 | l[3], opt0 = l[4] << 1 | l[5];
		uint8_t m[10];
		for (int h = 0; h < 2; h++) {
			int is_facch = h == 0 ? !(opt0 & 2) : !(opt0 & 1);
			if (is_facch && nx_facch1_get(fr, h, m) == 0) { proven = 1; call_msg(m); }
		}
		uint8_t sa[4];
		if ((usc0 == 0 || usc0 == 3) && nx_sacch_get(fr, sa) == 0) { proven = 1; ran_heard = sa[0] & 0x3F; }	// (a single SACCH: the RAN)
		if (usc0 == 2 && nx_sacch_get(fr, sa) == 0) {
			int part = 3 - (sa[0] >> 6);
			proven = 1;
			ran_heard = sa[0] & 0x3F;
			static uint8_t sm[10]; static int have;
			if (part == 0) { memset(sm, 0, sizeof sm); have = 0; }
			for (int i = 0; i < 18; i++) {
				int b = 18 * part + i, ib = 8 + i;
				if ((sa[ib >> 3] >> (7 - (ib & 7))) & 1) sm[b >> 3] |= (uint8_t)(0x80 >> (b & 7));
			}
			have |= 1 << part;
			if (part == 3 && have == 15) call_msg(sm);
		}
	}
	if (proven) nxdn_fec_ok++;		// (EA7JRS: the frames whose SACCH or FACCH1 passed: the PC's air test counts them)
	int rf = l[0] << 1 | l[1], usc = l[2] << 1 | l[3], opt = l[4] << 1 | l[5];
	if (rf == 0 && usc == 0) {		// a trunked site's control channel (RCCH, outbound CAC): voice assignments
		static uint8_t fr[192], c[20];
		for (int k = 0; k < 192; k++) fr[k] = dibit(s[k]);
		if (nx_cac_get(fr, c) == 0) {
			const uint8_t *m = c + 1;	// after SR
			nxdn.cac_ok++; nxdn.ran = c[0] & 0x3F;
			if ((m[0] & 0x3F) == 0x04 && nxdn.gq_h - nxdn.gq_t < 4) {	// VCALL_ASSGN
				nxdn_grant_t *g = &nxdn.gq[nxdn.gq_h % 4];
				g->group = (m[2] >> 5) == 1; g->src = (uint16_t)(m[3] << 8 | m[4]); g->dst = (uint16_t)(m[5] << 8 | m[6]);
				g->chan = (uint16_t)((m[7] & 3) << 8 | m[8]); g->ofn = (uint16_t)(m[8] << 8 | m[9]);
				nxdn.gq_h++;
			}
		} else nxdn.cac_bad++;
		return;
	}
	if (rf != 2 || usc == 1) return;	// conventional voice (RDCH), not data
	// a call starts with its VCALL (FACCH1, CRC 12, or all four SACCH parts); it goes on with any frame whose CRC passes
	if (vcall_now) { call_on = 1; call_bad = 0; released = 0; }
	else if (proven && call_on) call_bad = 0;
	else if (call_on && ++call_bad >= 2) call_on = 0;
	nxdn.active = (uint8_t)call_on;
	if (call_on) { nxdn.ran = ran_heard; memcpy(last_l, l, 8); }
	if (!call_on) return;			// (noise, or what follows a TX_REL)
voice:
	rf = l[0] << 1 | l[1]; usc = l[2] << 1 | l[3]; opt = l[4] << 1 | l[5];
	for (int v = 0; v < 4; v++) {
		int voice = v < 2 ? (opt & 2) : (opt & 1);
		if (!voice || usc == 0) continue;	// a FACCH1 in this half, or a call's first / last frame
		if (vf_head - vf_tail >= NVF) break;
		uint8_t *f = vf[vf_head % NVF];
		memset(f, 0, 9);
		int base = 2 * (48 + 36 * v);
		for (int i = 0; i < 72; i++) if (bits[base + i]) f[i >> 3] |= (uint8_t)(0x80 >> (i & 7));
		WX_SYNC(); vf_head++;
		nxdn.voice++;
	}
	(void)n;
}

static fsk4_cfg_t cfg = { 10, fsw, 10, 192, frame, 0, 0, 0, 0, 0 };	// sps 10: 4800 bit/s; 5: 9600

void nxdn_start_rate(int r9600) { cfg.sps = r9600 ? 5 : 10; cfg.rrc5 = r9600 ? 2 : 0; nxdn_start(); }	// (EA7JRS: 9600 with its RRC)
void nxdn_start(void)
{
	uint8_t st[9] = { 0, 1, 1, 1, 0, 0, 1, 0, 0 };	// the scrambler: shift right, out the last, fed back last ^ bit 4
	for (int i = 0; i < 182; i++) {
		pn[i] = st[8];
		uint8_t fb = st[8] ^ st[4];
		for (int k = 8; k > 0; k--) st[k] = st[k - 1];
		st[0] = fb;
	}
	vf_head = vf_tail = 0; conceal_reset(&nxdn_conceal); call_on = call_bad = released = vcall_now = 0; ran_heard = 0;
	memset(&nxdn, 0, sizeof nxdn);
	fsk4_start(&cfg);
}
void nxdn_samples(const int16_t *x, int n) { fsk4_samples(x, n); }

void nxdn_poll(void)
{
	while (vf_head != vf_tail && voice_room()) {
		static uint8_t b[49];
		static int16_t pcm[CODEC_FRAME];
		if (voice_gated()) { WX_SYNC(); vf_tail++; continue; }	// 1.7: not for this channel (RAN, group)
		int e0 = 0, r = ambe_decode_e0(vf[vf_tail % NVF], b, &e0);
		if (r < 0) nxdn.bad_frames++;
		if (conceal_ambe(&nxdn_conceal, b, r, e0) == CONCEAL_MUTE) memset(pcm, 0, sizeof pcm); else codec_decode(b, pcm);	// 1.4
		voice_out(pcm);
		WX_SYNC(); vf_tail++;
	}
	voice_idle_check();
	if (!fsk4_locked()) nxdn.active = 0;
}
