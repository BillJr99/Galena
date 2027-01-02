// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Manuel - EA7JRS
// D-STAR through a hotspot or repeater gateway (dstartx_start_via): a transmission from the transmitter through
// 8 kHz audio into the receiver; the header the receiver reads must be what MMDVMHost (Pi-Star) accepts: the repeater
// flag, RPT1 the hotspot and module, RPT2 its gateway, URCALL the command. And simplex as before: DIRECT, no flag.
// The vocoder is stubbed (silence): the header comes in the slow data
#include <stdio.h>
#include <string.h>
#include "../src/dstar.h"
#ifdef VOICE_AMBE
#include "mbe2400.h"
#endif
static int fails;
#define CHECK(c, m) do { if (!(c)) { printf("FAIL %s\n", m); fails++; } else printf("ok   %s\n", m); } while (0)
int voice_room(void) { return 1; }
void voice_out(const int16_t *p) { (void)p; }
void voice_idle_check(void) {}
static uint32_t tk; uint32_t board_ticks(void) { return tk; }
#ifdef VOICE_AMBE	// (without: the stand-ins of digivoice.h, as the radio has them)
void mbe2400_dec_init(const mbe2400_mem_t *m) { (void)m; }
int mbe2400_dec_frame(const mbe2400_mem_t *m, const uint8_t *in, uint8_t *errs, int16_t pcm[MBE_FRAME_LEN]) { (void)m; (void)in; if (errs) *errs = 0; memset(pcm, 0, MBE_FRAME_LEN * 2); return 0; }
void mbe2400_enc_init(const mbe2400_enc_mem_t *m) { (void)m; }
void mbe2400_enc_frame(const mbe2400_enc_mem_t *m, const int16_t pcm[MBE_FRAME_LEN], uint8_t out[MBE2400_BYTES]) { (void)m; (void)pcm; memset(out, 0, MBE2400_BYTES); }
#endif
static void air(int via)
{
	static int16_t pcm[160]; static uint8_t sym[200000]; static int16_t au[400000]; int ns = 0;
	dstar_tx_invert = 0;
	dstar_start();
	if (via) dstartx_start_via("EA7JRS", "REF030CL", "EA7JRS B", "EA7JRS G", "WaveX DM-32");
	else dstartx_start("EA7JRS", "CQCQCQ", "WaveX DM-32");
	for (int f = 0; f < 70; f++) {
		memset(pcm, 0, sizeof pcm);
		dstartx_pcm(pcm, 160);
		if (f == 66) dstartx_stop();
		for (int k = 0; k < 4; k++) dstartx_poll();
		uint8_t c[36]; int r;
		while ((r = dstartx_chunk(c))) { for (int i = 0; i < 36; i++) for (int j = 0; j < 4; j++) sym[ns++] = (c[i] >> (6 - 2 * j)) & 3; if (r == 2) break; }
	}
	for (int k = 0; k < 20; k++) { dstartx_poll(); uint8_t c[36]; while (dstartx_chunk(c)) for (int i = 0; i < 36; i++) for (int j = 0; j < 4; j++) sym[ns++] = (c[i] >> (6 - 2 * j)) & 3; }
	int na = (int)((double)ns * 8000 / 4800); double y = 0;
	for (int n = 0; n < na; n++) { int d = sym[(int)(n * 4800.0 / 8000)]; double v = d == 1 ? 3 : d == 0 ? 1 : d == 2 ? -1 : -3; y += 0.6 * (v - y); au[n] = (int16_t)(y * 2500); }
	for (int n = 0; n < na; n += 80) { dstar_samples(au + n, na - n < 80 ? na - n : 80); tk += 840000; dstar_poll(); }
}
int main(void)
{
	air(1);
	printf("header: flag %02X RPT1 '%s' RPT2 '%s' UR '%s' MY '%s'\n", dstar.flag1, dstar.rpt1, dstar.rpt2, dstar.ur, dstar.my);
	CHECK(dstar.headers > 0, "the header came through");
	CHECK(dstar.flag1 & 0x40, "repeater flag (MMDVMHost: isRepeater)");
	CHECK(!strcmp(dstar.rpt1, "EA7JRS B"), "RPT1 = the hotspot and module (MMDVMHost: is it for us)");
	CHECK(!strcmp(dstar.rpt2, "EA7JRS G"), "RPT2 = its gateway");
	CHECK(!strcmp(dstar.ur, "REF030CL"), "URCALL = link REF030 C (ircDDBGateway)");
	air(0);
	CHECK(dstar.headers > 0 && !(dstar.flag1 & 0x40) && !strcmp(dstar.rpt1, "DIRECT  ") && !strcmp(dstar.ur, "CQCQCQ  "), "simplex: DIRECT, no repeater flag, CQCQCQ");
	printf(fails ? "%d FAILED\n" : "all passed\n", fails);
	return fails;
}
