// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: DMR voice privacy (crypt.h). The schemes as RadioFoundry measured them on air (MIT, core/dmr/dmrAes.c,
// dmrPrivacy.c) and DM32-nxdn-p25's Enhanced Privacy; the Basic Privacy key table is DSD-FME's include/bp.h
// (Copyright (C) 2010 DSD Author, ISC license: permission to use, copy, modify and distribute with this notice).
#include <string.h>
#include "crypt.h"

const char *const priv_names[PRIV_N] = { "Off", "Moto Basic", "Basic 16-bit", "Moto Enhanced", "AES-128", "AES-256" };
static const uint8_t SBOX[256] = {
	0x63, 0x7c, 0x77, 0x7b, 0xf2, 0x6b, 0x6f, 0xc5, 0x30, 0x01, 0x67, 0x2b, 0xfe, 0xd7, 0xab, 0x76,
	0xca, 0x82, 0xc9, 0x7d, 0xfa, 0x59, 0x47, 0xf0, 0xad, 0xd4, 0xa2, 0xaf, 0x9c, 0xa4, 0x72, 0xc0,
	0xb7, 0xfd, 0x93, 0x26, 0x36, 0x3f, 0xf7, 0xcc, 0x34, 0xa5, 0xe5, 0xf1, 0x71, 0xd8, 0x31, 0x15,
	0x04, 0xc7, 0x23, 0xc3, 0x18, 0x96, 0x05, 0x9a, 0x07, 0x12, 0x80, 0xe2, 0xeb, 0x27, 0xb2, 0x75,
	0x09, 0x83, 0x2c, 0x1a, 0x1b, 0x6e, 0x5a, 0xa0, 0x52, 0x3b, 0xd6, 0xb3, 0x29, 0xe3, 0x2f, 0x84,
	0x53, 0xd1, 0x00, 0xed, 0x20, 0xfc, 0xb1, 0x5b, 0x6a, 0xcb, 0xbe, 0x39, 0x4a, 0x4c, 0x58, 0xcf,
	0xd0, 0xef, 0xaa, 0xfb, 0x43, 0x4d, 0x33, 0x85, 0x45, 0xf9, 0x02, 0x7f, 0x50, 0x3c, 0x9f, 0xa8,
	0x51, 0xa3, 0x40, 0x8f, 0x92, 0x9d, 0x38, 0xf5, 0xbc, 0xb6, 0xda, 0x21, 0x10, 0xff, 0xf3, 0xd2,
	0xcd, 0x0c, 0x13, 0xec, 0x5f, 0x97, 0x44, 0x17, 0xc4, 0xa7, 0x7e, 0x3d, 0x64, 0x5d, 0x19, 0x73,
	0x60, 0x81, 0x4f, 0xdc, 0x22, 0x2a, 0x90, 0x88, 0x46, 0xee, 0xb8, 0x14, 0xde, 0x5e, 0x0b, 0xdb,
	0xe0, 0x32, 0x3a, 0x0a, 0x49, 0x06, 0x24, 0x5c, 0xc2, 0xd3, 0xac, 0x62, 0x91, 0x95, 0xe4, 0x79,
	0xe7, 0xc8, 0x37, 0x6d, 0x8d, 0xd5, 0x4e, 0xa9, 0x6c, 0x56, 0xf4, 0xea, 0x65, 0x7a, 0xae, 0x08,
	0xba, 0x78, 0x25, 0x2e, 0x1c, 0xa6, 0xb4, 0xc6, 0xe8, 0xdd, 0x74, 0x1f, 0x4b, 0xbd, 0x8b, 0x8a,
	0x70, 0x3e, 0xb5, 0x66, 0x48, 0x03, 0xf6, 0x0e, 0x61, 0x35, 0x57, 0xb9, 0x86, 0xc1, 0x1d, 0x9e,
	0xe1, 0xf8, 0x98, 0x11, 0x69, 0xd9, 0x8e, 0x94, 0x9b, 0x1e, 0x87, 0xe9, 0xce, 0x55, 0x28, 0xdf,
	0x8c, 0xa1, 0x89, 0x0d, 0xbf, 0xe6, 0x42, 0x68, 0x41, 0x99, 0x2d, 0x0f, 0xb0, 0x54, 0xbb, 0x16,
};
static const uint16_t BP_KEYS[256] = {
	0x0000, 0x1F00, 0xE300, 0xFC00, 0x2503, 0x3A03, 0xC603, 0xD903,
	0x4A05, 0x5505, 0xA905, 0xB605, 0x6F06, 0x7006, 0x8C06, 0x9306,
	0x2618, 0x3918, 0xC518, 0xDA18, 0x031B, 0x1C1B, 0xE01B, 0xFF1B,
	0x6C1D, 0x731D, 0x8F1D, 0x901D, 0x491E, 0x561E, 0xAA1E, 0xB51E,
	0x4B28, 0x5428, 0xA828, 0xB728, 0x6E2B, 0x712B, 0x8D2B, 0x922B,
	0x012D, 0x1E2D, 0xE22D, 0xFD2D, 0x242E, 0x3B2E, 0xC72E, 0xD82E,
	0x6D30, 0x7230, 0x8E30, 0x9130, 0x4833, 0x5733, 0xAB33, 0xB433,
	0x2735, 0x3835, 0xC435, 0xDB35, 0x0236, 0x1D36, 0xE136, 0xFE36,
	0x2B49, 0x3449, 0xC849, 0xD749, 0x0E4A, 0x114A, 0xED4A, 0xF24A,
	0x614C, 0x7E4C, 0x824C, 0x9D4C, 0x444F, 0x5B4F, 0xA74F, 0xB84F,
	0x0D51, 0x1251, 0xEE51, 0xF151, 0x2852, 0x3752, 0xCB52, 0xD452,
	0x4754, 0x5854, 0xA454, 0xBB54, 0x6257, 0x7D57, 0x8157, 0x9E57,
	0x6061, 0x7F61, 0x8361, 0x9C61, 0x4562, 0x5A62, 0xA662, 0xB962,
	0x2A64, 0x3564, 0xC964, 0xD664, 0x0F67, 0x1067, 0xEC67, 0xF367,
	0x4679, 0x5979, 0xA579, 0xBA79, 0x637A, 0x7C7A, 0x807A, 0x9F7A,
	0x0C7C, 0x137C, 0xEF7C, 0xF07C, 0x297F, 0x367F, 0xCA7F, 0xD57F,
	0x4D89, 0x5289, 0xAE89, 0xB189, 0x688A, 0x778A, 0x8B8A, 0x948A,
	0x078C, 0x188C, 0xE48C, 0xFB8C, 0x228F, 0x3D8F, 0xC18F, 0xDE8F,
	0x6B91, 0x7491, 0x8891, 0x9791, 0x4E92, 0x5192, 0xAD92, 0xB292,
	0x2194, 0x3E94, 0xC294, 0xDD94, 0x0497, 0x1B97, 0xE797, 0xF897,
	0x06A1, 0x19A1, 0xE5A1, 0xFAA1, 0x23A2, 0x3CA2, 0xC0A2, 0xDFA2,
	0x4CA4, 0x53A4, 0xAFA4, 0xB0A4, 0x69A7, 0x76A7, 0x8AA7, 0x95A7,
	0x20B9, 0x3FB9, 0xC3B9, 0xDCB9, 0x05BA, 0x1ABA, 0xE6BA, 0xF9BA,
	0x6ABC, 0x75BC, 0x89BC, 0x96BC, 0x4FBF, 0x50BF, 0xACBF, 0xB3BF,
	0x66C0, 0x79C0, 0x85C0, 0x9AC0, 0x43C3, 0x5CC3, 0xA0C3, 0xBFC3,
	0x2CC5, 0x33C5, 0xCFC5, 0xD0C5, 0x09C6, 0x16C6, 0xEAC6, 0xF5C6,
	0x84D0, 0x85DF, 0x8AD3, 0x8BDC, 0xB6D5, 0xB7DA, 0xB8D6, 0xB9D9,
	0xD0DA, 0xD1D5, 0xDED9, 0xDFD6, 0xE2DF, 0xE3D0, 0xECDC, 0xEDD3,
	0x2DE8, 0x32E8, 0xCEE8, 0xD1E8, 0x08EB, 0x17EB, 0xEBEB, 0xF4EB,
	0x67ED, 0x78ED, 0x84ED, 0x9BED, 0x42EE, 0x5DEE, 0xA1EE, 0xBEEE,
	0x0BF0, 0x14F0, 0xE8F0, 0xF7F0, 0x2EF3, 0x31F3, 0xCDF3, 0xD2F3,
	0x41F5, 0x5EF5, 0xA2F5, 0xBDF5, 0x64F6, 0x7BF6, 0x87F6, 0x98F6,
};

