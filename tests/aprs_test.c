// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Manuel - EA7JRS
// WaveX DM-32 APRS on the PC: the bit layer (AX.25, FX.25, IL2P+CRC), the AFSK demodulator with noise, and the APRS
// formats. Build and run: make test
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include "../src/ax25.h"
#include "../src/afsk.h"
void aprs_fmt_tests(int *checks, int *fails);

static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

// ---- a frame through the bit layer, with errors on the line ----
static uint8_t got_f[400]; static int got_len, got_kind, got_fixed, got_n;
static void on_frame(const uint8_t *f, int len, int kind, int fixed, void *ctx)
{ (void)ctx; memcpy(got_f, f, (size_t)len); got_len = len; got_kind = kind; got_fixed = fixed; got_n++; }
static int bit_at(const uint8_t *b, int i) { return (b[i >> 3] >> (7 - (i & 7))) & 1; }

static int plain_rx;			// 1: a receiver without FX.25 / IL2P (an old TNC)
static uint8_t sbits[2000]; static int snb;
static void sink(int tone, void *ctx) { (void)ctx; if (!(snb & 7)) sbits[snb >> 3] = 0; if (tone) sbits[snb >> 3] |= (uint8_t)(0x80 >> (snb & 7)); snb++; }
static int through_bits(const uint8_t *f, int len, int fec, int flips, int seed)
{
	static uint8_t bits[2000];
	int nb = ax25_tx_bits(f, len, fec, 8, bits, sizeof bits);
	snb = 0;
	int ns = ax25_tx_stream(f, len, fec, 8, sink, 0);
	if (ns != nb || memcmp(sbits, bits, (size_t)(nb + 7) / 8)) { printf("FAIL stream != buffer (fec %d)\n", fec); return -1; }
	srand((unsigned)seed);
	// errors in a burst in the middle of the frame (one bit in 40 from a third of the way in)
	for (int k = 0; k < flips; k++) { int i = nb / 3 + k * 40; if (i < nb - 40) bits[i >> 3] ^= (uint8_t)(0x80 >> (i & 7)); }
	static ax25_rx_t rx; static ax25_fec_t fx;
	ax25_rx_init(&rx, plain_rx ? 0 : &fx, on_frame, 0);
	got_n = 0; got_len = 0;
	for (int i = 0; i < nb; i++) ax25_rx_bit(&rx, bit_at(bits, i));
	for (int i = 0; i < 64; i++) ax25_rx_bit(&rx, i & 1);	// flush
	return got_n;
}

// ---- AFSK synthesis at 8 kHz, with de-emphasis and noise ----
static int16_t audio[200000]; static int nau;
static void synth(const uint8_t *bits, int nb, double noise, int deemph, int seed)
{
	double ph = 0, t = 0, y = 0; srand((unsigned)seed);
	nau = 0;
	for (int i = 0; i < 800; i++) audio[nau++] = (int16_t)(noise * 8000 * ((rand() / (double)RAND_MAX) - 0.5));
	for (int i = 0; i < nb; i++) {
		double f = bit_at(bits, i) ? 1200 : 2200;
		t += 8000.0 / 1200.0;
		while (t >= 1) {
			ph += 2 * M_PI * f / 8000;
			double s = sin(ph);
			if (deemph) { y += 0.35 * (s - y); s = y * 1.8; }	// a 6 dB/octave tilt above about 500 Hz
			double r = noise * 8000 * (((rand() + rand() + rand()) / (3.0 * RAND_MAX)) - 0.5) * 2;
			audio[nau++] = (int16_t)(s * 8000 + r);
			t -= 1;
		}
	}
	for (int i = 0; i < 800; i++) audio[nau++] = (int16_t)(noise * 8000 * ((rand() / (double)RAND_MAX) - 0.5));
}
static uint8_t af_f[400]; static int af_len, af_kind, af_n, af_fixed;
static void on_afsk(const uint8_t *f, int len, int kind, int fixed) { memcpy(af_f, f, (size_t)len); af_len = len; af_kind = kind; af_fixed = fixed; af_n++; }

