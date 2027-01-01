// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: P25 Phase 1 transmit units (TIA-102.BAAA-A). A unit is built as air bits, status symbols in place: an
// information bit i (counted without the status symbols) sits at air bit 2 (k + k / 35) + (i & 1), k = i / 2.
//   Header (396 symbols): sync, NID, 20 hex words (MI, MFID, ALGID, KID, TGID) + 16 of RS (36,20,17), each in a
//   Golay (18,6,8) word.
//   LDU1 / LDU2 (864): sync, NID, nine voice code words (p25_bits.h places them), six groups of four Hamming (10,6)
//   words: LC (RS 24,12,13) or encryption sync (RS 24,16,9), and the low speed data.
//   Terminator (72): sync, NID, zeros.
#include "p25tx.h"
#include "board.h"
#include "p25fec.h"
#include "p25_bits.h"
#include "imbe/imbe_state.h"
// 1.1.2: the voice encoder is RadioFoundry's full-rate encoder (MIT, src/mbe/imbe_enc.c on its MBE core): about 11x less
// work than the reference encoder, which took up to 40 ms of a 20 ms frame on this CPU, so half the frames went out as
// silence (robotic). Its mic chain too: +12 dB with a peak limiter (RadioFoundry's DM-32 MIC_PCM_DB, miclimit.h)
#include "mbe/imbe.h"
#include "mbe/mbe_est.h"
#include "mbe/miclimit.h"
static imbe_state_t enc_q; static mbe_est_state_t enc_est; static mbe_params_t enc_p; static int32_t enc_buf[MBE_BUF_WORDS];
static const imbe_enc_mem_t enc_mem = { &enc_q, &enc_est, &enc_p, enc_buf };
static miclimit_t mic_lim;
#define MIC_GAIN_Q8 1019u	/* +12 dB */
static void bytes_to_fv(const uint8_t *b, int16_t *fv)	// the 88 bits (u0..u3 12, u4..u6 11, u7 7) to the frame vector
{
	static const uint8_t w[8] = { 12, 12, 12, 12, 11, 11, 11, 7 };
	int bit = 0;
	for (int k = 0; k < 8; k++) { int v = 0; for (int j = 0; j < w[k]; j++, bit++) v = v << 1 | ((b[bit >> 3] >> (7 - (bit & 7))) & 1); fv[k] = (int16_t)v; }
}
static void encode20(int16_t *fv, int16_t *x)
{
	uint8_t b[IMBE_BYTES];
	miclimit_block(&mic_lim, MIC_GAIN_Q8, x, x, 160);
	imbe_enc_frame(&enc_mem, x, b);
	bytes_to_fv(b, fv);
}
#include "mini.h"

#define SS_EVERY 35
p25tx_stats_t p25tx_stats;
uint32_t p25tx_enc_us, p25tx_mic_n, p25tx_t0;	// 1.1.2 diag: slowest encode (us), mic samples, start time

// ---- the symbol queue: one dibit per byte, written by the main loop, read by the slot interrupt ----
#include "txq.h"
#define QN TXQ_N
#define q txq		// shared with the other digital transmitters (txq.h)
#define pend txpend
static volatile uint32_t q_head, q_tail;
static volatile uint32_t q_last;		// the symbol count at which the transmission ends (0: not yet known)
int p25tx_queued(void) { return (int)(q_head - q_tail); }

static p25tx_cfg_t c;
static uint8_t lsd_msg[LSD_NAME_BYTES];	// our name message (fec_lsd_name_message); [0] 0: none sent
static uint8_t lsd_at;
static int next_ldu1, want_end, ended;
static volatile int building;	// 1.4: the main loop is building a unit (the slot interrupt keeps off the shared buffer)
static uint8_t bits[1728];

static uint16_t air_bit(uint16_t i) { uint16_t k = i >> 1; return (uint16_t)(2 * (k + k / SS_EVERY) + (i & 1)); }
static void put(uint16_t i, int n, uint64_t v) { while (n--) bits[air_bit(i++)] = (uint8_t)((v >> n) & 1); }

static void unit_begin(int nsyms, uint8_t duid)
{
	static const uint8_t sync[6] = { 0x55, 0x75, 0xF5, 0xFF, 0x77, 0xFF };
	memset(bits, 0, (size_t)nsyms * 2);
	for (int i = 0; i < 48; i++) bits[i] = (sync[i >> 3] >> (7 - (i & 7))) & 1;
	put(48, 64, fec_nid(c.nac, duid));
	for (int k = SS_EVERY; k < nsyms; k += SS_EVERY + 1) { bits[2 * k] = (c.ss >> 1) & 1; bits[2 * k + 1] = c.ss & 1; }
}
static void unit_end(int nsyms)
{
	for (int k = 0; k < nsyms; k++) q[(q_head + (uint32_t)k) % QN] = (uint8_t)(bits[2 * k] << 1 | bits[2 * k + 1]);
	__asm__ volatile ("" ::: "memory");
	WX_SYNC(); q_head += (uint32_t)nsyms;
	p25tx_stats.units++;
}
static void hex_of(const uint8_t *bytes, int nhex, uint8_t *hex)	// 6-bit words, first bit first
{
	for (int i = 0; i < nhex; i++) {
		uint8_t v = 0;
		for (int b = 0; b < 6; b++) { int bit = 6 * i + b; v = (uint8_t)(v << 1 | ((bytes[bit >> 3] >> (7 - (bit & 7))) & 1)); }
		hex[i] = v;
	}
}

