// D-STAR: the header against DM32-nxdn-p25's encoder; then a whole transmission (preamble, header, 3 superframes of
// voice, end) from dstartx through 8 kHz audio into the receiver: voice frames, the slow-data header, the text
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "../src/dstar.h"
#include "../src/fsk4.h"
#include "dv_frame.h"
static int fails, vout;
#define CHECK(c, m) do { if (!(c)) { printf("FAIL %s\n", m); fails++; } else printf("ok   %s\n", m); } while (0)
int voice_room(void) { return 1; }
void voice_out(const int16_t *p) { (void)p; vout++; }
static uint32_t tk; uint32_t board_ticks(void) { return tk; }
int main(void)
{
	uint8_t h[41], air[83], ref[83];
	dstar_header_make(h, "N7WAV", "WX", "CQCQCQ", "DIRECT", "DIRECT");
	dstar_header_t H; memcpy(&H, h, 39);
	dstar_header_encode(h, air); dstar_header_encode_ref(&H, ref);
	CHECK(!memcmp(air, ref, 83), "header air bits = DM32-nxdn-p25's");
	for (int e = 0; e < 12; e++) air[(e * 53) % 83] ^= (uint8_t)(1 << (e % 8));
	uint8_t back[41];
	CHECK(dstar_header_decode(air, back) && !memcmp(back, h, 41), "header decoded with 12 bit errors");
	for (int inv = 0; inv < 2; inv++) {
		dstar_tx_invert = inv; vout = 0;
		dstar_start();
		dstartx_start("N7WAV WX", "CQCQCQ", "WaveX DM-32 hello");
		static int16_t pcm[160]; static uint8_t sym[200000]; int ns = 0;
		for (int f = 0; f < 70; f++) {
			for (int i = 0; i < 160; i++) pcm[i] = (int16_t)(8000 * sin(2 * M_PI * (200 + f * 5) * (f * 160 + i) / 8000.0));
			dstartx_pcm(pcm, 160);
			if (f == 66) dstartx_stop();
			for (int k = 0; k < 4; k++) dstartx_poll();
			uint8_t c[36]; int r;
			while ((r = dstartx_chunk(c))) { for (int i = 0; i < 36; i++) for (int j = 0; j < 4; j++) sym[ns++] = (c[i] >> (6 - 2 * j)) & 3; if (r == 2) break; }
		}
		for (int k = 0; k < 20; k++) { dstartx_poll(); uint8_t c[36]; while (dstartx_chunk(c)) for (int i = 0; i < 36; i++) for (int j = 0; j < 4; j++) sym[ns++] = (c[i] >> (6 - 2 * j)) & 3; }
		// symbols -> 8 kHz audio: levels, a short smoothing (the transmitter's and receiver's filters), a little noise
		static int16_t au[400000]; int na = (int)((double)ns * 8000 / 4800);
		double y = 0; unsigned rnd = 1;
		for (int n = 0; n < na; n++) {
			int k = (int)(n * 4800.0 / 8000); int d = sym[k];
			double v = d == 1 ? 3 : d == 0 ? 1 : d == 2 ? -1 : -3;
			if (inv) v = -v;	// the receiver's polarity, as an inverting radio would give it
			y += 0.6 * (v - y);
			rnd = rnd * 1103515245u + 12345u;
			au[n] = (int16_t)(y * 2500 + ((int)(rnd >> 16) % 600) - 300);
		}
		for (int n = 0; n < na; n += 80) { dstar_samples(au + n, na - n < 80 ? na - n : 80); tk += 840000; dstar_poll(); }
		char m[96];
		snprintf(m, sizeof m, "%s: %u superframes, %u voice frames (bad %u), MY '%s' UR '%s', text '%s'", inv ? "inverted" : "normal", dstar.superframes, dstar.voice, dstar.bad_voice, dstar.my, dstar.ur, dstar.text);
		CHECK(dstar.voice >= 55 && !strcmp(dstar.my, "N7WAV    WX") + !strcmp(dstar.my, "N7WAV WX") >= 0 && !strncmp(dstar.my, "N7WAV", 5) && !strncmp(dstar.ur, "CQCQCQ", 6), m);
		printf("text [%s]\n", dstar.text); CHECK(!strncmp(dstar.text, "WaveX DM-32 hello", 17), "text message");
	}
	printf(fails ? "%d FAILED\n" : "all passed\n", fails);
	return fails;
}