static int over_air(const uint8_t *f, int len, int fec, double noise, int deemph, int seed)
{
	static uint8_t bits[2000];
	int nb = ax25_tx_bits(f, len, fec, 30, bits, sizeof bits);
	synth(bits, nb, noise, deemph, seed);
	afsk_init(on_afsk); af_n = 0;
	for (int i = 0; i < nau; i += 256) afsk_samples(audio + i, nau - i < 256 ? nau - i : 256);
	return af_n && af_len == len && !memcmp(af_f, f, (size_t)len);
}

static void test_bits(void)
{
	uint8_t f[400]; char t[400];
	int n = ax25_from_tnc2("EA7JRS-9>APZWVX,WIDE1-1,WIDE2-1:!3630.50N/00612.25W>WaveX DM-32", f, sizeof f);
	CHECK(n == 61, "tnc2 -> frame %d", n);
	CHECK(ax25_to_tnc2(f, n, t, sizeof t) && !strcmp(t, "EA7JRS-9>APZWVX,WIDE1-1,WIDE2-1:!3630.50N/00612.25W>WaveX DM-32"), "frame -> tnc2 %s", t);
	n = ax25_from_tnc2("EA7JRS-9>APZWVX,EA7URC-3*,WIDE2-1:>test", f, sizeof f);
	ax25_to_tnc2(f, n, t, sizeof t);
	CHECK(!strcmp(t, "EA7JRS-9>APZWVX,EA7URC-3*,WIDE2-1:>test"), "digi used %s", t);
	ax25_normalize(f, n);
	const char *names[] = { "AX.25", "FX.25/16", "FX.25/32", "FX.25/64", "IL2P+CRC" };
	for (int fec = 0; fec < FEC_N; fec++) {
		int ok = through_bits(f, n, fec, 0, 1);
		CHECK(ok == 1 && got_len == n && !memcmp(got_f, f, (size_t)n), "%s clean: %d frames, len %d", names[fec], ok, got_len);
		CHECK(fec == 0 ? got_kind == RXK_AX25 : fec == 4 ? got_kind == RXK_IL2P : got_kind == RXK_FX25, "%s kind %d", names[fec], got_kind);
	}
	// errors: plain AX.25 loses the frame; FX.25 and IL2P correct it
	CHECK(through_bits(f, n, FEC_AX25, 3, 2) == 0, "AX.25 with 3 errors should fail");
	CHECK(through_bits(f, n, FEC_FX25_16, 3, 2) == 1 && got_fixed && !memcmp(got_f, f, (size_t)n), "FX.25/16 with 3 errors");
	CHECK(through_bits(f, n, FEC_FX25_32, 9, 2) == 1 && !memcmp(got_f, f, (size_t)n), "FX.25/32 with 9 errors");
	CHECK(through_bits(f, n, FEC_FX25_64, 20, 2) == 1 && !memcmp(got_f, f, (size_t)n), "FX.25/64 with 20 errors");
	CHECK(through_bits(f, n, FEC_IL2P, 1, 2) == 1 && got_kind == RXK_IL2P && !memcmp(got_f, f, (size_t)n), "IL2P with 1 error");
	// an old TNC (no FX.25) still reads the AX.25 frame inside an FX.25 block; it can't read IL2P
	plain_rx = 1;
	for (int fec = FEC_FX25_16; fec <= FEC_FX25_64; fec++)
		CHECK(through_bits(f, n, fec, 0, 1) == 1 && got_kind == RXK_AX25 && !memcmp(got_f, f, (size_t)n), "%s read as AX.25", names[fec]);
	CHECK(through_bits(f, n, FEC_IL2P, 0, 1) == 0, "IL2P read by an AX.25 receiver?");
	plain_rx = 0;
	// IL2P+CRC: a sender without the CRC is read when nothing needed correcting, not otherwise
	{
		uint8_t body[400], crc[4], hdr[IL2P_HDR], out[400];
		int bl = il2p_encode(f, n, body, sizeof body), fixed;
		memcpy(crc, body + bl - 4, 4);
		CHECK(il2p_header(body, hdr) == 0, "header");
		int ps = il2p_payload_size(hdr);
		fixed = 0; CHECK(il2p_decode(hdr, body + IL2P_HDR_ALL, crc, out, sizeof out, &fixed) == n && !memcmp(out, f, (size_t)n), "IL2P+CRC decode");
		uint8_t bad[4] = { 0x55, 0x55, 0x55, 0x55 };
		bl = il2p_encode(f, n, body, sizeof body);
		fixed = 0; CHECK(il2p_decode(hdr, body + IL2P_HDR_ALL, bad, out, sizeof out, &fixed) == n, "no CRC, clean: read");
		bl = il2p_encode(f, n, body, sizeof body); body[IL2P_HDR_ALL + ps / 2] ^= 0x10;
		fixed = 0; CHECK(il2p_decode(hdr, body + IL2P_HDR_ALL, bad, out, sizeof out, &fixed) == 0, "no CRC and corrected: refused");
		bl = il2p_encode(f, n, body, sizeof body); body[IL2P_HDR_ALL + ps / 2] ^= 0x10;
		fixed = 0; CHECK(il2p_decode(hdr, body + IL2P_HDR_ALL, crc, out, sizeof out, &fixed) == n && fixed == 1, "CRC and corrected: read");
	}
	// a longer frame with digipeaters: IL2P type 0 header
	int m = ax25_from_tnc2("EA7JRS-7>APZWVX,EA7URC-3*,WIDE1*,WIDE2-1::EA7JRS-9 :This is a longer message to check the blocks{12", f, sizeof f);
	ax25_normalize(f, m);
	CHECK(through_bits(f, m, FEC_IL2P, 0, 3) == 1 && got_len == m && !memcmp(got_f, f, (size_t)m), "IL2P type 0");
	// a 256-byte frame: too long for FX.25 16 check bytes plus stuffing? it must still go (as AX.25 if need be)
	char big[300]; strcpy(big, "EA7JRS>APZWVX:>"); for (int i = 0; i < 240; i++) big[15 + i] = (char)('A' + i % 26); big[255] = 0;
	m = ax25_from_tnc2(big, f, sizeof f);
	CHECK(through_bits(f, m, FEC_FX25_64, 0, 4) == 1 && got_len == m, "long frame falls back");
}

