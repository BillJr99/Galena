#include <stdio.h>
#include <string.h>
#include "../src/t3.h"
static int fails;
#define CHECK(c, m) do { if (!(c)) { printf("FAIL %s\n", m); fails++; } else printf("ok   %s\n", m); } while (0)
static void put(uint8_t *b, int from, int n, uint32_t v) { for (int i = 0; i < n; i++) { int p = from + i, bit = (v >> (n - 1 - i)) & 1; if (bit) b[p >> 3] |= (uint8_t)(0x80 >> (p & 7)); else b[p >> 3] &= (uint8_t)~(0x80 >> (p & 7)); } }
static uint16_t crc16(const uint8_t *p, int n) { uint16_t c = 0; for (int i = 0; i < n; i++) { c ^= (uint16_t)(p[i] << 8); for (int k = 0; k < 8; k++) c = c & 0x8000 ? (uint16_t)((c << 1) ^ 0x1021) : (uint16_t)(c << 1); } return (uint16_t)~c; }
int main(void)
{
	uint32_t hz; int ts;
	t3_plan(451000000u, 1, 3, 0);		// 12.5 kHz from LPCN 1 at 451.000
	t3_start(450500000u, 3112345, 0);
	uint8_t a[12] = { 0x19, 0 }; t3_rx(3, a, 1, 0);
	CHECK(!t3_poll(30, 0, 0, &hz, &ts) && t3.state == T3_CAMPED, "Aloha: camped");
	uint8_t g[12] = { 0x31, 0 }; put(g, 16, 12, 9); put(g, 28, 1, 1); put(g, 32, 24, 31665); put(g, 56, 24, 3112999);
	t3_rx(3, g, 1, 0);
	CHECK(t3_poll(30, 0, 0, &hz, &ts) && hz == 451100000u && ts == 2 && t3.tg == 31665, "TV grant: LPCN 9 slot 2 -> 451.1 TS2");
	CHECK(!t3_poll(500, 1, 0, &hz, &ts) && t3.state == T3_FOLLOW, "follows while voice is heard");
	CHECK(t3_poll(30, 0, 1, &hz, &ts) && hz == 450500000u && ts == 0, "terminator: back to the TSCC");
	// a private grant to someone else is ignored; to us followed
	uint8_t p[12] = { 0x30, 0 }; put(p, 16, 12, 2); put(p, 32, 24, 111); put(p, 56, 24, 222); t3_rx(3, p, 1, 0);
	CHECK(!t3_poll(30, 0, 0, &hz, &ts), "someone else's private call ignored");
	put(p, 32, 24, 3112345); t3_rx(3, p, 1, 0);
	CHECK(t3_poll(30, 0, 0, &hz, &ts) && hz == 451012500u && ts == 1, "a private call to us followed");
	uint8_t c[12] = { 0x2E, 0 }; t3_rx(3, c, 1, 1);
	CHECK(t3_poll(30, 1, 0, &hz, &ts) && hz == 450500000u, "P_CLEAR: back");
	// absolute grant: MBC header with LPCN 0xFFF, then CdefParms 446.03125 RX
	uint8_t h[12] = { 0x31, 0 }; put(h, 16, 12, 0xFFF); put(h, 32, 24, 91); put(h, 56, 24, 5);
	uint8_t k[12] = { 0xB1, 0 }; put(k, 22, 12, 77); put(k, 34, 10, 441); put(k, 44, 13, 250); put(k, 57, 10, 446); put(k, 67, 13, 250);
	uint16_t cr = crc16(k, 10); k[10] = (uint8_t)(cr >> 8); k[11] = (uint8_t)cr;
	t3_rx(4, h, 1, 0); t3_rx(5, k, 0, 0);
	CHECK(t3_poll(30, 0, 0, &hz, &ts) && hz == 446031250u, "absolute grant (CdefParms) -> 446.03125");
	t3_poll(30, 0, 1, &hz, &ts);
	// an unmapped LPCN with no plan
	t3_plan(0, 0, 0, 0); put(g, 16, 12, 300); t3_rx(3, g, 1, 0);
	CHECK(!t3_poll(30, 0, 0, &hz, &ts) && t3.unmapped == 300, "unmapped LPCN shown, not followed");
	// a grant and a P_CLEAR in the same batch: the clear cancels the pending grant
	t3_plan(451000000u, 1, 3, 0); put(g, 16, 12, 9); t3_rx(3, g, 1, 0); t3_rx(3, c, 1, 0);
	CHECK(!t3_poll(30, 0, 0, &hz, &ts) && t3.state == T3_CAMPED, "P_CLEAR cancels a pending grant");
	printf(fails ? "%d FAILED\n" : "all passed\n", fails);
	return fails;
}
