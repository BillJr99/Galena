// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Manuel - EA7JRS
// WaveX DM-32 APRS: AX.25 frames and the 1200 baud bit layer (see ax25.h).
#include "ax25.h"
#include "mini.h"

uint16_t ax25_fcs(const uint8_t *p, int n)
{
	uint16_t c = 0xFFFF;
	while (n-- > 0) { c ^= *p++; for (int i = 0; i < 8; i++) c = c & 1 ? (uint16_t)((c >> 1) ^ 0x8408) : (uint16_t)(c >> 1); }
	return (uint16_t)~c;
}

int ax25_addr_end(const uint8_t *f, int len)
{
	for (int i = 0; i + 7 <= len && i < 70; i += 7) if (f[i + 6] & 1) return i + 7 >= 14 ? i + 7 : 0;
	return 0;
}
int ax25_is_ui(const uint8_t *f, int len)
{
	int a = ax25_addr_end(f, len);
	return a && a + 2 <= len && f[a] == 0x03 && f[a + 1] == 0xF0;
}

void ax25_put_addr(uint8_t *a, const char *call, int ssid, int last, int hbit)
{
	int i = 0;
	for (; i < 6 && call[i]; i++) { char c = call[i]; if (c >= 'a' && c <= 'z') c = (char)(c - 32); a[i] = (uint8_t)(c << 1); }
	for (; i < 6; i++) a[i] = ' ' << 1;
	a[6] = (uint8_t)(0x60 | (ssid & 15) << 1 | (hbit ? 0x80 : 0) | (last ? 1 : 0));
}

int ax25_get_addr(const uint8_t *a, char *out)
{
	int n = 0;
	for (int i = 0; i < 6; i++) { char c = (char)(a[i] >> 1); if (c != ' ') out[n++] = c; }
	int s = (a[6] >> 1) & 15;
	if (s) { out[n++] = '-'; if (s >= 10) out[n++] = '1'; out[n++] = (char)('0' + s % 10); }
	out[n] = 0;
	return n;
}

int ax25_parse_call(const char *s, int n, char *call, int *ssid)
{
	int dash = n, v = 0;
	for (int i = 0; i < n; i++) if (s[i] == '-') { dash = i; break; }
	if (dash < 1 || dash > 6) return 0;
	for (int i = 0; i < dash; i++) {
		char c = s[i];
		if (c >= 'a' && c <= 'z') c = (char)(c - 32);
		if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9'))) return 0;
		call[i] = c;
	}
	call[dash] = 0;
	if (dash < n) {
		if (n - dash - 1 < 1 || n - dash - 1 > 2) return 0;
		for (int i = dash + 1; i < n; i++) { if (s[i] < '0' || s[i] > '9') return 0; v = v * 10 + s[i] - '0'; }
		if (v > 15) return 0;
	}
	*ssid = v;
	return 1;
}

void ax25_normalize(uint8_t *f, int len)
{
	int a = ax25_addr_end(f, len);
	if (!a) return;
	f[6] = (uint8_t)((f[6] & 0x1F) | 0xE0);			// destination: C = 1
	f[13] = (uint8_t)((f[13] & 0x1F) | 0x60);		// source: C = 0
	for (int i = 20; i < a; i += 7) f[i] = (uint8_t)(f[i] | 0x60);	// digipeaters: the reserved bits
}

int ax25_from_tnc2(const char *s, uint8_t *out, int max)
{
	const char *gt = 0, *colon = 0;
	for (const char *p = s; *p; p++) { if (*p == '>' && !gt) gt = p; if (*p == ':') { colon = p; break; } }
	if (!gt || !colon || gt > colon) return 0;
	char call[8]; int ssid, n = 0, ndig = 0;
	const char *item[9]; int ilen[9], cnt = 0;
	for (const char *p = gt + 1; p < colon && cnt < 9; ) {
		const char *c = p;
		while (c < colon && *c != ',') c++;
		item[cnt] = p; ilen[cnt] = (int)(c - p); cnt++;
		p = c + 1;
	}
	if (cnt < 1) return 0;
	ndig = cnt - 1;
	int info = (int)strlen(colon + 1);
	if (7 * (2 + ndig) + 2 + info > max) return 0;
	if (!ax25_parse_call(item[0], ilen[0], call, &ssid)) return 0;
	ax25_put_addr(out + n, call, ssid, 0, 0); n += 7;
	if (!ax25_parse_call(s, (int)(gt - s), call, &ssid)) return 0;
	ax25_put_addr(out + n, call, ssid, ndig == 0, 0); n += 7;
	for (int d = 0; d < ndig; d++) {
		int l = ilen[d + 1], h = l > 0 && item[d + 1][l - 1] == '*';
		if (!ax25_parse_call(item[d + 1], l - h, call, &ssid)) return 0;
		ax25_put_addr(out + n, call, ssid, d == ndig - 1, h); n += 7;
	}
	// a '*' marks the last digipeater used: the ones before it were used too
	for (int d = ndig - 1, seen = 0; d >= 0; d--) { if (out[14 + 7 * d + 6] & 0x80) seen = 1; else if (seen) out[14 + 7 * d + 6] |= 0x80; }
	out[n++] = 0x03; out[n++] = 0xF0;
	memcpy(out + n, colon + 1, (size_t)info);
	return n + info;
}

