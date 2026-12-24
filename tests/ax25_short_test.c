// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Manuel - EA7JRS
// AX.25 S and U frames (src/ax25.c, src/il2p.c): SABM, UA, DISC and RR are 15 bytes (two addresses and the control
// field), what a connected-mode program (Winlink over packet: Pat, Winlink Express) sends first. Each goes through the
// tone bits as plain AX.25, FX.25 and IL2P and must come out of the receiver whole; a 14-byte frame (no control field)
// must not. Before, the receiver wanted 16 bytes (18 with the FCS) and dropped them all.
#include <stdio.h>
#include <string.h>
#include "../src/ax25.h"
static int fails, n;
static void check(const char *what, int ok) { n++; if (!ok) { printf("FAIL %s\n", what); fails++; } else printf("ok   %s\n", what); }
static uint8_t got[400]; static int ngot, gotn;
static void rx(const uint8_t *f, int len, int kind, int fixed, void *ctx) { (void)kind; (void)fixed; (void)ctx; memcpy(got, f, (size_t)len); gotn = len; ngot++; }
static int through(const uint8_t *f, int len, int fec)
{
	static uint8_t bits[6000 / 8 + 64]; static ax25_fec_t fx; ax25_rx_t r;
	int nb = ax25_tx_bits(f, len, fec, 24, bits, (int)sizeof bits);
	ax25_rx_init(&r, &fx, rx, 0); ngot = 0; gotn = 0;
	for (int i = 0; i < 64; i++) ax25_rx_bit(&r, i & 1);	// some noise-like tones first
	for (int i = 0; i < nb; i++) ax25_rx_bit(&r, (bits[i >> 3] >> (7 - (i & 7))) & 1);
	for (int i = 0; i < 64; i++) ax25_rx_bit(&r, 1);
	return ngot >= 1 && gotn == len && !memcmp(got, f, (size_t)len);
}
int main(void)
{
	uint8_t f[16];
	ax25_put_addr(f, "N0RMS", 10, 0, 0); f[6] |= 0x80;	// destination, a command (C bit set)
	ax25_put_addr(f + 7, "N0CALL", 1, 1, 0);
	static const struct { const char *name; uint8_t c; } ctl[] = { { "SABM", 0x3F }, { "UA", 0x73 }, { "DISC", 0x53 }, { "RR", 0x21 } };
	static const char *fn[] = { "AX.25", "FX.25", "IL2P" }; static const int fv[] = { FEC_AX25, FEC_FX25_16, FEC_IL2P };
	for (int k = 0; k < 4; k++) for (int j = 0; j < 3; j++) {
		f[14] = ctl[k].c;
		char m[48]; snprintf(m, sizeof m, "%s (15 bytes) through %s", ctl[k].name, fn[j]);
		check(m, through(f, 15, fv[j]));
	}
	check("14 bytes (no control field): not a frame", !through(f, 14, FEC_AX25));
	if (fails) { printf("ax25_short_test: %d of %d failed\n", fails, n); return 1; }
	printf("ax25_short_test: all %d passed\n", n);
	return 0;
}
