// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Manuel - EA7JRS
// WaveX DM-32 APRS: IL2P+CRC (see il2p.h). Header fields, scrambler and payload blocks follow the IL2P specification
// and were checked against Dire Wolf (il2p_header.c, il2p_scramble.c, il2p_payload.c, il2p_codec.c).
#include "il2p.h"
#include "fx25.h"
#include "mini.h"

// ---- the scrambler: x^9 + x^4 + 1, restarted for every block ----
static int scr_bit(int in, int *st)
{
	int out = ((*st >> 4) ^ *st) & 1;
	*st = (((((in ^ *st) & 1) << 9) | (*st ^ ((*st & 1) << 4)))) >> 1;
	return out;
}
static int dscr_bit(int in, int *st)
{
	int out = (in ^ *st) & 1;
	*st = ((*st >> 1) | ((in & 1) << 8)) ^ ((in & 1) << 3);
	return out;
}
void il2p_scramble(const uint8_t *in, uint8_t *out, int len)
{
	int st = 0x00F, skip = 1, ob = 0, om = 0x80;	// the scrambler delays 5 bits: the first 5 out are dropped
	memset(out, 0, (size_t)len);
	for (int ib = 0; ib < len; ib++)
		for (int im = 0x80; im; im >>= 1) {
			int s = scr_bit((in[ib] & im) != 0, &st);
			if (ib == 0 && im == 0x04) skip = 0;
			if (!skip) { if (s) out[ob] |= (uint8_t)om; om >>= 1; if (!om) { om = 0x80; ob++; } }
		}
	for (int n = 0; n < 5; n++) { int s = scr_bit(0, &st); if (s) out[ob] |= (uint8_t)om; om >>= 1; if (!om) { om = 0x80; ob++; } }
}
void il2p_descramble(const uint8_t *in, uint8_t *out, int len)
{
	int st = 0x1F0;
	memset(out, 0, (size_t)len);
	for (int b = 0; b < len; b++) for (int m = 0x80; m; m >>= 1) if (dscr_bit((in[b] & m) != 0, &st)) out[b] |= (uint8_t)m;
}

// ---- header fields: bit "bit" of consecutive header bytes, the least significant in byte lsb ----
static void set_f(uint8_t *h, int bit, int lsb, int width, int v) { while (width > 0 && v) { if (v & 1) h[lsb] |= (uint8_t)(1 << bit); v >>= 1; lsb--; width--; } }
static int get_f(const uint8_t *h, int bit, int lsb, int width)
{
	int r = 0; lsb -= width - 1;
	while (width-- > 0) { r <<= 1; if (h[lsb] & (1 << bit)) r |= 1; lsb++; }
	return r;
}
#define GET_UI(h)	get_f(h, 6, 0, 1)
#define GET_PID(h)	get_f(h, 6, 4, 4)
#define GET_CTRL(h)	get_f(h, 6, 11, 7)
#define GET_FEC(h)	get_f(h, 7, 0, 1)
#define GET_TYPE(h)	get_f(h, 7, 1, 1)
#define GET_COUNT(h)	get_f(h, 7, 11, 10)

static int pid_enc(int pid)
{
	if ((pid & 0x30) == 0x20 || (pid & 0x30) == 0x10) return 0x2;
	switch (pid) { case 0x01: return 0x3; case 0x06: return 0x4; case 0x07: return 0x5; case 0x08: return 0x6;
		       case 0xCC: return 0xB; case 0xCD: return 0xC; case 0xCE: return 0xD; case 0xCF: return 0xE; case 0xF0: return 0xF; }
	return -1;
}
static const uint8_t pid_dec[16] = { 0xF0, 0xF0, 0x20, 0x01, 0x06, 0x07, 0x08, 0xF0, 0xF0, 0xF0, 0xF0, 0xCC, 0xCD, 0xCE, 0xCF, 0xF0 };