int ax25_to_tnc2(const uint8_t *f, int len, char *out, int max)
{
	if (!ax25_is_ui(f, len)) return 0;
	int a = ax25_addr_end(f, len), il = len - a - 2, nd = (a - 14) / 7, last_h = -1, n = 0;
	if (max < 24 + 11 * nd + il) return 0;
	n += ax25_get_addr(f + 7, out + n); out[n++] = '>';
	n += ax25_get_addr(f, out + n);
	for (int d = 0; d < nd; d++) if (f[14 + 7 * d + 6] & 0x80) last_h = d;
	for (int d = 0; d < nd; d++) { out[n++] = ','; n += ax25_get_addr(f + 14 + 7 * d, out + n); if (d == last_h) out[n++] = '*'; }
	out[n++] = ':';
	for (int i = 0; i < il; i++) out[n++] = (char)f[a + 2 + i];
	out[n] = 0;
	return n;
}

// ---- transmit ----
typedef struct { uint8_t *out; int max, nb, over; uint8_t level, ones; ax25_sink_fn sink; void *ctx; } bw_t;
static void raw(bw_t *w, int x)
{
	if (w->sink) { w->sink(x, w->ctx); w->nb++; return; }
	if (w->nb >= w->max * 8) { w->over = 1; return; }
	if (!(w->nb & 7)) w->out[w->nb >> 3] = 0;
	if (x) w->out[w->nb >> 3] |= (uint8_t)(0x80 >> (w->nb & 7));
	w->nb++;
}
static void nrzi(bw_t *w, int b) { if (!b) w->level ^= 1; raw(w, w->level); }	// a 0 changes the tone
static void flag(bw_t *w) { for (int i = 0; i < 8; i++) nrzi(w, (0x7E >> i) & 1); w->ones = 0; }
static void byte_raw(bw_t *w, uint8_t v) { for (int i = 0; i < 8; i++) nrzi(w, (v >> i) & 1); w->ones = 0; }	// LSB first, no stuffing
static void byte_stuffed(bw_t *w, uint8_t v)
{
	for (int i = 0; i < 8; i++) {
		int b = (v >> i) & 1;
		nrzi(w, b);
		if (b) { if (++w->ones == 5) { nrzi(w, 0); w->ones = 0; } } else w->ones = 0;
	}
}
static void byte_il2p(bw_t *w, uint8_t v) { for (int i = 7; i >= 0; i--) raw(w, (v >> i) & 1); }	// MSB first, as it is