static void header(void)
{
	uint8_t h[15] = { 0 }, hex[36];		// MI 0 (9), MFID 0, ALGID 0x80 (clear), KID 0, TGID
	h[10] = 0x80;
	h[13] = (uint8_t)(c.group ? c.dst >> 8 : 0); h[14] = (uint8_t)(c.group ? c.dst : 0);
	hex_of(h, 20, hex);
	fec_rs(hex, 36, 20);
	unit_begin(396, 0x0);
	for (int w = 0; w < 36; w++) put((uint16_t)(112 + 18 * w), 18, fec_golay18(hex[w]));
	unit_end(396);
}

static void terminator(void)
{
	unit_begin(72, 0x3);
	unit_end(72);
}

// ---- voice: frames from the encoder, code words into the LDU ----
#define FQ 32
static int16_t fq[FQ][8];
static volatile uint32_t f_head, f_tail;
static int16_t silence[8];

static void voice_put(int v, const int16_t *u)
{
	static uint8_t cw[144];
	uint32_t p = (uint32_t)(u[0] & 0xFFF) << 4;	// the scrambling of words 1..6 comes from u0
	uint32_t w[8];
	w[0] = fec_golay23((uint16_t)u[0]);
	for (int k = 1; k < 7; k++) {
		int len = k < 4 ? 23 : 15;
		uint32_t m = 0;
		for (int i = 0; i < len; i++) { p = (173u * p + 13849u) & 0xFFFF; m = m << 1 | (p >> 15); }
		w[k] = (k < 4 ? fec_golay23((uint16_t)u[k]) : fec_ham15((uint16_t)u[k])) ^ m;
	}
	w[7] = (uint32_t)(u[7] & 0x7F);
	static const uint8_t len[8] = { 23, 23, 23, 23, 15, 15, 15, 7 };
	int o = 0;
	for (int k = 0; k < 8; k++) for (int b = len[k] - 1; b >= 0; b--) cw[o++] = (uint8_t)((w[k] >> b) & 1);
	for (int i = 0; i < 144; i++) bits[voice_codeword_bits[v][i]] = cw[i];
}

static void ldu(void)
{
	int ldu1 = next_ldu1;
	next_ldu1 = !next_ldu1;
	unit_begin(864, ldu1 ? 0x5 : 0xA);
	for (int v = 0; v < 9; v++) {
		const int16_t *u = silence;
		if (f_head != f_tail) { u = fq[f_tail % FQ]; WX_SYNC(); f_tail++; p25tx_stats.frames++; }
		else p25tx_stats.silence++;
		voice_put(v, u);
	}
	uint8_t d[12] = { 0 }, hex[24];
	if (ldu1) {					// link control: group voice or unit to unit
		d[0] = c.group ? 0x00 : 0x03;
		if (c.group) { d[4] = (uint8_t)(c.dst >> 8); d[5] = (uint8_t)c.dst; }
		else { d[3] = (uint8_t)(c.dst >> 16); d[4] = (uint8_t)(c.dst >> 8); d[5] = (uint8_t)c.dst; }
		d[6] = (uint8_t)(c.src >> 16); d[7] = (uint8_t)(c.src >> 8); d[8] = (uint8_t)c.src;
		hex_of(d, 12, hex);
		fec_rs(hex, 24, 12);
	} else {					// encryption sync: MI 0, ALGID 0x80 (clear), KID 0
		d[9] = 0x80;
		hex_of(d, 16, hex);
		fec_rs(hex, 24, 16);
	}
	static const uint16_t words_at[6] = { 400, 584, 768, 952, 1136, 1320 };
	for (int w = 0; w < 24; w++) put((uint16_t)(words_at[w / 4] + 10 * (w % 4)), 10, fec_ham10(hex[w]));
	// the caller's name in the low speed data (fec_lsd_name_message): the message repeats with no gap
	uint8_t lsd[2] = { 0, 0 };
	if (lsd_msg[0] == 0x02) { lsd[0] = lsd_msg[lsd_at]; lsd[1] = lsd_msg[lsd_at + 1]; lsd_at = (uint8_t)((lsd_at + 2) % LSD_NAME_BYTES); }
	put(1504, 16, fec_lsd(lsd[0])); put(1520, 16, fec_lsd(lsd[1]));
	unit_end(864);
}

