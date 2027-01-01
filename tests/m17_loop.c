// M17: m17tx -> 8 kHz audio -> the receiver (fsk4): frames, voice, the LSF from the LICH (EA7JRS: and the LSF frame read at the start)
#include <stdio.h>
#include <string.h>
#include <math.h>
#include "../src/m17.h"
#ifdef GATE_DROP	// the channel keeps this call from the speaker: build the same source with a strong gate
static int gate_block(void) { return 0; }
int (*voice_gate)(void) = gate_block;
#endif
static int vout;
int voice_room(void) { return 1; }
void voice_out(const int16_t *p) { (void)p; vout++; }
void voice_idle_check(void) {}
static uint32_t tk; uint32_t board_ticks(void) { return tk; }
int main(void)
{
	m17_start();
	m17tx_start("N7WAV", "@ALL", 0);
	static int16_t pcm[160]; static uint8_t sym[100000]; int ns = 0;
	for (int f = 0; f < 60; f++) {
		for (int i = 0; i < 160; i++) pcm[i] = (int16_t)(6000 * sin(2 * M_PI * 300 * (f * 160 + i) / 8000.0));
		m17tx_pcm(pcm, 160); if (f == 55) m17tx_stop();
		m17tx_poll(); m17tx_poll();
		uint8_t c[36]; int r; while ((r = m17tx_chunk(c))) { for (int i = 0; i < 36; i++) for (int j = 0; j < 4; j++) sym[ns++] = (c[i] >> (6 - 2 * j)) & 3; if (r == 2) break; }
	}
	for (int k = 0; k < 30; k++) { m17tx_poll(); uint8_t c[36]; while (m17tx_chunk(c)) for (int i = 0; i < 36; i++) for (int j = 0; j < 4; j++) sym[ns++] = (c[i] >> (6 - 2 * j)) & 3; }
	static int16_t au[200000]; int na = (int)((double)ns * 8000 / 4800); double y = 0; unsigned rnd = 1;
	(void)y;
	for (int n = 0; n < na; n++) {		// RRC (0.5) pulses, as an M17 transmitter shapes them
		double t = n * 4800.0 / 8000, acc = 0; int k0 = (int)t;
		for (int k = k0 - 6; k <= k0 + 6; k++) { if (k < 0 || k >= ns) continue; int d = sym[k]; double v = d == 1 ? 3 : d == 0 ? 1 : d == 2 ? -1 : -3;
			double x = t - k, a = 0.5, h; if (fabs(x) < 1e-6) h = 1 - a + 4 * a / M_PI; else if (fabs(fabs(x) - 0.5) < 1e-6) h = a / sqrt(2) * ((1 + 2 / M_PI) * sin(M_PI / 2) + (1 - 2 / M_PI) * cos(M_PI / 2)); else h = (sin(M_PI * x * (1 - a)) + 4 * a * x * cos(M_PI * x * (1 + a))) / (M_PI * x * (1 - 16 * a * a * x * x)); acc += v * h; }
		rnd = rnd * 1103515245u + 12345u; au[n] = (int16_t)(acc * 1800 + ((int)(rnd >> 16) % 600) - 300); }
	for (int n = 0; n < na; n += 80) { m17_samples(au + n, na - n < 80 ? na - n : 80); tk += 840000; m17_poll(); }
	printf("M17 loopback: %u frames, %u voice (Codec 2 frames out %d), bad %u, LSF %u lich %u, src '%s' dst '%s'\n", m17.frames, m17.voice, vout, m17.bad, m17.lsf_ok, m17.lich_ok, m17.src, m17.dst);
	// EA7JRS: the LSF frame read at the start (1), so the voice plays from frame 0
	printf("  LSF frame at the start: %u\n", m17.lsf_frames);
#ifdef GATE_DROP
	return !(vout == 0);
#else
	return !(m17.voice >= 160 && m17.lsf_frames == 1 && !strcmp(m17.src, "N7WAV") && !strcmp(m17.dst, "@ALL"));
#endif
}
