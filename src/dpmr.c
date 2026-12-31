// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: dPMR conventional voice receive (ETSI TS 102 658; the layout first as DM32-nxdn-p25's receiver had it;
// updated in WaveX 1.7).
// 2400 symbols/s 4FSK; the frame sync FS2 (+3 +3 -3 -3 -3 -3 +3 -3 +3 -3 -3 +3) every 384 symbols, i.e. every two
// 80 ms frames: frames 1 and 3 of a superframe begin with it, 2 and 4 with the channel (colour) code. Each 192-symbol
// frame: those 12 symbols, the CCH (72 bits: six Hamming (12,8) words, interleaved, scrambled, CRC-7: dpmrfec.h), then
// four AMBE+2 voice frames of 72 bits, the same frames the DMR side decodes. 1.7: the header before the first
// superframe (FS1: both IDs at once) and the end frame after the last (FS3: the call is over) are read too.
#include "conceal.h"
static conceal_t dpmr_conceal;	// 1.4: frame repeat and mute (conceal.c)
#include "dpmr.h"
#include "dpmrfec.h"
#include "fsk4.h"
#include "digivoice.h"
#include "voice.h"
#include "mini.h"

dpmr_state_t dpmr;
static uint8_t dibit(int8_t s) { return s == 3 ? 1 : s == 1 ? 0 : s == -1 ? 2 : 3; }
static void pack(const int8_t *s, int n, uint8_t *b)	// symbols to bits, two a symbol
{
	for (int k = 0; k < n; k++) { if (!(k & 3)) b[k >> 2] = 0; b[k >> 2] |= (uint8_t)(dibit(s[k]) << (6 - 2 * (k & 3))); }
}

#define NVF 16
static uint8_t vf[NVF][9];
static volatile uint32_t vf_head, vf_tail;

// 1.5 (GitHub #83): the IDs. Each CCH carries 12 bits of one: frames 0 and 1 the called ID's high and low halves, frames
// 2 and 3 the caller's own ID's. Taken only from a CCH whose CRC is good, and shown once both halves of an ID are in
// (1.7: or at once from the header)
static uint16_t id_half[4]; static uint8_t id_have;
static void ids_clear(void) { id_have = 0; dpmr.id = dpmr.to = 0; dpmr.cc = -1; dpmr.fmt = 1; }
static void ids_set(int fn, uint32_t half)
{
	id_half[fn & 3] = (uint16_t)(half & 0xFFF);
	id_have |= (uint8_t)(1u << (fn & 3));
	if ((id_have & 3u) == 3u) dpmr.to = (uint32_t)id_half[0] << 12 | id_half[1];
	if ((id_have & 12u) == 12u) dpmr.id = (uint32_t)id_half[2] << 12 | id_half[3];
}
// The CCH (TS 102 658 5.2.1.1): 1 when good. Voice calls only: mode 0 voice or 1 voice with slow data, version 00
static int cch_get(const uint8_t *air, uint8_t d[6])
{
	return dpmr_decode(air, 6, 1, d) >= 0 && dpmr_crc7(d, 41) == (d[5] & 0x7F) && dpmr_field(d, 14, 3) <= 1 && !dpmr_field(d, 17, 2);
}
static int cch(const uint8_t *air, uint8_t *fn)	// (fn: the frame number, 0..3)
{
	uint8_t d[6];
	if (!cch_get(air, d)) return 0;
	*fn = (uint8_t)dpmr_field(d, 0, 2);
	dpmr.fmt = (uint8_t)dpmr_field(d, 19, 2);
	ids_set(*fn, dpmr_field(d, 2, 12));		// bits 2-13: this frame's half of an ID
	return 1;
}
static void cc_take(const int8_t *s)	// 1.7: the channel code, 12 symbols of +3 / -3 (one wrong is put right)
{
	uint32_t v = 0; int e;
	for (int k = 0; k < 12; k++) v = v << 2 | (s[k] < 0 ? 3u : 1u);
	int cc = dpmr_cc_find(v, &e);
	if (e <= 1) dpmr.cc = (int8_t)cc;
}
// 1.7: the header frame (4.2.2.1) ends where the first superframe's FS2 begins: the preamble, FS1, the header
// information (HI), the channel code, the HI again (read timed and levelled on FS1). A Communications_Start header
// (MT 0000, 5.2.1) has both IDs
static void header(void)
{
	int8_t s[156];					// FS1 24, HI 60, CC 12, HI 60 symbols
	if (!fsk4_span(s, -156, 156, dpmr_fs1, 24) || dpmr_sync_errs(s, dpmr_fs1, 24) > 3) return;
	for (int copy = 0; copy < 2; copy++) {
		uint8_t air[15], d[10];
		pack(s + (copy ? 96 : 24), 60, air);
		if (dpmr_decode(air, 10, 1, d) < 0 || dpmr_crc8(d, 72) != d[9]) continue;
		if (dpmr_field(d, 0, 4) || dpmr_field(d, 52, 3) > 1 || dpmr_field(d, 55, 2)) return;	// (not a voice call's)
		uint32_t to = dpmr_field(d, 4, 24), id = dpmr_field(d, 28, 24);
		ids_set(0, to >> 12); ids_set(1, to); ids_set(2, id >> 12); ids_set(3, id);
		dpmr.fmt = (uint8_t)dpmr_field(d, 57, 2);
		cc_take(s + 84);
		dpmr.heads++;
		return;
	}
}
// 1.7: the end frame (4.2.2.4): FS3, then the end information twice (7.7: three Hamming words, CRC-7). Looked for
// only where a superframe would begin (a call is whole superframes): channel code 28 is one symbol from FS3
static int end_frame(const int8_t *s)
{
	if (dpmr_sync_errs(s, dpmr_fs3, 12) > 2) return 0;
	for (int copy = 0; copy < 2; copy++) {
		uint8_t air[5], d[3];
		pack(s + 12 + 18 * copy, 18, air);
		if (dpmr_decode(air, 3, 0, d) >= 0 && dpmr_crc7(d, 17) == (d[2] & 0x7F)) return 1;
	}
	return 0;
}

