// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Manuel - EA7JRS
// SSDV received in FSK and decoded straight to pixels (see ssdv.h). The packet format and the tables are those of
// Philip Heron's ssdv (GPL-3) and of RadioLib's SSDVClient (the APRS LoRa+ tracker's encoder): standard JPEG Huffman
// tables, the standard quantisation tables scaled by the quality (5000 357 172 116 100 58 28 0 %, the header holding the
// quality XOR 4), the first MCU of each packet byte aligned and with absolute DC values. There is no JPEG rebuilt and no
// image in memory: every MCU is decoded (Huffman, dequantisation, integer IDCT, YCbCr to RGB565) and handed to the
// caller, which draws it; the packets themselves are kept in flash by the app (ssdv.inc)
#include "ssdv.h"
#include "rs8.h"
#include "mini.h"

// ---- packets: CRC-32, Reed-Solomon, header ----
static uint32_t crc32(const uint8_t *d, int n)
{
	uint32_t crc = 0xFFFFFFFFu;
	while (n--) {
		uint32_t x = (crc ^ *d++) & 0xFF;
		for (int i = 0; i < 8; i++) x = x & 1 ? (x >> 1) ^ 0xEDB88320u : x >> 1;
		crc = (crc >> 8) ^ x;
	}
	return crc ^ 0xFFFFFFFFu;
}
static int crc_ok(const uint8_t *p, int payload)
{
	int n = 15 + payload - 1, i = 1 + n;	// over bytes 1 .. header + payload, the CRC after them (MSB first)
	uint32_t c = (uint32_t)p[i] << 24 | (uint32_t)p[i + 1] << 16 | (uint32_t)p[i + 2] << 8 | p[i + 3];
	return crc32(p + 1, n) == c;
}
int ssdv_check(uint8_t pkt[SSDV_PKT])
{
	pkt[0] = 0x55;
	if (pkt[1] == 0x67) return crc_ok(pkt, 237) ? 0 : -1;	// no FEC (LoRa sends these)
	if (pkt[1] == 0x66 && crc_ok(pkt, SSDV_PAYLOAD)) return 0;
	uint8_t keep[SSDV_PKT]; memcpy(keep, pkt, SSDV_PKT);
	pkt[1] = 0x66;
	int e = decode_rs_8(pkt + 1, 0, 0, 0);	// RS(255,223) over bytes 1-255
	if (e < 0 || !crc_ok(pkt, SSDV_PAYLOAD)) { memcpy(pkt, keep, SSDV_PKT); return -1; }
	return e;
}
void ssdv_header(const uint8_t *p, ssdv_info_t *i)
{
	uint32_t code = (uint32_t)p[2] << 24 | (uint32_t)p[3] << 16 | (uint32_t)p[4] << 8 | p[5];
	int n = 0;
	if (code <= 0xF423FFFFu) while (code && n < 6) {	// base 40, as ssdv's decode_callsign
		int s = (int)(code % 40);
		i->call[n++] = (char)(s == 0 || (s >= 11 && s < 14) ? '-' : s < 11 ? '0' + s - 1 : 'A' + s - 14);
		code /= 40;
	}
	i->call[n] = 0;
	i->type = (uint8_t)(p[1] - 0x66);
	i->image_id = p[6];
	i->packet_id = (uint16_t)(p[7] << 8 | p[8]);
	i->width = (uint16_t)(p[9] << 4); i->height = (uint16_t)(p[10] << 4);
	i->eoi = (p[11] >> 2) & 1;
	i->quality = (uint8_t)(((p[11] >> 3) & 7) ^ 4);
	i->mode = p[11] & 3;
	i->mcu_offset = p[12];
	i->mcu_id = (uint16_t)(p[13] << 8 | p[14]);
	i->mcu_count = (uint16_t)(p[9] * p[10] * (i->mode == 0 ? 1 : i->mode == 3 ? 4 : 2));
}

