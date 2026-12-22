// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: dPMR conventional voice receive (ETSI TS 102 658; the layout as DM32-nxdn-p25's receiver has it).
// 2400 symbols/s 4FSK; the frame sync FS2 (+3 +3 -3 -3 -3 -3 +3 -3 +3 -3 -3 +3) every 384 symbols, i.e. every two
// 80 ms traffic frames. Each 192-symbol frame: 12 symbols (the sync, or the colour code in the second frame), the CCH
// (72 bits: six Hamming (12,8) words, column interleaved, PN9 whitened, CRC-7), then four AMBE+2 voice frames of 72
// bits, the same frames the DMR side decodes.
#include "conceal.h"
static conceal_t dpmr_conceal;	// 1.4: frame repeat and mute (conceal.c)
#include "dpmr.h"
#include "fsk4.h"
#include "digivoice.h"
#include "voice.h"
#include "mini.h"

dpmr_state_t dpmr;
static const int8_t fs2[12] = { 3, 3, -3, -3, -3, -3, 3, -3, 3, -3, -3, 3 };
static uint8_t dibit(int8_t s) { return s == 3 ? 1 : s == 1 ? 0 : s == -1 ? 2 : 3; }

#define NVF 16
static uint8_t vf[NVF][9];
static volatile uint32_t vf_head, vf_tail;

// 1.5 (GitHub #83): the IDs. Each CCH carries 12 bits of one: frames 0 and 1 the called ID's high and low halves, frames
// 2 and 3 the caller's own ID's. Taken only from a CCH whose CRC is good, and shown once both halves of an ID are in
static uint16_t id_half[4]; static uint8_t id_have;
static void ids_clear(void) { id_have = 0; dpmr.id = dpmr.to = 0; }
// The CCH: 1 when good; fn = the frame number (0..3), mode 0 voice / 1 voice with slow data
static int cch(const uint8_t *air, uint8_t *fn)
{
	static const uint8_t syn[12] = { 14, 7, 10, 5, 11, 12, 6, 3, 8, 4, 2, 1 };
	uint16_t w[6] = { 0 }, pn = 0x1FF;
	uint8_t d[6], crc = 0;
	for (int i = 0; i < 72; i++) {
		unsigned bit = ((air[i / 8] >> (7 - i % 8)) ^ pn) & 1u;
		pn = (uint16_t)((pn >> 1) | (((pn ^ (pn >> 4)) & 1u) << 8));
		w[i % 6] = (uint16_t)((w[i % 6] << 1) | bit);
	}
	for (int i = 0; i < 6; i++) {
		uint8_t e = 0;
		for (int j = 0; j < 12; j++) if (w[i] & (0x800u >> j)) e ^= syn[j];
		if (e) { int j = 0; while (j < 12 && syn[j] != e) j++; if (j == 12) return 0; w[i] ^= (uint16_t)(0x800u >> j); }
		d[i] = (uint8_t)(w[i] >> 4);
		for (int j = 0; j < 8; j++) { int fb = ((crc >> 6) ^ (d[i] >> (7 - j))) & 1; crc = (uint8_t)(((crc << 1) & 0x7F) ^ (fb ? 0x09 : 0)); }
	}
	*fn = d[0] >> 6;
	unsigned mode = ((d[1] & 3u) << 1) | (d[2] >> 7);
	if (!(crc == 0 && mode <= 1 && (d[2] & 0x60u) == 0)) return 0;
	id_half[*fn] = (uint16_t)((d[0] & 0x3Fu) << 6 | d[1] >> 2);	// bits 2-13: this frame's half of an ID
	id_have |= (uint8_t)(1u << *fn);
	if ((id_have & 3u) == 3u) dpmr.to = (uint32_t)id_half[0] << 12 | id_half[1];
	if ((id_have & 12u) == 12u) dpmr.id = (uint32_t)id_half[2] << 12 | id_half[3];
	return 1;
}

static void frame(const int8_t *s, int n)
{
	static uint8_t b[96];
	memset(b, 0, sizeof b);
	for (int k = 0; k < 384 && k < n; k++) b[k >> 2] |= (uint8_t)(dibit(s[k]) << (6 - 2 * (k & 3)));
	dpmr.frames++;
	for (int h = 0; h < 2; h++) {
		const uint8_t *f = b + 48 * h;
		uint8_t fn;
		if (!cch(f + 3, &fn)) { dpmr.bad++; continue; }
		dpmr.active = 1;
		for (int v = 0; v < 4; v++) {
			if (vf_head - vf_tail >= NVF) break;
			memcpy(vf[vf_head % NVF], f + 12 + 9 * v, 9);
			WX_SYNC(); vf_head++;
			dpmr.voice++;
		}
	}
}

static const fsk4_cfg_t cfg = { 10, fs2, 12, 384, frame, 0, 0, 0, 0, 0 };
void dpmr_start(void) { vf_head = vf_tail = 0; conceal_reset(&dpmr_conceal); memset(&dpmr, 0, sizeof dpmr); ids_clear(); fsk4_start(&cfg); }
void dpmr_samples(const int16_t *x, int n) { fsk4_samples(x, n); }
void dpmr_poll(void)
{
	for (int k = 0; k < 2 && vf_head != vf_tail && voice_room(); k++) {
		static uint8_t bits[49];
		static int16_t pcm[CODEC_FRAME];
		int e0 = 0, r = ambe_decode_e0(vf[vf_tail % NVF], bits, &e0);
		if (conceal_ambe(&dpmr_conceal, bits, r, e0) == CONCEAL_MUTE) memset(pcm, 0, sizeof pcm); else codec_decode(bits, pcm);	// 1.4
		voice_out(pcm);
		WX_SYNC(); vf_tail++;
	}
	voice_idle_check();
	if (!fsk4_locked()) { if (dpmr.active) ids_clear(); dpmr.active = 0; }	// (a new call's IDs from its own frames)
}