static int tx_plain(const uint8_t *f, int len, int lead, bw_t w)
{
	for (int i = 0; i < lead; i++) flag(&w);
	for (int i = 0; i < len; i++) byte_stuffed(&w, f[i]);
	uint16_t c = ax25_fcs(f, len);
	byte_stuffed(&w, (uint8_t)c); byte_stuffed(&w, (uint8_t)(c >> 8));
	flag(&w); flag(&w);
	return w.over ? 0 : w.nb;
}
static union { uint8_t blk[FX25_BLOCK]; uint8_t body[300]; } scratch;	// (one at a time; IL2P: frames up to about 270 bytes, longer ones go as AX.25)
static int tx_fx25(const uint8_t *f, int len, int check, int lead, bw_t w)
{
	uint8_t *blk = scratch.blk;
	uint8_t chk[FX25_MAX_CHECK];
	int used = fx25_stuff(f, len, blk);			// (it pads the rest of FX25_MAX_DATA with flag bits)
	int tag = used ? fx25_pick_tag(check, used) : 0;
	if (!tag) return 0;
	int k = fx25_tag_data(tag), nr = fx25_tag_check(tag);
	memset(blk + k, 0, (size_t)(FX25_BLOCK - k));		// the bytes not sent are zeros
	rs_encode(1, nr, blk, FX25_BLOCK - nr, chk);
	for (int i = 0; i < lead; i++) flag(&w);
	uint64_t tv = fx25_tag_value(tag);
	for (int i = 0; i < 8; i++) byte_raw(&w, (uint8_t)(tv >> (8 * i)));
	for (int i = 0; i < k; i++) byte_raw(&w, blk[i]);
	for (int i = 0; i < nr; i++) byte_raw(&w, chk[i]);
	flag(&w); flag(&w);
	return w.over ? 0 : w.nb;
}
static int tx_il2p(const uint8_t *f, int len, int lead, bw_t w)
{
	uint8_t *body = scratch.body;
	int n = il2p_encode(f, len, body, sizeof scratch.body);
	if (!n) return 0;
	for (int i = 0; i < lead; i++) byte_il2p(&w, 0x55);
	byte_il2p(&w, (uint8_t)(IL2P_SYNC >> 16)); byte_il2p(&w, (uint8_t)(IL2P_SYNC >> 8)); byte_il2p(&w, (uint8_t)IL2P_SYNC);
	for (int i = 0; i < n; i++) byte_il2p(&w, body[i]);
	byte_il2p(&w, 0x55); byte_il2p(&w, 0x55);
	return w.over ? 0 : w.nb;
}
static int tx_any(const uint8_t *f, int len, int fec, int lead, bw_t w)
{
	int n = 0;
	// FX.25 or IL2P: only if the frame fits (decided before a bit goes out, so a stream never starts twice)
	if (fec >= FEC_FX25_16 && fec <= FEC_FX25_64) {
		uint8_t tmp[FX25_MAX_DATA];
		int used = fx25_stuff(f, len, tmp);
		if (used && fx25_pick_tag(16 << (fec - FEC_FX25_16), used)) n = tx_fx25(f, len, 16 << (fec - FEC_FX25_16), lead, w);
	} else if (fec == FEC_IL2P) n = tx_il2p(f, len, lead, w);
	return n ? n : tx_plain(f, len, lead, w);
}
int ax25_tx_bits(const uint8_t *f, int len, int fec, int lead, uint8_t *out, int max)
{
	bw_t w = { out, max, 0, 0, 1, 0, 0, 0 };
	return tx_any(f, len, fec, lead, w);
}
int ax25_tx_stream(const uint8_t *f, int len, int fec, int lead, ax25_sink_fn sink, void *ctx)
{
	bw_t w = { 0, 0, 0, 0, 1, 0, sink, ctx };
	return tx_any(f, len, fec, lead, w);
}

