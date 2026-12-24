// SPDX-License-Identifier: GPL-3.0-or-later
// Reed-Solomon (src/rs8.c) on the PC: a clean codeword, five errors corrected, and the erasure count bounded by
// NROOTS. decode_rs_8 once walked lambda[] and the other stack arrays past their end for no_eras above 32
// (the 1222 sweep), so a caller-controlled no_eras must be refused, not decoded.
#include <stdio.h>
#include <string.h>
#include "../src/rs8.h"
static int fails, checks;
#define CHECK(c, m) do { checks++; if (!(c)) { printf("FAIL %s\n", m); fails++; } else printf("ok   %s\n", m); } while (0)

int main(void)
{
	uint8_t data[255], parity[32];
	int eras[32];
	for (int i = 0; i < 223; i++) data[i] = (uint8_t)(i * 7 + 3);
	memset(data + 223, 0, 32);
	encode_rs_8(data, parity, 0);
	memcpy(data + 223, parity, 32);

	CHECK(decode_rs_8(data, eras, 0, 0) == 0, "a clean codeword: no errors");
	data[10] ^= 0x55; data[20] ^= 0x11; data[30] ^= 0x22; data[40] ^= 0x44; data[50] ^= 0x88;
	CHECK(decode_rs_8(data, eras, 0, 0) == 5, "five wrong bytes: five corrected");
	CHECK(data[10] == (uint8_t)(10 * 7 + 3) && data[50] == (uint8_t)(50 * 7 + 3), "the five bytes put back");

	// the erasure count: 32 is the last the arrays hold, 33 and above are refused
	CHECK(decode_rs_8(data, eras, 32, 0) >= 0, "no_eras = 32 (NROOTS) is accepted");
	CHECK(decode_rs_8(data, eras, 33, 0) == -1, "no_eras = 33 is refused");
	CHECK(decode_rs_8(data, eras, 40, 0) == -1, "no_eras = 40 is refused (the 1222 sweep)");
	CHECK(decode_rs_8(data, eras, 255, 0) == -1, "no_eras = 255 is refused");
	CHECK(decode_rs_8(data, eras, -1, 0) == -1, "no_eras = -1 is refused");
	printf(fails ? "%d of %d FAILED\n" : "all %d passed\n", fails ? fails : checks, checks);
	return fails != 0;
}
