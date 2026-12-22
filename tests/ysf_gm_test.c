// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Manuel - EA7JRS
// C4FM over the air (symbols, FEC and all): a Yaesu radio's GPS in its DN voice (frames 6 and 7) and in V/D mode 1
// (frames 3 to 7) reaches ysf.gps_*; and ours, sent with Share GPS, reads back the same
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "../src/ysf.c"
#include "../src/ysftx.h"
#include "../src/ysf_gps.h"
int voice_room(void) { return 1; }
static int played, loud;
void voice_out(const int16_t *p) { played++; for (int i = 0; i < 160; i++) loud += p[i] != 0; }
void voice_idle_check(void) {}
#ifdef VOICE_AMBE	// (without: the stand-ins of digivoice.h, as the radio has them)
void codec_decode(const uint8_t *bits, int16_t *pcm) { (void)bits; memset(pcm, 0, 320); }
#endif
void imbe_init(void) {}
void imbe_decode(int16_t *v, int16_t *pcm) { (void)v; memset(pcm, 0, 320); }
int p25_codeword_vector(const uint8_t *cw, int16_t *v, int *e0) { (void)cw; (void)v; *e0 = 0; return 0; }
int p25_codeword_vector_soft(const uint8_t *cw, const uint8_t *r, int16_t *v, int *e0) { (void)cw; (void)r; (void)v; *e0 = 0; return 0; }
const uint8_t *fsk4_rel_of(const int8_t *s) { (void)s; return 0; }
void fsk4_start(const fsk4_cfg_t *c) { (void)c; }
void fsk4_samples(const int16_t *x, int n) { (void)x; (void)n; }
int fsk4_locked(void) { return 1; }
#ifdef VOICE_AMBE	// (without: the stand-ins of digivoice.h, as the radio has them)
int codec_ready(void) { return 1; }
void codec_encode(const int16_t *pcm, uint8_t *bits) { (void)pcm; memset(bits, 0, 49); }
#endif
void ysftx_test_vd(const ysftx_cfg_t *cfg, int vd1, int fn, int ft, const uint8_t *d);
void ysftx_test_voice(const ysftx_cfg_t *cfg, int f);
static const int8_t sym[4] = { 1, 3, -1, -3 };
static void drain(void)
{
	uint8_t o[36]; static int8_t s[576]; int n = 0;		// a frame and its filler to a whole chunk (ysftx_test_vd)
	while (ysftx_chunk(o)) for (int i = 0; i < 144; i++) { s[n++] = sym[(o[i >> 2] >> (6 - 2 * (i & 3))) & 3]; if (n == 576) { frame(s, 480); ysf_poll(); n = 0; } }
}
static int fails, n;
static void check(const char *what, int ok) { n++; if (!ok) { printf("FAIL %s\n", what); fails++; } }
static void dn_superframe(int dgid, const uint8_t g[20])	// DN: 0 destination, 1 source, 2-5 blank, 6-7 the GPS
{
	ysftx_cfg_t c; memset(&c, 0, sizeof c); c.dgid = (uint8_t)dgid;
	uint8_t d[10];
	for (int fn = 0; fn < 8; fn++) {
		if (fn == 0) memcpy(d, "ALL       ", 10); else if (fn == 1) memcpy(d, "EA7XYZ    ", 10);
		else if (fn >= 6) memcpy(d, g + 10 * (fn - 6), 10); else memset(d, ' ', 10);
		ysftx_test_vd(&c, 0, fn, 7, d); drain();	// (one at a time: the queue holds a few frames)
	}
}
int main(void)
{
	uint8_t g[100]; int32_t lat = 3653000, lon = -628400;
	ysf_start();
	ysf_gps_encode(lat, lon, 0x33, g);
	dn_superframe(0, g);
	check("DN: the GPS read", ysf.gps_seq == 1 && !strcmp(ysf.src, "EA7XYZ"));
	check("DN: the position", ysf.gps_lat > lat - 18 && ysf.gps_lat < lat + 18 && ysf.gps_lon > lon - 18 && ysf.gps_lon < lon + 18);
	check("DN: its voice with no codec: silence", played >= 8 && !loud);
	check("DN: the radio", ysf.gps_radio && !strcmp(ysf.gps_radio, "FT5D"));
	// a frame 6 lost: nothing (no half-old block)
	{ ysftx_cfg_t c; memset(&c, 0, sizeof c); uint8_t d[10];
	  for (int fn = 0; fn < 8; fn++) { if (fn == 6) continue; memset(d, ' ', 10); if (fn == 7) memcpy(d, g + 10, 10); ysftx_test_vd(&c, 0, fn, 7, d); drain(); } }
	check("DN: frame 6 lost, nothing", ysf.gps_seq == 1);
	// V/D mode 1: frames 3 to 7, 20 bytes each (a long block)
	{ ysftx_cfg_t c; memset(&c, 0, sizeof c); memset(g, ' ', sizeof g);
	  ysf_gps_encode(-3386000, 15120000, 0x25, g);
	  uint8_t d[20]; memset(d, ' ', 20);
	  for (int fn = 0; fn < 8; fn++) { ysftx_test_vd(&c, 1, fn, 7, fn >= 3 ? g + 20 * (fn - 3) : d); drain(); } }
	check("V/D mode 1: the GPS read", ysf.gps_seq == 2 && ysf.gps_radio && !strcmp(ysf.gps_radio, "FTM-400D") && ysf.gps_lat < -3380000 && ysf.gps_lon > 15110000);
	// EA7JRS: ours, with Share GPS: the DN frames 6 and 7 that ysftx sends read back as a Yaesu's
	{ ysftx_cfg_t c; memset(&c, 0, sizeof c); strcpy(c.call, "EA7JRS"); c.gps = 1; c.lat = 3712345; c.lon = -598765;
	  ysftx_start(&c); uint32_t seq = ysf.gps_seq;
	  for (int f = 0; f < 8; f++) { ysftx_test_voice(&c, f); drain(); }
	  check("Share GPS: ours read back", ysf.gps_seq == seq + 1 && !strcmp(ysf.src, "EA7JRS")
	        && ysf.gps_lat > 3712345 - 18 && ysf.gps_lat < 3712345 + 18 && ysf.gps_lon > -598765 - 18 && ysf.gps_lon < -598765 + 18); }
	if (fails) { printf("ysf_gm_test: %d of %d failed\n", fails, n); return 1; }
	printf("ysf_gm_test: all %d passed\n", n);
	return 0;
}