static int type, txon;
static uint16_t bkey;
static uint8_t kid, key[32];

// ---- AES (FIPS-197), encrypt only: OFB needs no decryption ----
static uint8_t rk[240];
static int nr;
static uint8_t xt(uint8_t x) { return (uint8_t)((x << 1) ^ ((x & 0x80) ? 0x1B : 0)); }
void aes_init(const uint8_t *k, int bits)
{
	int nk = bits / 32; uint8_t rcon = 1;
	nr = nk + 6;
	memcpy(rk, k, (size_t)nk * 4);
	for (int i = nk; i < 4 * (nr + 1); i++) {
		uint8_t t[4]; memcpy(t, &rk[(i - 1) * 4], 4);
		if (i % nk == 0) { uint8_t t0 = t[0]; t[0] = (uint8_t)(SBOX[t[1]] ^ rcon); t[1] = SBOX[t[2]]; t[2] = SBOX[t[3]]; t[3] = SBOX[t0]; rcon = xt(rcon); }
		else if (nk > 6 && i % nk == 4) for (int j = 0; j < 4; j++) t[j] = SBOX[t[j]];
		for (int j = 0; j < 4; j++) rk[i * 4 + j] = (uint8_t)(rk[(i - nk) * 4 + j] ^ t[j]);
	}
}
void aes_block(const uint8_t in[16], uint8_t out[16])
{
	uint8_t s[16], t[16];
	for (int i = 0; i < 16; i++) s[i] = (uint8_t)(in[i] ^ rk[i]);
	for (int r = 1; r <= nr; r++) {
		for (int c = 0; c < 4; c++) for (int w = 0; w < 4; w++) t[4 * c + w] = SBOX[s[4 * ((c + w) & 3) + w]];
		if (r != nr) for (int c = 0; c < 4; c++) {
			uint8_t *q = &t[4 * c], a0 = q[0], a1 = q[1], a2 = q[2], a3 = q[3], all = (uint8_t)(a0 ^ a1 ^ a2 ^ a3);
			q[0] = (uint8_t)(a0 ^ all ^ xt((uint8_t)(a0 ^ a1))); q[1] = (uint8_t)(a1 ^ all ^ xt((uint8_t)(a1 ^ a2)));
			q[2] = (uint8_t)(a2 ^ all ^ xt((uint8_t)(a2 ^ a3))); q[3] = (uint8_t)(a3 ^ all ^ xt((uint8_t)(a3 ^ a0)));
		}
		for (int i = 0; i < 16; i++) s[i] = (uint8_t)(t[i] ^ rk[16 * r + i]);
	}
	memcpy(out, s, 16);
}