static void test_air(void)
{
	uint8_t f[400];
	int n = ax25_from_tnc2("EA7JRS-9>APZWVX,WIDE1-1,WIDE2-1:=3630.50N/00612.25W>090/036/A=000123 WaveX DM-32 test", f, sizeof f);
	ax25_normalize(f, n);
	const char *names[] = { "AX.25", "FX.25/16", "FX.25/32", "FX.25/64", "IL2P+CRC" };
	for (int fec = 0; fec < FEC_N; fec++) {
		CHECK(over_air(f, n, fec, 0.0, 0, 1), "%s clean audio", names[fec]);
		CHECK(over_air(f, n, fec, 0.0, 1, 1), "%s de-emphasised audio", names[fec]);
	}
	// noise: count the frames that come through at each level, per mode
	printf("  noise   AX.25  FX/16  FX/32  FX/64  IL2P   (of 40, de-emphasised audio)\n");
	for (double nz = 0.5; nz <= 1.01; nz += 0.1) {
		printf("  %4.1f ", nz);
		int got[FEC_N];
		for (int fec = 0; fec < FEC_N; fec++) {
			got[fec] = 0;
			for (int s = 0; s < 40; s++) got[fec] += over_air(f, n, fec, nz, 1, 100 + s);
			printf("  %5d", got[fec]);
		}
		printf("\n");
		// EA7JRS: plain AX.25 with one or two bits put right (ax25.c fix_bits): 27 and 11 of 40 at 0.5 and 0.6 before
		if (nz < 0.55) CHECK(got[0] >= 34, "AX.25 at noise 0.5 with bits put right: %d of 40 (27 without)", got[0]);
		if (nz > 0.55 && nz < 0.65) CHECK(got[0] >= 20, "AX.25 at noise 0.6 with bits put right: %d of 40 (11 without)", got[0]);
	}
	printf("  slicer stats: AX.25 %u FX.25 %u IL2P %u corrected %u dupes %u\n", afsk_stats.frames[0], afsk_stats.frames[1], afsk_stats.frames[2], afsk_stats.fixed, afsk_stats.dupes);
}