// ---- receiving: binary FSK from the tap (8 kHz flat discriminator audio). The samples go to 24 kHz through fsk4's
// windowed-sinc interpolator (a bit is then 5 samples at 4800 Bd, 10 at 2400). Hunting: the 24 bits of the sync word
// and the packet type correlated at every sample, either polarity, with the mean taken out; the best match within a
// bit locks. Then a bit every 5 (10) samples against the sync's mean, the clock nudged at the transitions (the
// sample halfway between two different bits should sit on the mean); 254 bytes make the packet ----
uint32_t ssdvrx_frames, ssdvrx_good, ssdvrx_fixed, ssdvrx_bad;
#define SRING 256			// the sync window: 24 bits x 10 samples at 2400 Bd
static int16_t sr[SRING]; static uint32_t swr;
static int16_t shist[8];
static int8_t ssync[24];
static int sps = 5, sstate, spol, sbits, scand; static int32_t sdc, sdl, sbest, sacc;	// sdl: the level (the sync's mean amplitude)
static uint32_t snext, sbest_at;
static uint8_t spkt[SSDV_PKT];
static uint8_t rxq[2][SSDV_PKT]; static volatile uint8_t rxq_h, rxq_t;
static const int16_t sph[3][8] = {	// fsk4's 3x interpolator (Q14)
	{ 0, 0, 0, 16384, 0, 0, 0, 0 }, { -213, 911, -2705, 13365, 6414, -1891, 604, -101 }, { -101, 604, -1891, 6414, 13365, -2705, 911, -213 } };
static inline int32_t sat(uint32_t i) { return sr[i & (SRING - 1)]; }
static void rx_packet(void)
{
	ssdvrx_frames++;
	if ((uint8_t)(rxq_h - rxq_t) >= 2) return;	// the app hasn't taken the last two
	uint8_t *p = rxq[rxq_h & 1];
	memcpy(p, spkt, SSDV_PKT);
	int e = ssdv_check(p);
	if (e < 0) { ssdvrx_bad++; return; }
	if (e) ssdvrx_fixed++; else ssdvrx_good++;
	rxq_h++;
}
static void rx_sample(void)		// the 24 kHz sample swr - 1 has just come
{
	uint32_t t = swr - 1;
	if (sstate == 0) {			// hunting
		if (swr < (uint32_t)(24 * sps + 2)) return;
		int32_t m = 0, corr = 0, e = 0;
		for (int k = 0; k < 24; k++) m += sat(t - (uint32_t)((23 - k) * sps));
		m /= 24;
		for (int k = 0; k < 24; k++) { int32_t v = sat(t - (uint32_t)((23 - k) * sps)) - m; corr += ssync[k] * v; e += (v * v) >> 4; }
		int32_t a = corr < 0 ? -corr : corr;
		// a match: corr^2 > 0.8^2 * 24 * energy (the alternating preamble scores 0.17, noise in the gaps up to about 0.6),
		// without 64-bit products: (a >> 7)^2 = a^2 / 16384 against e = energy / 16
		uint32_t a7 = (uint32_t)a >> 7;
		int ok = e > 0 && a7 * a7 > (uint32_t)e / 67u && a / 24 > 300;
		if (ok && (!scand || a > sbest)) { scand = 1; sbest = a; sbest_at = t; spol = corr < 0 ? -1 : 1; sdc = m; sdl = a / 24; }
		if (scand && t - sbest_at >= (uint32_t)sps) {	// a bit past the best: lock there
			scand = 0; sstate = 1; sbits = 0; sacc = 0; snext = sbest_at + (uint32_t)sps;
			spkt[0] = 0x55; spkt[1] = 0x66; memset(spkt + 2, 0, SSDV_PKT - 2);
		}
		if (sstate == 0) return;		// (locked: this sample is the first bit's)
	}
	if (t != snext + 1) return;		// decided a sample late: the bit's centre and its two neighbours (a matched filter)
	t--;
	int32_t v = ((sat(t - 1) + 2 * sat(t) + sat(t + 1)) / 4 - sdc) * spol, half = ((sat(t - (uint32_t)(sps / 2)) + sat(t - (uint32_t)((sps + 1) / 2))) / 2 - sdc) * spol;
	int bit = v > 0, prev = sbits ? (spkt[2 + (sbits - 1) / 8] >> (7 - (sbits - 1) % 8)) & 1 : 0;
	if (sbits && bit != prev) {		// a transition: halfway should be on the mean
		sacc += bit ? half : -half;	// rising: halfway already high means we sample late
		if (sacc > 12 * sdl) { snext--; sacc = 0; } else if (sacc < -12 * sdl) { snext++; sacc = 0; }	// a slow clock loop: noise must not slip it
	}
	if (bit) spkt[2 + sbits / 8] |= (uint8_t)(0x80 >> (sbits % 8));
	sbits++;
	snext += (uint32_t)sps;
	if (sbits == 254 * 8) { sstate = 0; rx_packet(); }
}
void ssdvrx_start(int baud)
{
	static const uint8_t sw[3] = { 0x2D, 0xD4, 0x66 };	// the radio's sync word, then the packet type
	for (int i = 0; i < 24; i++) ssync[i] = (int8_t)((sw[i / 8] >> (7 - i % 8)) & 1 ? 1 : -1);
	sps = baud == 2400 ? 10 : 5;
	swr = 0; sstate = 0; scand = 0; rxq_h = rxq_t = 0;
	memset(shist, 0, sizeof shist);
}
void ssdvrx_samples(const int16_t *x, int n)
{
	for (int i = 0; i < n; i++) {
		for (int k = 0; k < 7; k++) shist[k] = shist[k + 1];
		shist[7] = x[i];
		for (int p = 0; p < 3; p++) {
			int32_t acc = 0;
			for (int k = 0; k < 8; k++) acc += (int32_t)sph[p][k] * shist[k];
			sr[swr & (SRING - 1)] = (int16_t)(acc >> 14);
			swr++;
			rx_sample();
		}
	}
}
int ssdvrx_take(uint8_t pkt[SSDV_PKT])
{
	if (rxq_h == rxq_t) return 0;
	memcpy(pkt, rxq[rxq_t & 1], SSDV_PKT); rxq_t++;
	return 1;
}