// ---- the microphone ----
static int16_t pcm[160];
static int npcm;
static volatile uint32_t p_head, p_tail;
void p25tx_pcm(const int16_t *x, int n)	// from the PCM interrupt
{
	p25tx_mic_n += (uint32_t)n;
	for (int i = 0; i < n; i++) pend[(p_head + (uint32_t)i) & 1023] = x[i];	// 1.4: the whole shared buffer (128 ms; was 64)
	WX_SYNC(); p_head += (uint32_t)n;
	if (p_head - p_tail > 1024) p_tail = p_head - 1024;
}

void p25tx_start(const p25tx_cfg_t *cfg)
{
	fec_init();
	c = *cfg;
	memset(lsd_msg, 0, sizeof lsd_msg); lsd_at = 0;
	if (cfg->name && cfg->name[0]) fec_lsd_name_message(cfg->name, lsd_msg);
	q_head = q_tail = 0; q_last = 0;
	f_head = f_tail = 0; p_head = p_tail = 0; npcm = 0;
	next_ldu1 = 1; want_end = 0; ended = 0;
	memset(&p25tx_stats, 0, sizeof p25tx_stats); p25tx_enc_us = 0; p25tx_mic_n = 0; p25tx_t0 = board_ticks();
	imbe_enc_init(&enc_mem); miclimit_reset(&mic_lim, MIC_GAIN_Q8);
	memset(pcm, 0, sizeof pcm);
	bytes_to_fv(imbe_silence, silence);		// the standard silence frame
	header();
}

void p25tx_stop(void) { want_end = 1; }

void p25tx_poll(void)
{
	// encode the 20 ms blocks that are in: one a call, up to three when behind (1.4: at one a call a slow pass of the
	// main loop, e.g. a screen redraw, left the encoder behind for good, and the LDUs went out with silence in the voice)
	for (int ne = 0; ne < 3 && !ended && !want_end; ne++) {	// 1.1.3: no new mic blocks after PTT up (the queue must drain for the terminator, as ysftx.c)
		while (npcm < 160 && p_tail != p_head) { pcm[npcm++] = pend[p_tail & 1023]; WX_SYNC(); p_tail++; }
		if (npcm < 160) break;
		npcm = 0;
		if (f_head - f_tail < FQ) { uint32_t t0 = board_ticks(); encode20(fq[f_head % FQ], pcm); WX_SYNC(); f_head++;
			uint32_t us = (board_ticks() - t0) / 84u; if (us > p25tx_enc_us) p25tx_enc_us = us; }
	}
	if (ended) return;
	uint32_t queued = q_head - q_tail;
	// the next LDU: when nine frames are ready, or the queue is down to two slots (then silence fills in)
	if (QN - queued >= 864 && ((f_head - f_tail >= 9) || queued < 2 * 144)) {
		if (f_head - f_tail < 9 && queued < 2 * 144 && p25tx_stats.units > 1) p25tx_stats.late++;
		building = 1;
		if (q_head - q_tail == queued && (!want_end || f_head != f_tail)) ldu();	// (unless the interrupt just did)
		building = 0;
	}
	if (want_end && f_head == f_tail && QN - (q_head - q_tail) >= 72 + 144) {
		building = 1;
		terminator();
		building = 0;
		uint32_t end = q_head;
		uint32_t pad = (144 - end % 144) % 144;	// to a whole slot: the terminator's last symbols repeat as +1
		for (uint32_t k = 0; k < pad; k++) q[(q_head + k) % QN] = 0;
		WX_SYNC(); q_head += pad;
		q_last = q_head;
		ended = 1;
	}
}

int p25tx_chunk(uint8_t out[36])
{
	// 1.4: the queue ran dry in the middle of the voice because the main loop was held up (a screen redraw longer
	// than the queue's lead): until now the physical layer then sent idle symbols inside the voice, and the receiver
	// lost whole frames (P25 cut-outs). Now the next LDU is built here, from the frames that are ready (or silence)
	if (q_head - q_tail < 144 && !building && !want_end && !ended && p25tx_stats.units > 0 && QN - (q_head - q_tail) >= 864) {
		ldu();
		p25tx_stats.rescued++;
	}
	if (q_head - q_tail < 144) return 0;
	for (int i = 0; i < 36; i++) {
		uint8_t b = 0;
		for (int j = 0; j < 4; j++) b = (uint8_t)(b << 2 | q[(q_tail + (uint32_t)(4 * i + j)) % QN]);
		out[i] = b;
	}
	WX_SYNC(); q_tail += 144;
	return q_last && q_tail >= q_last ? 2 : 1;
}