// 1.5: afsk_busy (APRS setup's Packet sound Off): on from the packet's preamble, off 150 ms after it, not on in noise
static int16_t nz_buf[8000];
static void noise_fill(double noise, int seed) { srand((unsigned)seed); for (int i = 0; i < 8000; i++) nz_buf[i] = (int16_t)(noise * 8000 * (((rand() + rand() + rand()) / (3.0 * RAND_MAX)) - 0.5) * 2); }
static void test_busy(void)
{
	uint8_t f[400];
	int n = ax25_from_tnc2("EA7JRS-9>APZWVX,WIDE1-1,WIDE2-1:=3630.50N/00612.25W>090/036/A=000123 WaveX DM-32 test", f, sizeof f);
	ax25_normalize(f, n);
	static uint8_t bits[2000];
	for (int s = 0; s < 6; s++) {
		double nz = s < 3 ? 0.0 : 0.45;
		int nb = ax25_tx_bits(f, n, FEC_AX25, 30, bits, sizeof bits);
		synth(bits, nb, nz, 1, 200 + s);
		afsk_init(on_afsk); af_n = 0;
		int first = -1, off = -1, end = nau - 800;	// (800 samples of noise on each side; 30 flags = 1600 samples)
		for (int i = 0; i < nau; i++) { afsk_samples(audio + i, 1); if (afsk_busy() && first < 0) first = i; }
		noise_fill(nz > 0 ? nz : 0.3, 300 + s);
		for (int i = 0; i < 8000 && off < 0; i++) { afsk_samples(nz_buf + i, 1); if (!afsk_busy()) off = nau + i; }
		CHECK(af_n == 1, "busy test %d: the frame decoded (%d)", s, af_n);
		CHECK(first > 800 && first < 800 + 600, "busy test %d: on in the preamble (sample %d)", s, first);
		CHECK(off > end + 1100 && off < end + (nz > 0 ? 6400 : 3200), "busy test %d: off %d ms after the packet", s, (off - end) / 8);
		printf("  busy test %d (noise %.2f): on %d ms into the preamble, off %d ms after the packet\n", s, nz, (first - 800) / 8, (off - end) / 8);
	}
	{						// a packet too noisy to read: still over within 3 s of its flags
		int nb = ax25_tx_bits(f, n, FEC_AX25, 30, bits, sizeof bits), first = -1, off = -1, t = 0;
		synth(bits, nb, 0.7, 1, 77);
		afsk_init(on_afsk); af_n = 0;
		for (int i = 0; i < nau; i++, t++) { afsk_samples(audio + i, 1); if (afsk_busy() && first < 0) first = t; if (first >= 0 && off < 0 && !afsk_busy()) off = t; }
		for (int k = 0; k < 4 && off < 0; k++) { noise_fill(0.7, 500 + k); for (int i = 0; i < 8000; i++, t++) { afsk_samples(nz_buf + i, 1); if (first >= 0 && off < 0 && !afsk_busy()) off = t; } }
		printf("  busy, unreadable packet: %d frames, on at %d ms, off %d ms later\n", af_n, first / 8, first >= 0 ? (off - first) / 8 : -1);
		CHECK(first >= 0 && off > first && off - first < 8000 * 33 / 10, "an unreadable packet: busy from %d, %d ms", first, (off - first) / 8);
	}
	for (int s = 0; s < 4; s++) {			// noise alone, 4 x 10 s: never a packet
		afsk_init(on_afsk); int on = 0;
		for (int k = 0; k < 10; k++) { noise_fill(0.4 + 0.2 * s, 400 + 10 * s + k); for (int i = 0; i < 8000; i++) { afsk_samples(nz_buf + i, 1); on += afsk_busy(); } }
		CHECK(on == 0, "busy in noise alone (%.1f): %d samples", 0.4 + 0.2 * s, on);
	}
}

int main(void)
{
	test_bits();
	test_air();
	test_busy();
	aprs_fmt_tests(&checks, &fails);
	printf("%d checks, %d failed\n", checks, fails);
	return fails != 0;
}
