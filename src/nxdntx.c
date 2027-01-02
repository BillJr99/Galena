// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: NXDN transmit (NXDN TS 1-B 4.1.3): preamble; the first frame (LICH RDCH / SACCH non-superframe / both
// halves FACCH1, the VCALL twice, SACCH IDLE); then superframes of four frames: SACCH carries a quarter of the VCALL
// each (structure 1/4 .. 4/4), four VCH of voice (at 9600 bit/s frames 2 and 4 are FACCH1 frames with the VCALL);
// the last frame carries TX_REL in FACCH1. Voice is the AMBE+2 frame the DMR side encodes.
#include "nxdntx.h"
#include "nxdnfec.h"
#include "digivoice.h"
#include "mini.h"

nxdntx_stats_t nxdntx_stats;
static nxdntx_cfg_t c;
static uint8_t vcall[10], rel[10];

// ---- symbols for the physical layer (4800/s) ----
#include "txq.h"
#include "mbe/miclimit.h"
static miclimit_t tx_mic_lim;
#define DIG_MIC_GAIN_Q8 511u	/* +6 dB, WaveX 1.8: 1.7's +12 dB was too hot for many microphones */
#define QN TXQ_N
#define q txq		// shared with the other digital transmitters (txq.h)
#define pend txpend
static volatile uint32_t q_head, q_tail, q_last;
static void push_frame(const uint8_t *f, int n)
{
	int rep = c.rate9600 ? 1 : 2;
	for (int k = 0; k < n; k++) for (int r = 0; r < rep; r++) { q[q_head % QN] = f[k]; WX_SYNC(); q_head++; }	// the symbol before the count that lets the slot take it (EA7JRS)
	nxdntx_stats.frames++;
}

// ---- voice frames ----
#define FQ 16
static uint8_t fq[FQ][9];
static volatile uint32_t f_head, f_tail;
static const uint8_t silence[9] = { 0xB9, 0xE8, 0x81, 0x52, 0x61, 0x73, 0x00, 0x2A, 0x6B };
static volatile uint32_t p_head, p_tail;
void nxdntx_pcm(const int16_t *x, int n)
{
	for (int i = 0; i < n; i++) pend[(p_head + (uint32_t)i) & 1023] = x[i];
	WX_SYNC(); p_head += (uint32_t)n;
	if (p_head - p_tail > 1024) p_tail = p_head - 1024;
}

static void msg(uint8_t *m, int type)
{
	memset(m, 0, 10);
	m[0] = (uint8_t)type;
	m[2] = (uint8_t)((c.group ? 1 : 4) << 5 | (type == 0x01 ? (c.rate9600 ? 2 : 0) : 0));
	m[3] = (uint8_t)(c.src >> 8); m[4] = (uint8_t)c.src;
	m[5] = (uint8_t)(c.dst >> 8); m[6] = (uint8_t)c.dst;
}

enum { S_PRE, S_HEAD, S_SF, S_END, S_DONE };
static int state, sf, want_end;
static uint8_t f[192];

static void sacch_part(int part, const uint8_t *m, int from)
{
	uint8_t in[4] = { NX_SR(part, c.ran), 0, 0, 0 };
	for (int i = 0; i < 18; i++) {
		int b = from + i, ib = 8 + i;
		if ((m[b >> 3] >> (7 - (b & 7))) & 1) in[ib >> 3] |= (uint8_t)(0x80 >> (ib & 7));
	}
	nx_sacch_put(f, in);
}

static void build(void)
{
	static const uint8_t idle[3] = { 0x10, 0, 0 };
	switch (state) {
	case S_PRE: {
		static const uint8_t pre[24] = { 1,1,3,3, 1,1,3,3, 1,1,3,3, 1,1,1,3, 1,3,1,1, 3,3,3,1 };	// 5F 5F 5F 57 75 FD
		push_frame(pre, 24);
		state = S_HEAD;
		return;
	}
	case S_HEAD: case S_END:
		memset(f, 0, sizeof f);
		nx_begin(f, NX_LICH(2, 0, 0, 0));		// RDCH, SACCH non-superframe, both halves FACCH1
		sacch_part(3, idle, 0);
		nx_facch1_put(f, 0, state == S_HEAD ? vcall : rel);
		nx_facch1_put(f, 1, state == S_HEAD ? vcall : rel);
		push_frame(f, 192);
		if (state == S_END) { state = S_DONE; return; }
		state = S_SF; sf = 0;
		return;
	case S_SF: {
		memset(f, 0, sizeof f);
		int facch_frame = c.rate9600 && (sf & 1);
		nx_begin(f, NX_LICH(2, 2, facch_frame ? 0 : 3, 0));
		sacch_part(sf, vcall, 18 * sf);
		if (facch_frame) { nx_facch1_put(f, 0, vcall); nx_facch1_put(f, 1, vcall); }
		else for (int v = 0; v < 4; v++) {
			const uint8_t *src = silence;
			if (f_head != f_tail) { src = fq[f_tail % FQ]; WX_SYNC(); f_tail++; nxdntx_stats.voice++; }
			else nxdntx_stats.silence++;
			nx_vch_put(f, v, src);
		}
		push_frame(f, 192);
		sf = (sf + 1) & 3;
		if (want_end && f_head == f_tail) state = S_END;
		return;
	}
	}
}

void nxdntx_start(const nxdntx_cfg_t *cfg)
{	miclimit_reset(&tx_mic_lim, DIG_MIC_GAIN_Q8);
	c = *cfg;
	q_head = q_tail = q_last = 0; f_head = f_tail = 0; p_head = p_tail = 0;
	memset(&nxdntx_stats, 0, sizeof nxdntx_stats);
	msg(vcall, 0x01); msg(rel, 0x08);
	state = S_PRE; want_end = 0;
	build(); build();				// the preamble and the first frame
}
void nxdntx_stop(void) { want_end = 1; }

void nxdntx_poll(void)
{
	for (int ne = 0; ne < 3 && state != S_DONE && !want_end && p_head - p_tail >= CODEC_FRAME && f_head - f_tail < FQ; ne++) {	// 20 ms blocks, up to three a call when behind (1.4; 1.1.3: none after PTT up, as ysftx.c)
	static int16_t pcm[CODEC_FRAME];
		static uint8_t bits[49];
		static int16_t raw[CODEC_FRAME]; for (int i = 0; i < CODEC_FRAME; i++) raw[i] = pend[(p_tail + (uint32_t)i) & 1023]; miclimit_block(&tx_mic_lim, DIG_MIC_GAIN_Q8, raw, pcm, CODEC_FRAME);
		WX_SYNC(); p_tail += CODEC_FRAME;
		codec_encode(pcm, bits);
		ambe_encode(bits, fq[f_head % FQ]);
		WX_SYNC(); f_head++;
	}
	if (state == S_DONE) return;
	uint32_t queued = q_head - q_tail;
	int per = c.rate9600 ? 192 : 384, need = c.rate9600 && (sf & 1) ? 0 : 4;	// symbols a frame; voice frames it takes
	if (QN - queued > (uint32_t)per && (f_head - f_tail >= (uint32_t)need || queued < 2 * 144 || state != S_SF || want_end))
		build();
	if (state == S_DONE && !q_last) {		// pad to a whole slot with the deviation pattern
		while (q_head % 144) { q[q_head % QN] = (uint8_t)((q_head & 2) ? 3 : 1); WX_SYNC(); q_head++; }
		q_last = q_head;
	}
}

int nxdntx_chunk(uint8_t out[36])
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