// ---- decoding ----
static const uint8_t zz[64] = {		// zigzag order to natural order
	0, 1, 8, 16, 9, 2, 3, 10, 17, 24, 32, 25, 18, 11, 4, 5, 12, 19, 26, 33, 40, 48, 41, 34, 27, 20, 13, 6, 7, 14, 21, 28,
	35, 42, 49, 56, 57, 50, 43, 36, 29, 22, 15, 23, 30, 37, 44, 51, 58, 59, 52, 45, 38, 31, 39, 46, 53, 60, 61, 54, 47, 55, 62, 63 };
static const uint8_t std_dqt[2][64] = {	// ssdv's std_dqt0 / std_dqt1 (zigzag order)
	{ 16,12,12,14,12,10,16,14,14,14,18,18,16,20,24,40,26,24,22,22,24,50,36,38,30,40,58,52,62,60,58,
	  52,56,56,64,72,92,78,64,68,88,70,56,56,80,110,82,88,96,98,104,104,104,62,78,114,122,112,100,120,92,102,104,100 },
	{ 18,18,18,22,22,22,48,26,26,48,100,66,56,66,100,100,100,100,100,100,100,100,100,100,100,100,100,100,100,100,100,
	  100,100,100,100,100,100,100,100,100,100,100,100,100,100,100,100,100,100,100,100,100,100,100,100,100,100,100,100,100,100,100,100,100 } };