// ---- payload blocks ----
typedef struct { int blocks, small, large, nlarge, parity; } lay_t;
static int layout(lay_t *p, int size, int maxfec)	// encoded size, 0 none, -1 invalid
{
	memset(p, 0, sizeof *p);
	if (size < 0 || size > 1023) return -1;
	if (!size) return 0;
	p->blocks = maxfec ? (size + 238) / 239 : (size + 246) / 247;
	p->small = size / p->blocks; p->large = p->small + 1;
	p->nlarge = size - p->blocks * p->small;
	if (maxfec) p->parity = 16;
	else if (p->small <= 61) p->parity = 2;
	else if (p->small <= 123) p->parity = 4;
	else if (p->small <= 185) p->parity = 6;
	else if (p->small <= 247) p->parity = 8;
	else return -1;
	return (p->blocks - p->nlarge) * (p->small + p->parity) + p->nlarge * (p->large + p->parity);
}

// ---- the CRC: the AX.25 FCS as four Hamming(7,4) code words, high nibble first ----
static const uint8_t ham[16] = { 0x00, 0x71, 0x62, 0x13, 0x54, 0x25, 0x36, 0x47, 0x38, 0x49, 0x5A, 0x2B, 0x6C, 0x1D, 0x0E, 0x7F };
static uint16_t fcs16(const uint8_t *p, int n)
{
	uint16_t c = 0xFFFF;
	while (n--) { c ^= *p++; for (int i = 0; i < 8; i++) c = c & 1 ? (uint16_t)((c >> 1) ^ 0x8408) : (uint16_t)(c >> 1); }
	return (uint16_t)~c;
}
static int unham(uint8_t c)		// the nearest code word's nibble (single bit errors corrected)
{
	int best = 0, err = 8;
	for (int v = 0; v < 16; v++) { int x = (ham[v] ^ c) & 0x7F, e = 0; while (x) { x &= x - 1; e++; } if (e < err) { err = e; best = v; } }
	return best;
}

int il2p_encode(const uint8_t *frame, int len, uint8_t *out, int max)
{
	int ae = 0;
	for (int i = 0; i + 7 <= len && i < 70; i += 7) if (frame[i + 6] & 1) { ae = i + 7; break; }
	if (ae < 14 || ae + 2 > len || frame[ae] != 0x03) return 0;	// UI frames only
	int pid4 = pid_enc(frame[ae + 1]), type1 = ae == 14 && pid4 >= 0;
	for (int k = 0; k < 6 && type1; k++) {				// the calls must exist in DEC SIXBIT
		int a = frame[k] >> 1, b = frame[7 + k] >> 1;
		if (a < ' ' || a > '_' || b < ' ' || b > '_') type1 = 0;
	}
	uint8_t hdr[IL2P_HDR];
	memset(hdr, 0, sizeof hdr);
	const uint8_t *pl; int plen;
	if (type1) {
		for (int k = 0; k < 6; k++) { hdr[k] = (uint8_t)((frame[k] >> 1) - ' '); hdr[6 + k] = (uint8_t)((frame[7 + k] >> 1) - ' '); }
		hdr[12] = (uint8_t)((((frame[6] >> 1) & 0x0F) << 4) | ((frame[13] >> 1) & 0x0F));
		set_f(hdr, 6, 0, 1, 1);					// UI
		set_f(hdr, 6, 4, 4, pid4);
		set_f(hdr, 6, 11, 7, (1 << 2) | (5 << 3));		// UI, no poll, command
		pl = frame + ae + 2; plen = len - ae - 2;
	} else { pl = frame; plen = len; }			// type 0: the whole frame is the payload
	if (plen > 1023) return 0;
	set_f(hdr, 7, 1, 1, type1);
	set_f(hdr, 7, 11, 10, plen);				// FEC level 0: parity sized to the blocks
	lay_t L;
	int enc = layout(&L, plen, 0);
	if (enc < 0 || IL2P_HDR_ALL + enc + IL2P_CRC > max) return 0;
	il2p_scramble(hdr, out, IL2P_HDR);
	rs_encode(0, IL2P_HDR_PAR, out, IL2P_HDR, out + IL2P_HDR);
	uint8_t *po = out + IL2P_HDR_ALL, scr[256];
	for (int b = 0; b < L.blocks; b++) {			// the large blocks first
		int sz = b < L.nlarge ? L.large : L.small;
		il2p_scramble(pl, scr, sz);
		memcpy(po, scr, (size_t)sz);
		rs_encode(0, L.parity, scr, sz, po + sz);
		pl += sz; po += sz + L.parity;
	}
	uint16_t f = fcs16(frame, len);
	*po++ = ham[f >> 12 & 15]; *po++ = ham[f >> 8 & 15]; *po++ = ham[f >> 4 & 15]; *po++ = ham[f & 15];
	return (int)(po - out);
}