// ---- receive ----
// EA7JRS (Copyright (C) 2026 Manuel - EA7JRS): a frame whose FCS fails by one wrong bit, or two side by side (a wrong
// tone sample flips two bits through NRZI), is put right, as Dire Wolf's FIX_BITS does: the FCS is linear, so the
// difference between the FCS of the frame and the one received (the syndrome) is that of the wrong bits alone, and a
// bit k bits before the end gives the register 0x8408 after k more zero bits. Only a frame that then reads as an APRS
// one (sane addresses, UI, PID F0, text) is taken: 2 x 8 x len tries would let about one noise frame in 8 through.
// The FCS's own bits wrong: the frame itself is right. Bits lost or added (bit stuffing) can't be put right this way
int ax25_fix_bits = 1;
static uint16_t crc_step(uint16_t c) { return c & 1 ? (uint16_t)((c >> 1) ^ 0x8408) : (uint16_t)(c >> 1); }
static int sane(const uint8_t *f, int len)
{
	int a = ax25_addr_end(f, len);
	if (!a || a > 70 || a + 3 > len || f[a] != 0x03 || f[a + 1] != 0xF0) return 0;
	for (int i = 0; i < a; i += 7) {
		int sp = 0;
		for (int k = 0; k < 6; k++) {
			uint8_t b = f[i + k]; char ch = (char)(b >> 1);
			if (b & 1) return 0;
			if (ch == ' ') { if (!k) return 0; sp = 1; continue; }
			if (sp || !((ch >= 'A' && ch <= 'Z') || (ch >= '0' && ch <= '9'))) return 0;
		}
		if (i + 7 < a && (f[i + 6] & 1)) return 0;
	}
	for (int i = a + 2; i < len; i++) { uint8_t b = f[i]; if (!(b == '\r' || b == '\n' || (b >= 0x1C && b <= 0x7F))) return 0; }
	return 1;
}
static int fix_bits(uint8_t *f, int fl, uint16_t fcs)
{
	uint16_t s = (uint16_t)(ax25_fcs(f, fl) ^ fcs);
	if (!s) return 0;
	for (int b = 0; b < 16; b++) {			// the FCS's own bits: one, or two side by side
		if (s == (uint16_t)(1u << b) || (b < 15 && s == (uint16_t)(3u << b))) return sane(f, fl);
	}
	uint16_t e = 0x8408, prev = 0;			// the last data bit, then back one bit at a time
	for (int j = 8 * fl - 1; j >= 0; j--) {
		int pair = j < 8 * fl - 1 && s == (uint16_t)(e ^ prev);
		if (s == e || pair) {
			f[j >> 3] ^= (uint8_t)(1 << (j & 7));
			if (pair) f[(j + 1) >> 3] ^= (uint8_t)(1 << ((j + 1) & 7));
			if (sane(f, fl)) return 1;
			f[j >> 3] ^= (uint8_t)(1 << (j & 7));
			if (pair) f[(j + 1) >> 3] ^= (uint8_t)(1 << ((j + 1) & 7));
		}
		prev = e; e = crc_step(e);
	}
	return 0;
}
static void hdlc_bit(ax25_rx_t *r, ax25_hdlc_t *h, int bit, int from_fx)
{
	if (bit) {
		if (h->ones < 255) h->ones++;
		if (h->ones >= 7) { h->synced = 0; h->nbits = 0; return; }	// abort
		if (h->synced) {
			if ((h->nbits >> 3) >= AX25_MAX + 3) { h->synced = 0; h->nbits = 0; return; }
			if (!(h->nbits & 7)) h->buf[h->nbits >> 3] = 0;
			h->buf[h->nbits >> 3] |= (uint8_t)(1 << (h->nbits & 7));
			h->nbits++;
		}
		return;
	}
	if (h->ones == 6) {					// a flag: 0111 1110
		if (h->synced && h->nbits >= 7 && !((h->nbits - 7) & 7)) {
			int n = (h->nbits - 7) >> 3;
			if (n >= 17) {		// (EA7JRS: 15 bytes and the FCS: an AX.25 S or U frame, SABM, UA, RR, DISC; was 16)
				int fl = n - 2;
				uint16_t fcs = (uint16_t)(h->buf[fl] | h->buf[fl + 1] << 8);
				if (ax25_fcs(h->buf, fl) == fcs) {
					ax25_fec_t *x = r->fec;
					if (!from_fx) {			// straight from the line (inside an FX.25 block: say so)
						int in_fx = x && x->fx_on;
						if (x) { x->last_len = (int16_t)fl; x->last_fcs = fcs; x->fx_hdlc_seen = (uint8_t)in_fx; }
						r->frames[in_fx ? RXK_FX25 : RXK_AX25]++;
						if (r->cb) r->cb(h->buf, fl, in_fx ? RXK_FX25 : RXK_AX25, 0, r->ctx);
					} else if (!(x->fx_hdlc_seen && fl == x->last_len && fcs == x->last_fcs)) {
						r->frames[RXK_FX25]++; r->fixed++;	// only the Reed-Solomon code got this one
						if (r->cb) r->cb(h->buf, fl, RXK_FX25, 1, r->ctx);
					}
				} else if (!from_fx && ax25_fix_bits && fix_bits(h->buf, fl, fcs)) {	// (EA7JRS: one or two bits put right)
					r->frames[RXK_AX25]++; r->fixed++;
					if (r->cb) r->cb(h->buf, fl, RXK_AX25, 1, r->ctx);
				}
			}
		}
		h->synced = 1; h->nbits = 0;
	} else if (h->ones != 5 && h->synced) {			// (after five ones a stuffed zero: dropped)
		if ((h->nbits >> 3) >= AX25_MAX + 3) { h->synced = 0; h->nbits = 0; h->ones = 0; return; }
		if (!(h->nbits & 7)) h->buf[h->nbits >> 3] = 0;
		h->nbits++;
	}
	h->ones = 0;
}