static const uint16_t dqt_scales[8] = { 5000, 357, 172, 116, 100, 58, 28, 0 };
// the standard Huffman tables: 16 code counts, then the symbols (DC luma, DC chroma, AC luma, AC chroma)
static const uint8_t dht_dc0[28] = { 0,1,5,1,1,1,1,1,1,0,0,0,0,0,0,0, 0,1,2,3,4,5,6,7,8,9,10,11 };
static const uint8_t dht_dc1[28] = { 0,3,1,1,1,1,1,1,1,1,1,0,0,0,0,0, 0,1,2,3,4,5,6,7,8,9,10,11 };
static const uint8_t dht_ac0[178] = { 0,2,1,3,3,2,4,3,5,5,4,4,0,0,1,0x7D,
	0x01,0x02,0x03,0x00,0x04,0x11,0x05,0x12,0x21,0x31,0x41,0x06,0x13,0x51,0x61,0x07,0x22,0x71,0x14,0x32,0x81,0x91,0xA1,0x08,
	0x23,0x42,0xB1,0xC1,0x15,0x52,0xD1,0xF0,0x24,0x33,0x62,0x72,0x82,0x09,0x0A,0x16,0x17,0x18,0x19,0x1A,0x25,0x26,0x27,0x28,
	0x29,0x2A,0x34,0x35,0x36,0x37,0x38,0x39,0x3A,0x43,0x44,0x45,0x46,0x47,0x48,0x49,0x4A,0x53,0x54,0x55,0x56,0x57,0x58,0x59,
	0x5A,0x63,0x64,0x65,0x66,0x67,0x68,0x69,0x6A,0x73,0x74,0x75,0x76,0x77,0x78,0x79,0x7A,0x83,0x84,0x85,0x86,0x87,0x88,0x89,
	0x8A,0x92,0x93,0x94,0x95,0x96,0x97,0x98,0x99,0x9A,0xA2,0xA3,0xA4,0xA5,0xA6,0xA7,0xA8,0xA9,0xAA,0xB2,0xB3,0xB4,0xB5,0xB6,
	0xB7,0xB8,0xB9,0xBA,0xC2,0xC3,0xC4,0xC5,0xC6,0xC7,0xC8,0xC9,0xCA,0xD2,0xD3,0xD4,0xD5,0xD6,0xD7,0xD8,0xD9,0xDA,0xE1,0xE2,
	0xE3,0xE4,0xE5,0xE6,0xE7,0xE8,0xE9,0xEA,0xF1,0xF2,0xF3,0xF4,0xF5,0xF6,0xF7,0xF8,0xF9,0xFA };
static const uint8_t dht_ac1[178] = { 0,2,1,2,4,4,3,4,7,5,4,4,0,1,2,0x77,
	0x00,0x01,0x02,0x03,0x11,0x04,0x05,0x21,0x31,0x06,0x12,0x41,0x51,0x07,0x61,0x71,0x13,0x22,0x32,0x81,0x08,0x14,0x42,0x91,
	0xA1,0xB1,0xC1,0x09,0x23,0x33,0x52,0xF0,0x15,0x62,0x72,0xD1,0x0A,0x16,0x24,0x34,0xE1,0x25,0xF1,0x17,0x18,0x19,0x1A,0x26,
	0x27,0x28,0x29,0x2A,0x35,0x36,0x37,0x38,0x39,0x3A,0x43,0x44,0x45,0x46,0x47,0x48,0x49,0x4A,0x53,0x54,0x55,0x56,0x57,0x58,
	0x59,0x5A,0x63,0x64,0x65,0x66,0x67,0x68,0x69,0x6A,0x73,0x74,0x75,0x76,0x77,0x78,0x79,0x7A,0x82,0x83,0x84,0x85,0x86,0x87,
	0x88,0x89,0x8A,0x92,0x93,0x94,0x95,0x96,0x97,0x98,0x99,0x9A,0xA2,0xA3,0xA4,0xA5,0xA6,0xA7,0xA8,0xA9,0xAA,0xB2,0xB3,0xB4,
	0xB5,0xB6,0xB7,0xB8,0xB9,0xBA,0xC2,0xC3,0xC4,0xC5,0xC6,0xC7,0xC8,0xC9,0xCA,0xD2,0xD3,0xD4,0xD5,0xD6,0xD7,0xD8,0xD9,0xDA,
	0xE2,0xE3,0xE4,0xE5,0xE6,0xE7,0xE8,0xE9,0xEA,0xF2,0xF3,0xF4,0xF5,0xF6,0xF7,0xF8,0xF9,0xFA };