static int is_mi(void) { return type == PRIV_EP || type == PRIV_AES128 || type == PRIV_AES256; }
static uint8_t alg_id(void) { return type == PRIV_EP ? 0x21 : type == PRIV_AES128 ? 0x24 : 0x25; }
void crypt_set(int t, uint16_t bk, uint8_t id, const uint8_t k[32], int tx)
{
	type = t >= 0 && t < PRIV_N ? t : 0; bkey = bk; kid = id; txon = tx && type;
	memcpy(key, k, 32);
	if (type == PRIV_AES128) aes_init(key, 128);
	if (type == PRIV_AES256) aes_init(key, 256);
}
int crypt_type(void) { return type; }
int crypt_tx_on(void) { return txon; }

// ---- the MI sequence and the superframe keystream (126 bytes, 7 a frame) ----
static uint32_t mi_next(uint32_t m)
{
	for (int i = 0; i < 32; i++) {
		uint32_t b;
		if (type == PRIV_EP) b = ((m >> 31) ^ (m >> 3) ^ (m >> 1)) & 1u;
		else { uint32_t t = m & 0x80200003u; t ^= t >> 16; t ^= t >> 8; t ^= t >> 4; t ^= t >> 2; t ^= t >> 1; b = t & 1u; }
		m = (m << 1) | b;
	}
	return m;
}
static uint8_t ks[128];
static void make_ks(uint32_t mi)	// the superframe whose MI (first IV word) is mi
{
	if (type == PRIV_EP) {
		uint8_t st[256], sd[9]; memcpy(sd, key, 5);
		for (int i = 0; i < 4; i++) sd[5 + i] = (uint8_t)(mi >> (24 - 8 * i));
		for (int i = 0; i < 256; i++) st[i] = (uint8_t)i;
		uint8_t j = 0;
		for (int i = 0; i < 256; i++) { uint8_t x = st[i]; j = (uint8_t)(j + x + sd[i % 9]); st[i] = st[j]; st[j] = x; }
		j = 0;
		for (int n = 0; n < 256 + 126; n++) {
			uint8_t i = (uint8_t)(n + 1), x = st[i]; j = (uint8_t)(j + x); uint8_t y = st[j]; st[i] = y; st[j] = x;
			if (n >= 256) ks[n - 256] = st[(uint8_t)(x + y)];
		}
		return;
	}
	uint8_t b[16]; uint32_t w = mi;
	for (int k = 0; k < 4; k++) { b[4 * k] = (uint8_t)(w >> 24); b[4 * k + 1] = (uint8_t)(w >> 16); b[4 * k + 2] = (uint8_t)(w >> 8); b[4 * k + 3] = (uint8_t)w; w = mi_next(w); }
	for (int n = 0; n < 16 + 126; n += 16) {	// OFB; the first block skipped
		aes_block(b, b);
		for (int i = 0; i < 16; i++) if (n + i >= 16 && n + i - 16 < 126) ks[n + i - 16] = b[i];
	}
}
static void xor_frame(uint8_t bits[49], int fi)
{
	if (type == PRIV_BASIC) {
		uint64_t k = BP_KEYS[bkey & 0xFF]; k = ((k & 0xFF0F) << 32) | (k << 16) | k;
		for (int i = 0; i < 48; i++) bits[i] ^= (uint8_t)((k >> (47 - i)) & 1);
	} else if (type == PRIV_ANYTONE) {
		uint16_t k = (uint16_t)((~bkey & 0xF0F0) | ((((bkey >> 8) + 8) & 0x0F) << 8) | ((bkey + 8) & 0x0F));
		int p = fi * 49;
		for (int i = 0; i < 49; i++, p++) bits[i] ^= (uint8_t)((k >> (15 - (p & 15))) & 1);
	} else {
		const uint8_t *k = &ks[7 * fi];
		for (int i = 0; i < 49; i++) bits[i] ^= (uint8_t)((k[i >> 3] >> (7 - (i & 7))) & 1);
	}
}
static int silent_or_zero(const uint8_t *b)	// Anytone leaves silence (and zeroed frames) clear
{
	static const uint8_t S[7] = { 0xF8, 0x01, 0xA9, 0x9F, 0x8C, 0xE0, 0x80 };
	int s = 1, z = 1;
	for (int i = 0; i < 49; i++) { if (b[i] != ((S[i >> 3] >> (7 - (i & 7))) & 1)) s = 0; if (i >= 24 && i < 44 && b[i]) z = 0; }
	return s || z;
}

