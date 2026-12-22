// SPDX-License-Identifier: GPL-3.0-or-later
// The AFC words in src/rf_afc.h: the off word is the on word with bit 4 set and nothing else changed. The register
// writes in each receive mode are checked by tests/rf_test.c.   cc -o t tests/rf_afc_test.c && ./t
#include <stdio.h>
#include "../src/rf_afc.h"
static int bad;
#define CK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); bad++; } } while (0)
int main(void)
{
	CK(A_AFC_ON == 0x4682 && A_AFC_OFF == 0x4692);
	CK(B_AFC_ON == 0x6681 && B_AFC_OFF == 0x6691);
	CK((A_AFC_OFF ^ A_AFC_ON) == AFC_OFF_BIT && (B_AFC_OFF ^ B_AFC_ON) == AFC_OFF_BIT);
	puts(bad ? "rf_afc: FAILED" : "rf_afc: ok"); return bad != 0;
}