typedef struct { int32_t maxcode[17], mincode[17]; int16_t valptr[17]; const uint8_t *val; } huff_t;
static huff_t huff[2][2];		// [AC][chroma]
static void huff_build(huff_t *h, const uint8_t *t)
{
	int code = 0, k = 0;
	for (int l = 1; l <= 16; l++) {
		int n = t[l - 1];
		h->valptr[l] = (int16_t)k; h->mincode[l] = code;
		h->maxcode[l] = n ? code + n - 1 : -1;
		code = (code + n) << 1; k += n;
	}
	h->val = t + 16;
}
// the IDCT basis: c(u) / 2 * cos((2x + 1) u pi / 16), x 4096
static const int16_t idct_t[8][8] = {
	{ 1448, 2009, 1892, 1703, 1448, 1138, 784, 400 }, { 1448, 1703, 784, -400, -1448, -2009, -1892, -1138 },
	{ 1448, 1138, -784, -2009, -1448, 400, 1892, 1703 }, { 1448, 400, -1892, -1138, 1448, 1703, -784, -2009 },
	{ 1448, -400, -1892, 1138, 1448, -1703, -784, 2009 }, { 1448, -1138, -784, 2009, -1448, -400, 1892, -1703 },
	{ 1448, -1703, 784, 400, -1448, 2009, -1892, 1138 }, { 1448, -2009, 1892, -1703, 1448, -1138, 784, -400 } };
static void idct(const int16_t *f, uint8_t *o)	// natural order in, 8x8 pixels out (level shift and clamp)
{
	int32_t t[64];
	for (int v = 0; v < 8; v++) {		// rows: over u
		const int16_t *r = f + 8 * v;
		int any = 0; for (int u = 1; u < 8; u++) any |= r[u];
		for (int x = 0; x < 8; x++) {
			int32_t s = (int32_t)idct_t[x][0] * r[0];
			if (any) for (int u = 1; u < 8; u++) s += (int32_t)idct_t[x][u] * r[u];
			t[8 * v + x] = (s + 256) >> 9;	// 3 more bits kept
		}
	}
	for (int x = 0; x < 8; x++)		// columns: over v
		for (int y = 0; y < 8; y++) {
			int32_t s = 0;
			for (int v = 0; v < 8; v++) s += (int32_t)idct_t[y][v] * t[8 * v + x];
			s = ((s + (1 << 14)) >> 15) + 128;
			o[8 * y + x] = (uint8_t)(s < 0 ? 0 : s > 255 ? 255 : s);
		}
}

typedef struct {
	uint8_t on, id, mode, ycparts, mw, mh, stream;	// stream: the bits go on from the last packet
	uint32_t call; uint16_t w, h, across, mcu_count, expect, mcu_id, reset_mcu;
	uint16_t q[2][64];
	uint8_t state, mcupart, comp, needbits; int acpart, dc[3];
	uint32_t bits; int nbits;
	int16_t coef[6][64];
} ssdv_dec_t;
// EA7JRS: the decoder's state and an MCU's pixels in the image modes' shared RAM (imgmem.h; SSTV uses it in its app)
#include "imgmem.h"
typedef struct { ssdv_dec_t dec; uint8_t y[4][64], cb[64], cr[64]; color_t px[256]; } ssdv_mem_t;
_Static_assert(sizeof(ssdv_mem_t) <= IMGMEM_N, "SSDV's decoder fits in imgmem");
#define SDM ((ssdv_mem_t *)(void *)imgmem)
#define d (SDM->dec)
enum { D_HUFF, D_INT };
void ssdv_dec_reset(void) { memset(imgmem, 0, sizeof(ssdv_mem_t)); imgmem_owner = IMG_SSDV; }
static void dec_mine(void) { if (imgmem_owner != IMG_SSDV) ssdv_dec_reset(); }	// SSTV had the shared RAM: start clean
int ssdv_dec_done(void) { return imgmem_owner == IMG_SSDV && d.on && d.mcu_id >= d.mcu_count; }