// ---- receive ----
static int rx_priv, rx_pi, rx_ok, rx_sf, ks_sf = -1;
static uint32_t rx_mi, ms_a; static int have_a;
void crypt_rx_call(int lc_private) { rx_priv = lc_private; }
// 1.1.2: a voice LC header starts a new call clear (its PI header, if any, follows it): one encrypted call used to
// leave every later clear call muted as "ENCRYPTED (no key)"
void crypt_rx_new(int lc_private) { rx_priv = lc_private; rx_pi = 0; rx_ok = 0; rx_sf = -1; ks_sf = -1; have_a = 0; }
void crypt_rx_pi(const volatile uint8_t *pi)
{
	uint32_t mi = (uint32_t)pi[3] << 24 | (uint32_t)pi[4] << 16 | (uint32_t)pi[5] << 8 | pi[6];
	rx_pi = 1; rx_mi = mi; rx_sf = -1; ks_sf = -1; have_a = 0;
	uint8_t a = pi[0];
	rx_ok = is_mi() && pi[2] == kid && mi && ((a & 0xDF) == (alg_id() & 0xDF) || (type == PRIV_EP && a == 0x01));
}
void crypt_rx_burst_a(uint32_t ms)
{
	if (!rx_pi) return;
	if (!have_a) rx_sf = 0;
	else { uint32_t gap = ms - ms_a; int n = (int)((gap + 180) / 360); rx_sf += n < 1 ? 1 : n; }	// superframes missed in a fade
	ms_a = ms; have_a = 1;
	if (rx_sf > 4000) rx_ok = 0;
}
int crypt_rx_state(void) { return rx_pi ? (rx_ok ? 1 : 2) : rx_priv ? (type == PRIV_BASIC || type == PRIV_ANYTONE ? 1 : 2) : 0; }
int crypt_rx_frame(uint8_t bits[49], int burst, int f)
{
	int vi = burst >= 1 && burst <= 6 ? burst - 1 : 0, fi = vi * 3 + f;
	if (rx_pi) {
		if (!rx_ok || rx_sf < 0) return 0;
		if (ks_sf != rx_sf) { uint32_t m = rx_mi; for (int i = 0; i < rx_sf; i++) m = mi_next(m); make_ks(m); ks_sf = rx_sf; }
		xor_frame(bits, fi);
		return 1;
	}
	if (!rx_priv) return 1;				// clear
	if (type == PRIV_BASIC) { xor_frame(bits, fi); return 1; }
	if (type == PRIV_ANYTONE) { if (!silent_or_zero(bits)) xor_frame(bits, fi); return 1; }
	return 0;					// private, and not a scheme we can undo without its PI header
}