static uint32_t seen_sync; static uint8_t bad_run;
static void frame(const int8_t *s0, int n)
{
	static uint8_t b[96];
	static int8_t rs[384];
	int8_t es[48];
	const int8_t *s = s0;
	if (n < 384) return;
	dpmr.frames++;
	if (fsk4_syncs != seen_sync) { seen_sync = fsk4_syncs; header(); }	// (the first frames since the lock)
	// 1.7: read again timed and levelled on the FS2 it begins with (fsk4_span: a weak signal's frames came out with a
	// fifth of their symbols wrong now and then); one that begins with FS3, on that
	if (dpmr_sync_errs(s0, dpmr_fs2, 12) <= 4 && fsk4_span(rs, 0, 384, dpmr_fs2, 12)) s = rs;
	if (end_frame(s0) || (dpmr_sync_errs(s0, dpmr_fs3, 12) <= 4 && fsk4_span(es, 0, 48, dpmr_fs3, 12) && end_frame(es))) {	// over: hunt for the next
		dpmr.ends++;
		if (dpmr.active) ids_clear();
		dpmr.active = 0;
		fsk4_resync();
		return;
	}
	pack(s, 384, b);
	for (int h = 0; h < 2; h++) {
		const uint8_t *f = b + 48 * h;
		uint8_t fn;
		if (!cch(f + 3, &fn)) {			// 1.7: in a call, its voice still plays (two frames at most: 160 ms); the
			dpmr.bad++;			// voice frames have their own FEC, and a frame beyond it is repeated or muted
			if (!dpmr.active || ++bad_run > 2) continue;
		} else {
			bad_run = 0;
			if (fn & 1) cc_take(s + 192 * h);	// (frames FN 1 and 3 begin with the channel code)
		}
		dpmr.active = 1;
		for (int v = 0; v < 4; v++) {
			if (vf_head - vf_tail >= NVF) break;
			memcpy(vf[vf_head % NVF], f + 12 + 9 * v, 9);
			WX_SYNC(); vf_head++;
			dpmr.voice++;
		}
	}
}

// 1.7: a sync just found must prove itself: the CCH after it (48 symbols in) has a good CRC, or a header ends right
// before it (its FS1 156 symbols back: the call's first superframe, its CCH damaged); else it was data that looked like
// FS2, and the hunt goes over again from just after it (fsk4.c). The header's 156 symbols are such data, and a lock
// taken in them held the receiver until three syncs were missed: the real FS2 went by, and the call's header and first
// superframes with it
static uint32_t ok_sync;
static int head(const int8_t *s, int n)
{
	uint8_t air[9], d[6];
	int8_t h[48], f1[24];
	(void)n;
	if (fsk4_syncs == ok_sync) return 384;		// (in a call: as before)
	pack(fsk4_span(h, 0, 48, dpmr_fs2, 12) ? h + 12 : s + 12, 36, air);	// (timed on the FS2 just found)
	if (!cch_get(air, d) && (!fsk4_span(f1, -156, 24, 0, 0) || dpmr_sync_errs(f1, dpmr_fs1, 24) > 2)) return -1;
	ok_sync = fsk4_syncs;
	return 384;
}
// (the head: 52 symbols, 48 used: the receive filter and the timing search look up to 4 past the CCH's last)
static const fsk4_cfg_t cfg = { 10, dpmr_fs2, 12, 384, frame, head, 52, 0, 0, 0 };
void dpmr_start(void) { vf_head = vf_tail = 0; conceal_reset(&dpmr_conceal); memset(&dpmr, 0, sizeof dpmr); ids_clear(); seen_sync = ok_sync = fsk4_syncs; bad_run = 0; fsk4_start(&cfg); }
void dpmr_samples(const int16_t *x, int n) { fsk4_samples(x, n); }
void dpmr_poll(void)
{
	for (int k = 0; k < 2 && vf_head != vf_tail && voice_room(); k++) {
		static uint8_t bits[49];
		static int16_t pcm[CODEC_FRAME];
		if (voice_gated()) { WX_SYNC(); vf_tail++; continue; }	// 1.7: not for this channel
		int e0 = 0, r = ambe_decode_e0(vf[vf_tail % NVF], bits, &e0);
		if (conceal_ambe(&dpmr_conceal, bits, r, e0) == CONCEAL_MUTE) memset(pcm, 0, sizeof pcm); else codec_decode(bits, pcm);	// 1.4
		voice_out(pcm);
		WX_SYNC(); vf_tail++;
	}
	voice_idle_check();
	if (!fsk4_locked()) { if (dpmr.active) ids_clear(); dpmr.active = 0; }	// (a new call's IDs from its own frames)
}