static ax25_hdlc_t fx_hdlc;		// the frame inside an FX.25 block (read at once, when the block is complete)
static void fx_bit(ax25_rx_t *r, ax25_fec_t *x, int b)
{
	if (!x->fx_on) {
		x->tag = x->tag >> 1 | (uint64_t)b << 63;
		int t = fx25_match_tag(x->tag);
		if (t) {
			x->fx_tag = (uint8_t)t; x->fx_on = 1; x->fx_pos = 0; x->fx_hdlc_seen = 0;
			x->fx_left = (uint16_t)((fx25_tag_data(t) + fx25_tag_check(t)) * 8);
			memset(x->fx_buf, 0, sizeof x->fx_buf);
		}
		return;
	}
	if (b) x->fx_buf[x->fx_pos >> 3] |= (uint8_t)(1 << (x->fx_pos & 7));
	x->fx_pos++;
	if (--x->fx_left) return;
	int k = fx25_tag_data(x->fx_tag), nr = fx25_tag_check(x->fx_tag);
	memmove(x->fx_buf + FX25_BLOCK - nr, x->fx_buf + k, (size_t)nr);	// data, zeros, check
	memset(x->fx_buf + k, 0, (size_t)(FX25_BLOCK - nr - k));
	if (fx25_decode_block(nr, x->fx_buf, k) >= 0) {
		fx_hdlc.synced = 0; fx_hdlc.nbits = 0; fx_hdlc.ones = 0;
		for (int i = 0; i < k; i++) for (int j = 0; j < 8; j++) hdlc_bit(r, &fx_hdlc, (x->fx_buf[i] >> j) & 1, 1);
	}
	x->fx_on = 0; x->tag = 0;
}

static int pop24(uint32_t v) { int n = 0; v &= 0xFFFFFF; while (v) { v &= v - 1; n++; } return n; }
static void il_bit(ax25_rx_t *r, ax25_fec_t *x, int b)
{
	x->acc = (x->acc << 1 | (uint32_t)b) & 0xFFFFFF;
	if (!x->il_state) {
		if (pop24(x->acc ^ IL2P_SYNC) <= 1) x->il_inv = 0;
		else if (pop24(~x->acc ^ IL2P_SYNC) <= 1) x->il_inv = 1;
		else return;
		x->il_state = 1; x->il_bc = 0; x->il_n = 0;
		return;
	}
	if (++x->il_bc < 8) return;
	x->il_bc = 0;
	uint8_t by = (uint8_t)(x->il_inv ? ~x->acc : x->acc);
	if (x->il_state == 1) {					// the header
		x->il_rhdr[x->il_n++] = by;
		if (x->il_n < IL2P_HDR_ALL) return;
		int e = il2p_header(x->il_rhdr, x->il_hdr), sz = e < 0 ? -1 : il2p_payload_size(x->il_hdr);
		if (sz < 0) { x->il_state = 0; return; }
		x->il_hfix = (uint8_t)e; x->il_need = (uint16_t)sz; x->il_n = 0;
		x->il_state = sz ? 2 : 3;
	} else if (x->il_state == 2) {				// the payload
		x->il_pay[x->il_n++] = by;
		if (x->il_n >= x->il_need) { x->il_state = 3; x->il_n = 0; }
	} else {						// the CRC
		x->il_crc[x->il_n++] = by;
		if (x->il_n < IL2P_CRC) return;
		x->il_state = 0;
		uint8_t *f = fx_hdlc.buf;			// (free between FX.25 blocks: one decode at a time)
		int fixed = x->il_hfix, n = il2p_decode(x->il_hdr, x->il_pay, x->il_crc, f, sizeof fx_hdlc.buf, &fixed);
		fx_hdlc.synced = 0;
		if (n >= 15) { r->frames[RXK_IL2P]++; if (fixed) r->fixed++; if (r->cb) r->cb(f, n, RXK_IL2P, fixed, r->ctx); }
	}
}

void ax25_rx_init(ax25_rx_t *r, ax25_fec_t *fec, ax25_rx_fn cb, void *ctx)
{
	memset(r, 0, sizeof *r);
	r->cb = cb; r->ctx = ctx; r->fec = fec;
	if (fec) { memset(fec, 0, sizeof *fec); fec->last_len = -1; }
}

void ax25_rx_bit(ax25_rx_t *r, int tone)
{
	tone = tone ? 1 : 0;
	int bit = tone == r->prev;				// NRZI: no change = 1
	r->prev = (uint8_t)tone;
	if (r->fec) { il_bit(r, r->fec, tone); fx_bit(r, r->fec, bit); }	// IL2P: the tone as it is
	hdlc_bit(r, &r->h, bit, 0);
}
