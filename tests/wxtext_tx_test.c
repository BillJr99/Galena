// SPDX-License-Identifier: GPL-3.0-or-later
// src/wxtext.c:161: the transmit ring must hold a whole two-part message. A packet is 480 bits = 5120 symbols
// (10 2/3 a bit), so a 26..50 character message queues two packets = 10240 symbols, padded to a multiple of
// 144 = 10368. QN was 8192, so the second packet wrapped the ring and overwrote the first before the physical
// layer read a symbol: both packets went out corrupt. This reads the queued symbols back as the far end would.
#include <stdio.h>
#include <string.h>
#include "../src/wxtext.c"

#define MAXSYM 16384
static uint8_t sym[MAXSYM];
static int nsym;
static int get_bit(int b)			// the first symbol of bit b (3 bits = 32 symbols)
{
	int s = sym[(32 * b) / 3];
	return ((s == 1) ? 1 : 0) ^ inv_tx;
}
static int get_byte(int i)			// byte i of the stream, MSB first
{
	int v = 0;
	for (int k = 0; k < 8; k++) v = (v << 1) | get_bit(8 * i + k);
	return v;
}
static int fails, n;
static void ck(const char *what, int ok) { n++; if (!ok) { printf("FAIL %s\n", what); fails++; } }
int main(void)
{
	char msg[41]; for (int i = 0; i < 40; i++) msg[i] = (char)('A' + i % 26); msg[40] = 0;
	wxtext_init(1);
	ck("send accepted", wxtext_send(msg) == 1);
	ck("queued for transmission", wxtext_poll(200, 0) == 1);
	uint8_t o[36];
	while (wxtext_chunk(o)) for (int i = 0; i < 36; i++) for (int j = 0; j < 4; j++)
		sym[nsym++] = (uint8_t)((o[i] >> (6 - 2 * j)) & 3);
	printf("symbols: %d (a two-part message wants 10368)\n", nsym);
	for (int pk = 0; pk < 2; pk++) {
		int base = 60 * pk;			// 60 bytes a packet on the air
		int okp = 1, oks = 1;
		for (int i = 0; i < 16; i++) if (get_byte(base + i) != 0x55) okp = 0;
		if (get_byte(base + 16) != 0x30 || get_byte(base + 17) != 0x72 ||
		    get_byte(base + 18) != 0x57 || get_byte(base + 19) != 0x6C) oks = 0;
		uint8_t raw[32], p[32];
		for (int i = 0; i < 32; i++) raw[i] = (uint8_t)get_byte(base + 20 + i);
		for (int i = 0; i < 32; i++) p[i] = raw[i ^ swap_tx];	// the BK4819 sends its FIFO words swapped
		scramble(p);
		int okm = p[0] == 0xB5 && p[29] == sum(p) && p[1] == 1 && p[2] == wxt.out_id &&
			  p[3] == (uint8_t)((pk << 4) | 2);
		for (int i = 0; i < 25 && okm; i++) {
			int k = pk * 25 + i;
			if (k < 40) okm = p[4 + i] == (uint8_t)msg[k]; else okm = p[4 + i] == 0;
		}
		int okx = get_byte(base + 52) == 0x55 && get_byte(base + 53) == 0x55;
		int okc = 1; for (int i = 0; i < 6; i++) if (get_byte(base + 54 + i) != 0xAA) okc = 0;
		char what[64];
		sprintf(what, "packet %d preamble", pk + 1); ck(what, okp);
		sprintf(what, "packet %d sync", pk + 1); ck(what, oks);
		sprintf(what, "packet %d header, text and checksum", pk + 1); ck(what, okm);
		sprintf(what, "packet %d the 2 extra bytes", pk + 1); ck(what, okx);
		sprintf(what, "packet %d carrier", pk + 1); ck(what, okc);
	}
	if (fails) { printf("wxtext_tx_test: %d of %d failed\n", fails, n); return 1; }
	printf("wxtext_tx_test: all %d passed\n", n);
	return 0;
}