// ---- transmit ----
static uint32_t tx_mi, tx_ks_mi; static int tx_ks_sf = -1;
uint8_t crypt_tx_begin(uint32_t seed, uint8_t pi[10], uint32_t dst)
{
	tx_ks_sf = -1;
	if (!txon || !is_mi()) return 0;
	uint8_t b[16] = { 0 };				// a fresh MI: the key encrypting the time and our ID (ARC4: mixed)
	for (int i = 0; i < 4; i++) b[i] = (uint8_t)(seed >> (8 * i));
	if (type != PRIV_EP) { aes_block(b, b); tx_mi = (uint32_t)b[0] << 24 | (uint32_t)b[1] << 16 | (uint32_t)b[2] << 8 | b[3]; }
	else { tx_mi = seed * 2654435761u ^ (uint32_t)key[0] << 24 ^ (uint32_t)key[4]; tx_mi = mi_next(tx_mi); }
	if (!tx_mi) tx_mi = 1;
	pi[0] = alg_id(); pi[1] = 0x10; pi[2] = kid;
	pi[3] = (uint8_t)(tx_mi >> 24); pi[4] = (uint8_t)(tx_mi >> 16); pi[5] = (uint8_t)(tx_mi >> 8); pi[6] = (uint8_t)tx_mi;
	pi[7] = (uint8_t)(dst >> 16); pi[8] = (uint8_t)(dst >> 8); pi[9] = (uint8_t)dst;
	return 1;
}
void crypt_tx_frame(uint8_t bits[49], int sf, int fi)
{
	if (!txon) return;
	if (is_mi()) {
		if (tx_ks_sf != sf) { uint32_t m = tx_mi; if (sf == tx_ks_sf + 1 && tx_ks_sf >= 0) m = mi_next(tx_ks_mi); else for (int i = 0; i < sf; i++) m = mi_next(m); tx_ks_mi = m; make_ks(m); tx_ks_sf = sf; }
	}
	if (type == PRIV_ANYTONE && silent_or_zero(bits)) return;
	xor_frame(bits, fi);
}
static uint32_t golay24(uint32_t d)	// AMBE C0: Golay(23,12), 0xC75, plus even parity
{
	uint32_t r = d << 11;
	for (int i = 22; i >= 11; i--) if (r & (1u << i)) r ^= 0xC75u << (i - 11);
	uint32_t c = ((d << 11) | r) << 1, p = c; p ^= p >> 16; p ^= p >> 8; p ^= p >> 4; p ^= p >> 2; p ^= p >> 1;
	return c | (p & 1);
}
void crypt_tx_late(uint8_t *voice, int sf, int vi)
{
	if (!txon || !is_mi()) return;
	if (tx_ks_sf != sf) return;
	uint32_t mi = mi_next(tx_ks_mi);		// the next superframe's MI
	uint8_t crc = 0;
	for (int bit = 31; bit >= 0; bit--) { unsigned fb = ((mi >> bit) ^ (crc >> 3)) & 1u; crc = (uint8_t)(((crc << 1) & 15) ^ (fb ? 3 : 0)); }
	uint16_t d[3] = { (uint16_t)(mi >> 20), (uint16_t)((mi >> 8) & 0xFFF), (uint16_t)(((mi & 0xFF) << 4) | (crc ^ 15)) };
	for (int f = 0; f < 3; f++) {
		unsigned p = d[f] & 0xDC; p ^= p >> 4; p ^= p >> 2; p ^= p >> 1;
		uint32_t w = golay24(d[f]) ^ ((p & 1u) * 0x201u);
		unsigned nb = (w >> (4 * (5 - vi))) & 15;
		uint8_t *fr = &voice[9 * f];
		fr[8] = (uint8_t)((fr[8] & 0xEE) | ((nb >> 3) & 1) | ((nb & 4) << 2));
		fr[7] = (uint8_t)((fr[7] & 0xEE) | ((nb >> 1) & 1) | ((nb & 1) << 4));
	}
}
