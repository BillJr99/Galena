// NXDN48: nxdntx -> 8 kHz audio -> the receiver (fsk4): the call, its IDs, voice, the end at TX_REL; then a minute of
// noise, which must not start a call, play voice or show a RAN (1.4: half of all noise frames passed the LICH check)
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "../src/nxdn.h"
#include "../src/nxdntx.h"
#include "../src/digivoice.h"
#ifdef GATE_DROP	// the channel keeps this call from the speaker: build the same source with a strong gate
static int gate_block(void) { return 0; }
int (*voice_gate)(void) = gate_block;
#endif
static int vout, loud, fails;
int voice_room(void) { return 1; }
void voice_out(const int16_t *p) { vout++; for (int i = 0; i < 160; i++) loud += p[i] != 0; }
void voice_idle_check(void) {}
static uint32_t tk; uint32_t board_ticks(void) { return tk; }
#ifdef VOICE_AMBE	// (without: the stand-ins of digivoice.h, as the radio has them)
int codec_ready(void) { return 1; }
void codec_encode(const int16_t *pcm, uint8_t *bits) { (void)pcm; for (int i = 0; i < 49; i++) bits[i] = (uint8_t)(i & 1); }
void codec_decode(const uint8_t *bits, int16_t *pcm) { (void)bits; memset(pcm, 0, 320); }
#endif
#define CHECK(c, ...) do { if (c) printf("ok   "); else { printf("FAIL "); fails++; } printf(__VA_ARGS__); printf("\n"); } while (0)
static unsigned rnd = 1;
static double gauss(void) { double s = 0; for (int i = 0; i < 12; i++) { rnd = rnd * 1103515245u + 12345u; s += (rnd >> 16) / 65536.0; } return s - 6; }
int main(void)
{
	nxdn_start();
	nxdntx_cfg_t c = { 1234, 31672, 1, 1, 0 };
	nxdntx_start(&c);
	static int16_t pcm[160]; static uint8_t sym[200000]; int ns = 0;
	for (int f = 0; f < 150; f++) {			// 3 s of voice
		nxdntx_pcm(pcm, 160); if (f == 149) nxdntx_stop();
		for (int k = 0; k < 3; k++) nxdntx_poll();
		uint8_t ch[36]; int r; while ((r = nxdntx_chunk(ch))) { for (int i = 0; i < 36; i++) for (int j = 0; j < 4; j++) sym[ns++] = (ch[i] >> (6 - 2 * j)) & 3; if (r == 2) break; }
	}
	for (int k = 0; k < 40; k++) { nxdntx_poll(); uint8_t ch[36]; while (nxdntx_chunk(ch)) for (int i = 0; i < 36; i++) for (int j = 0; j < 4; j++) sym[ns++] = (ch[i] >> (6 - 2 * j)) & 3; }
	// 4800 symbols/s from the physical layer (each NXDN48 symbol twice) to 8 kHz audio, smoothed, a little noise
	static int16_t au[2000000]; int na = (int)((double)ns * 8000 / 4800); double y = 0;
	for (int n = 0; n < na; n++) { int k = (int)(n * 4800.0 / 8000); int d = sym[k]; double v = d == 1 ? 3 : d == 0 ? 1 : d == 2 ? -1 : -3; y += (v - y) * 0.6; au[n] = (int16_t)(y * 2400 + gauss() * 300); }
	for (int n = 0; n < 8000; n++) au[na++] = (int16_t)(gauss() * 4000);	// a second of noise after PTT up
	int mark = 0;
	for (int n = 0; n < na; n += 80) {
		nxdn_samples(au + n, na - n < 80 ? na - n : 80); tk += 840000; nxdn_poll();
		if (!mark && n > na - 8000 + 4000) { mark = 1; CHECK(!nxdn.active, "the call has ended half a second after PTT up"); }
	}
	{ extern uint32_t fsk4_syncs, fsk4_lost; printf("     rx: bad LICH %u, syncs %u, lost %u\n", nxdn.bad_lich, fsk4_syncs, fsk4_lost); }
	printf("     sent: %u frames, %u voice + %u silence VCH\n", nxdntx_stats.frames, nxdntx_stats.voice, nxdntx_stats.silence);
	printf("     NXDN loopback: %u frames, %u voice, %d out, VCALL/TX_REL seen %u, src %u dst %u ran %u\n", nxdn.frames, nxdn.voice, vout, nxdn.ids, nxdn.src, nxdn.dst, nxdn.ran);
	CHECK(nxdn.voice >= 120 && nxdn.src == 1234 && nxdn.dst == 31672 && nxdn.ran == 1, "a call comes through with its IDs, RAN and voice");
#ifdef GATE_DROP
	CHECK(vout == 0, "a gated call plays nothing");
#else
	CHECK(vout >= 120 && !loud, "with no codec its voice is silence");
#endif
	// a minute of noise only: no call, no voice, nothing shown
	nxdn_start(); vout = 0;
	nxdn.ran = 0; uint32_t calls = 0; int was = 0;
	for (int s = 0; s < 60 * 100; s++) {
		static int16_t nz[80]; for (int i = 0; i < 80; i++) nz[i] = (int16_t)(gauss() * 5000);
		nxdn_samples(nz, 80); tk += 840000; nxdn_poll();
		if (nxdn.active && !was) calls++; was = nxdn.active;
	}
	printf("     a minute of noise: %u frames looked at, %u voice frames, %u calls, RAN shown %u, IDs %u\n", nxdn.frames, nxdn.voice, calls, nxdn.ran, nxdn.ids);
	CHECK(calls == 0 && nxdn.voice == 0 && nxdn.ran == 0 && nxdn.ids == 0, "noise starts no call, plays no voice and shows nothing");
	// the same at NXDN 9600 (GitHub uv32 #115 saw it on both)
	nxdn_start_rate(1); vout = 0;
	nxdn.ran = 0; calls = 0; was = 0;
	for (int s = 0; s < 60 * 100; s++) {
		static int16_t nz[80]; for (int i = 0; i < 80; i++) nz[i] = (int16_t)(gauss() * 5000);
		nxdn_samples(nz, 80); tk += 840000; nxdn_poll();
		if (nxdn.active && !was) calls++; was = nxdn.active;
	}
	printf("     a minute of noise at 9600: %u frames looked at, %u voice frames, %u calls, RAN shown %u, IDs %u\n", nxdn.frames, nxdn.voice, calls, nxdn.ran, nxdn.ids);
	CHECK(calls == 0 && nxdn.voice == 0 && nxdn.ran == 0 && nxdn.ids == 0, "noise at 9600 starts no call, plays no voice and shows nothing");
	printf(fails ? "%d FAILED\n" : "all passed\n", fails);
	return fails != 0;
}