int il2p_header(const uint8_t *rx, uint8_t hdr[IL2P_HDR])
{
	uint8_t b[IL2P_HDR_ALL];
	memcpy(b, rx, sizeof b);
	int e = rs_decode(0, IL2P_HDR_PAR, b, IL2P_HDR_ALL, 0);
	if (e < 0) return -1;
	il2p_descramble(b, hdr, IL2P_HDR);
	return e;
}

int il2p_payload_size(const uint8_t hdr[IL2P_HDR])
{
	int n = GET_COUNT(hdr);
	if (n > IL2P_RX_PAYLOAD) return -1;
	lay_t L;
	int e = layout(&L, n, GET_FEC(hdr));
	if (e > IL2P_RX_ENC || e < 0) return -1;
	if (!e && !GET_TYPE(hdr)) return -1;			// type 0 always has a payload
	return e;
}

int il2p_decode(const uint8_t hdr[IL2P_HDR], uint8_t *enc, const uint8_t crc[IL2P_CRC], uint8_t *frame, int max, int *fixed)
{
	int type = GET_TYPE(hdr), n = GET_COUNT(hdr), fx = fixed ? *fixed : 0;
	if (n > IL2P_RX_PAYLOAD) return 0;
	if (!type && (n > max || n < 15)) return 0;	// (EA7JRS: 15, an S or U frame)
	if (type && (GET_PID(hdr) <= 1 || !GET_UI(hdr) || n + 16 > max)) return 0;
	uint8_t *out = type ? frame + 16 : frame;		// the payload straight into the frame (no copies: RAM)
	if (n) {
		lay_t L;
		if (layout(&L, n, GET_FEC(hdr)) <= 0) return 0;
		uint8_t *pi = enc, *po = out;
		for (int b = 0; b < L.blocks; b++) {		// each block corrected where it lies, then descrambled out
			int sz = b < L.nlarge ? L.large : L.small;
			int e = rs_decode(0, L.parity, pi, sz + L.parity, 0);
			if (e < 0) return 0;
			fx += e;
			il2p_descramble(pi, po, sz);
			pi += sz + L.parity; po += sz;
		}
	}
	int len = n;
	if (type) {
		int cmd = (GET_CTRL(hdr) & 0x04) != 0;
		for (int side = 0; side < 2; side++) {			// 0 the destination, 1 the source
			uint8_t *a = frame + 7 * side;
			const uint8_t *c = hdr + 6 * side;
			int cl = 6;
			while (cl > 0 && !(c[cl - 1] & 0x3F)) cl--;
			for (int k = 0; k < 6; k++) {
				int ch = k < cl ? (c[k] & 0x3F) + ' ' : ' ';
				if (!((ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9') || ch == ' ')) return 0;
				a[k] = (uint8_t)(ch << 1);
			}
			int ssid = side ? hdr[12] & 15 : hdr[12] >> 4 & 15, cbit = side ? !cmd : cmd;
			a[6] = (uint8_t)(0x60 | ssid << 1 | (cbit ? 0x80 : 0) | side);
		}
		frame[14] = 0x03; frame[15] = pid_dec[GET_PID(hdr)];
		len = 16 + n;
	}
	uint16_t want = fcs16(frame, len), got = (uint16_t)(unham(crc[0]) << 12 | unham(crc[1]) << 8 | unham(crc[2]) << 4 | unham(crc[3]));
	if (fixed) *fixed = fx;
	if (got != want && fx) return 0;			// no CRC (an older sender): only a frame that came through clean
	return len;
}
