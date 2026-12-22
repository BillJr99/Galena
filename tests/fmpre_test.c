// SPDX-License-Identifier: GPL-3.0-or-later
// FM presets (src/fmpre.h): add, duplicate, full, delete keeps them packed.   cc -o t tests/fmpre_test.c && ./t
#include <stdio.h>
#include <string.h>
#include "../src/fmpre.h"
static int bad;
#define CK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); bad++; } } while (0)
int main(void)
{
	uint8_t x[FMP_BYTES + 1]; memset(x, 0, sizeof x); x[FMP_BYTES] = 0xA5;	// (one byte past: never touched)
	CK(fmp_count(x) == 0);				// an old save (all 0) has none
	CK(fmp_add(x, 101100) == 1 && fmp_add(x, 99900) == 2);
	CK(fmp_get(x, 0) == 1011 && fmp_get(x, 1) == 999);
	CK(fmp_add(x, 101100) == -1);			// already stored: where
	CK(fmp_add(x, 64900) == 0 && fmp_add(x, 108100) == 0);	// outside 65.0..108.0
	CK(fmp_add(x, 65000) == 3 && fmp_add(x, 108000) == 4);
	fmp_del(x, 1);					// 99.9 out: the rest moves up
	CK(fmp_count(x) == 3 && fmp_get(x, 1) == 650 && fmp_get(x, 2) == 1080 && fmp_get(x, 3) == 0);
	for (int i = 0; i < 20; i++) fmp_add(x, 70000 + 100u * (unsigned)i);
	CK(fmp_count(x) == FMP_N && fmp_add(x, 107000) == 0);	// full
	fmp_del(x, FMP_N - 1); CK(fmp_count(x) == FMP_N - 1);
	for (int i = 0; i < FMP_N; i++) fmp_del(x, 0);
	CK(fmp_count(x) == 0); fmp_del(x, 0); CK(fmp_count(x) == 0); CK(x[FMP_BYTES] == 0xA5);
	puts(bad ? "fmpre: FAILED" : "fmpre: ok"); return bad != 0;
}
