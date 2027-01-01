// Host test (WaveX 1.7, PR65 wired): the per-channel transmit fields reach the encoder, and the NAC and
// RAN are read back out of the encoded frame with the firmware's own FEC. Three cases per mode: the
// channel's TX field set, the TX field "Same" so the channel's receive value goes out, and the VFO (no
// channel) so the radio setting goes out. Both NXDN rates. No radio, no flash, nothing keys a transmitter.
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "chmode.h"
#include "p25tx.h"
#include "p25fec.h"
#include "nxdntx.h"
#include "nxdnfec.h"

static int fails;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); fails++; } } while (0)

uint32_t board_ticks(void) { static uint32_t t; return t += 84; }

static chan_t mk(int mode)
{
	chan_t c; memset(&c, 0, sizeof c);
	c.digital = (uint8_t)mode;
	c.rx = c.tx = 441000000;
	c.cc = 1; c.ts = 1; c.group = 1;
	return c;
}

// Pulls the 396-symbol header out of the P25 transmitter and reads the 64-bit NID field back, the way
// src/p25tx.c put it there (unit_begin's fec_nid at information bits 48..111).
static uint64_t p25_nid_on_air(uint16_t nac)
{
	p25tx_cfg_t c = { nac, 31672, 2321234, 1, 2 };
	p25tx_start(&c);
	uint8_t sym[288]; int ns = 0; uint8_t chunk[36];
	while (ns < 288) { int r = p25tx_chunk(chunk); if (!r) break;	// 1 or 2
		for (int i = 0; i < 36; i++) for (int j = 0; j < 4; j++)
			sym[ns++] = (uint8_t)((chunk[i] >> (6 - 2 * j)) & 3); }
	CHECK(ns >= 112, "P25 header symbols collected: %d", ns);
	uint64_t nid = 0;
	for (int i = 0; i < 64; i++) {
		int ii = 48 + i, k = ii >> 1;
		int j = 2 * (k + k / 35) + (ii & 1);		// src/p25tx.c air_bit()
		int bit = (sym[j >> 1] >> (1 - (j & 1))) & 1;
		nid = nid << 1 | (uint64_t)bit;
	}
	return nid;
}

// Pulls the first NXDN frame out of the transmitter (the preamble repeats each symbol at 4800) and reads
// the SACCH's RAN back with the firmware's own decoder. Returns -1 when the CRC does not check.
static int nxdn_ran_on_air(int ran, int rate9600)
{
	nxdntx_cfg_t c = { 4321, 91, 1, (uint8_t)ran, (uint8_t)rate9600 };
	nxdntx_start(&c);
	nxdntx_poll();					// a slow main loop still queues the next frame, as the radio does
	int rep = rate9600 ? 1 : 2, need = 24 * rep + 192 * rep;
	uint8_t q[900]; int ns = 0; uint8_t chunk[36];
	while (ns < need) { int r = nxdntx_chunk(chunk); if (!r) break;
		for (int i = 0; i < 36; i++) for (int j = 0; j < 4; j++)
			q[ns++] = (uint8_t)((chunk[i] >> (6 - 2 * j)) & 3); }
	CHECK(ns >= need, "NXDN%s frame symbols collected: %d of %d", rate9600 ? "96" : "", ns, need);
	uint8_t f[192];
	for (int k = 0; k < 192; k++) f[k] = q[24 * rep + k * rep];
	uint8_t out[4];
	if (nx_sacch_get(f, out)) return -1;
	return out[0];
}

int main(void)
{
	const int SET = 0x293;		// the radio setting, as saved.v[] holds it

	// ---- P25: the selected NAC goes into the frame ----
	chan_t p = mk(CHM_P25);
	chm_set_nac_rx(&p, SET); chm_set_nac_tx(&p, 0x321);
	CHECK(p25_nid_on_air(chm_nac_send(&p, SET)) == fec_nid(0x321, 0), "P25: the channel TX NAC goes out");
	chm_set_nac_tx(&p, -1);		// "Same": the channel's own receive NAC
	CHECK(p25_nid_on_air(chm_nac_send(&p, 0x111)) == fec_nid(SET, 0), "P25: Same sends the channel RX NAC");
	chan_t old = mk(CHM_P25);	// an unmarked record: neither field, the setting
	CHECK(p25_nid_on_air(chm_nac_send(&old, SET)) == fec_nid(SET, 0), "P25: an old channel sends the setting");
	CHECK(p25_nid_on_air(chm_nac_send(0, SET)) == fec_nid(SET, 0), "P25: the VFO sends the setting");

	// ---- NXDN and NXDN96: the selected RAN goes into the SACCH ----
	for (int rate = 0; rate <= 1; rate++) {
		const char *nm = rate ? "NXDN96" : "NXDN";
		chan_t n = mk(rate ? CHM_NXDN96 : CHM_NXDN);
		chm_set_ran_rx(&n, 5); chm_set_ran_tx(&n, 9);
		CHECK(nxdn_ran_on_air(chm_ran_send(&n, 1), rate) == 10, "%s: the channel TX RAN goes out", nm);
		chm_set_ran_tx(&n, -1);
		CHECK(nxdn_ran_on_air(chm_ran_send(&n, 40), rate) == 6, "%s: Same sends the channel RX RAN", nm);
		chan_t oldn = mk(rate ? CHM_NXDN96 : CHM_NXDN);
		CHECK(nxdn_ran_on_air(chm_ran_send(&oldn, 40), rate) == 40, "%s: an old channel sends the setting", nm);
		CHECK(nxdn_ran_on_air(chm_ran_send(0, 40), rate) == 40, "%s: the VFO sends the setting", nm);
	}

	printf("chtx_test: %s\n", fails ? "FAILED" : "all checks passed");
	return fails != 0;
}