static void mcu_out(ssdv_px_fn out)
{
	uint8_t (*y)[64] = SDM->y, *cb = SDM->cb, *cr = SDM->cr;
	color_t *px = SDM->px;
	for (int i = 0; i < d.ycparts; i++) idct(d.coef[i], y[i]);
	idct(d.coef[d.ycparts], cb); idct(d.coef[d.ycparts + 1], cr);
	int bx = d.mw / 8;			// Y blocks across the MCU
	for (int yy = 0; yy < d.mh; yy++)
		for (int xx = 0; xx < d.mw; xx++) {
			int Y = y[(yy / 8) * bx + xx / 8][(yy & 7) * 8 + (xx & 7)];
			int ci = (yy * 8 / d.mh) * 8 + xx * 8 / d.mw;		// chroma: one 8x8 block over the MCU
			int u = cb[ci] - 128, v = cr[ci] - 128;
			int r = Y + ((91881 * v + 32768) >> 16), g = Y - ((22554 * u + 46802 * v - 32768) >> 16), b = Y + ((116130 * u + 32768) >> 16);
			r = r < 0 ? 0 : r > 255 ? 255 : r; g = g < 0 ? 0 : g > 255 ? 255 : g; b = b < 0 ? 0 : b > 255 ? 255 : b;
			px[yy * d.mw + xx] = RGB(r, g, b);
		}
	int mx = d.mcu_id % d.across, my = d.mcu_id / d.across;
	if (out) out(mx * d.mw, my * d.mh, d.mw, d.mh, px);
}
static int jint(uint32_t bits, int w) { return !w ? 0 : bits < (1u << (w - 1)) ? (int)bits - (1 << w) + 1 : (int)bits; }
// as ssdv_process: one Huffman code or one integer; 1 more bits wanted, 0 go on, -1 bad data, 2 the image is done
static int step(ssdv_px_fn out)
{
	if (d.state == D_HUFF) {
		huff_t *h = &huff[d.acpart ? 1 : 0][d.comp ? 1 : 0];
		int sym = -1, w = 0;
		for (int l = 1; l <= 16 && l <= d.nbits; l++) {
			int32_t c = (int32_t)((d.bits >> (d.nbits - l)) & ((1u << l) - 1));
			if (h->maxcode[l] >= 0 && c <= h->maxcode[l] && c >= h->mincode[l]) { sym = h->val[h->valptr[l] + c - h->mincode[l]]; w = l; break; }
		}
		if (sym < 0) return d.nbits >= 16 ? -1 : 1;
		d.nbits -= w; d.bits &= (1u << d.nbits) - 1;
		if (!d.acpart) {
			if (!sym) {			// no change of DC (or 0 absolute at a packet's first MCU)
				if (d.reset_mcu == d.mcu_id && (d.mcupart == 0 || d.mcupart >= d.ycparts)) d.dc[d.comp] = 0;
				d.coef[d.mcupart][0] = (int16_t)(d.dc[d.comp] * d.q[d.comp ? 1 : 0][0]);
				d.acpart = 1;
			} else { d.state = D_INT; d.needbits = (uint8_t)sym; }
		} else if (!sym) d.acpart = 64;		// EOB
		else if (sym == 0xF0) d.acpart += 16;	// 16 zeros
		else { d.acpart += sym >> 4; d.needbits = sym & 15; d.state = D_INT; }
	} else {
		if (d.nbits < d.needbits) return 1;
		int v = jint((d.bits >> (d.nbits - d.needbits)) & ((1u << d.needbits) - 1), d.needbits);
		d.nbits -= d.needbits; d.bits &= (1u << d.nbits) - 1;
		if (!d.acpart) {
			if (d.reset_mcu == d.mcu_id && (d.mcupart == 0 || d.mcupart >= d.ycparts)) d.dc[d.comp] = v;	// absolute
			else d.dc[d.comp] += v;
			d.coef[d.mcupart][0] = (int16_t)(d.dc[d.comp] * d.q[d.comp ? 1 : 0][0]);
		} else if (d.acpart < 64) d.coef[d.mcupart][zz[d.acpart]] = (int16_t)(v * d.q[d.comp ? 1 : 0][d.acpart]);
		d.acpart++;
		d.state = D_HUFF;
	}
	if (d.acpart >= 64) {			// this block is in
		if (++d.mcupart == d.ycparts + 2) {
			mcu_out(out);
			d.mcupart = 0;
			memset(d.coef, 0, sizeof d.coef);
			if (++d.mcu_id >= d.mcu_count) return 2;
			if (d.mcu_id == d.reset_mcu) d.bits = d.nbits = 0;	// a packet's first MCU starts on a byte
		}
		d.comp = (uint8_t)(d.mcupart < d.ycparts ? 0 : d.mcupart - d.ycparts + 1);
		d.acpart = 0;
	}
	return 0;
}
int ssdv_dec_packet(const uint8_t pkt[SSDV_PKT], ssdv_px_fn out)
{
	dec_mine();
	ssdv_info_t i; ssdv_header(pkt, &i);
	uint32_t call = (uint32_t)pkt[2] << 24 | (uint32_t)pkt[3] << 16 | (uint32_t)pkt[4] << 8 | pkt[5];
	if (i.type > 1 || !i.width || !i.height || (i.mcu_id != 0xFFFF && i.mcu_id >= i.mcu_count)) return 0;
	if (d.on && (i.image_id != d.id || call != d.call || i.width != d.w || i.height != d.h || i.mode != d.mode)) return -1;
	if (!d.on) {
		static uint8_t built;
		if (!built) { built = 1; huff_build(&huff[0][0], dht_dc0); huff_build(&huff[0][1], dht_dc1); huff_build(&huff[1][0], dht_ac0); huff_build(&huff[1][1], dht_ac1); }
		memset(&d, 0, sizeof d);
		d.on = 1; d.id = i.image_id; d.call = call; d.w = i.width; d.h = i.height; d.mode = i.mode;
		d.ycparts = (uint8_t)(i.mode == 0 ? 4 : i.mode == 3 ? 1 : 2);
		d.mw = (uint8_t)(i.mode == 0 || i.mode == 2 ? 16 : 8); d.mh = (uint8_t)(i.mode == 0 || i.mode == 1 ? 16 : 8);	// 1: 1x2 (8x16), 2: 2x1 (16x8)
		d.across = (uint16_t)(d.w / d.mw); d.mcu_count = i.mcu_count;
		for (int t = 0; t < 2; t++) for (int k = 0; k < 64; k++) {
			uint32_t v = ((uint32_t)std_dqt[t][k] * dqt_scales[i.quality > 7 ? 7 : i.quality] + 50) / 100;
			d.q[t][k] = (uint16_t)(v == 0 ? 1 : v > 255 ? 255 : v);
		}
	}
	int at = 0, payload = i.type ? 237 : SSDV_PAYLOAD, drawn = 0;
	if (!d.stream || i.packet_id != d.expect) {	// a gap (or the first one): start at this packet's first MCU
		if (i.mcu_id == 0xFFFF || i.mcu_offset >= payload) { d.stream = 0; d.expect = (uint16_t)(i.packet_id + 1); return 0; }
		d.mcu_id = i.mcu_id; d.mcupart = 0; d.comp = 0; d.acpart = 0; d.state = D_HUFF; d.bits = d.nbits = 0;
		memset(d.coef, 0, sizeof d.coef);
		at = i.mcu_offset;
	}
	if (i.mcu_id != 0xFFFF) d.reset_mcu = i.mcu_id;
	d.stream = 1; d.expect = (uint16_t)(i.packet_id + 1);
	if (d.mcu_id >= d.mcu_count) return 0;
	uint16_t before = d.mcu_id;
	for (; at < payload; at++) {
		d.bits = d.bits << 8 | pkt[15 + at]; d.nbits += 8;
		int r;
		while ((r = step(out)) == 0) ;
		if (r == 2) break;
		if (r < 0) { d.stream = 0; break; }	// bad data: wait for the next packet's first MCU
	}
	drawn = d.mcu_id - before;
	return drawn;
}
