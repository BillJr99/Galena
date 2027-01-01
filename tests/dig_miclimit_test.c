/* Digital voice transmit: every encoder takes the mic chain with a peak limiter. Run by `make test`.
 * The set gain is compiled in from src/dmr.c (the Makefile reads it there), so this test fails if the
 * transmitters and the test drift apart; the level of a known tone is read before and after the limiter. */
#include <stdio.h>
#include <stdint.h>
#include "mbe/miclimit.h"

#ifndef SET_Q8
#error "SET_Q8 is not set: the Makefile reads DIG_MIC_GAIN_Q8 out of src/dmr.c"
#endif

int main(void)
{
	int fail = 0;
	miclimit_t l;

	/* the gain the transmitters set: WaveX 1.8's +6 dB, not 1.7's +12 dB */
	if (SET_Q8 != miclimit_db_q8(6)) { printf("set gain %u is not +6 dB (%u)\n", SET_Q8, miclimit_db_q8(6)); fail = 1; }

	/* a known tone, one block from a reset: out = in x the set gain / 256, the limiter does not move it */
	static const int16_t sine16[16] = { 0, 378, 707, 924, 1000, 924, 707, 378, 0, -378, -707, -924, -1000, -924, -707, -378 };
	miclimit_reset(&l, SET_Q8);
	int16_t tone[160], tout[160];
	for (int i = 0; i < 160; i++) tone[i] = sine16[i % 16];
	miclimit_block(&l, SET_Q8, tone, tout, 160);
	long tin = 0, tout_peak = 0;
	for (int i = 0; i < 160; i++) {
		int a = tone[i] < 0 ? -tone[i] : tone[i]; if (a > tin) tin = a;
		int b = tout[i] < 0 ? -tout[i] : tout[i]; if (b > tout_peak) tout_peak = b;
	}
	printf("known tone: in peak %ld, out peak %ld at a set gain of %u (+%d dB)\n", tin, tout_peak, SET_Q8, miclimit_q8_db(SET_Q8));
	if (tout_peak != tin * SET_Q8 / 256) { printf("tone level is not the set gain (want %ld)\n", tin * SET_Q8 / 256); fail = 1; }

	/* quiet speech: lifted toward the set gain, never past it */
	miclimit_reset(&l, SET_Q8);
	int16_t quiet[160], out[160];
	for (int i = 0; i < 160; i++) quiet[i] = (int16_t)(i % 8 < 4 ? 40 : -40);
	miclimit_block(&l, SET_Q8, quiet, out, 160);
	long in_peak = 0, out_peak = 0;
	for (int i = 0; i < 160; i++) {
		if (quiet[i] < 0 ? -quiet[i] : quiet[i] > in_peak) in_peak = quiet[i] < 0 ? -quiet[i] : quiet[i];
		int a = out[i] < 0 ? -out[i] : out[i]; if ((long)a > out_peak) out_peak = a;
	}
	if (out_peak <= in_peak) { printf("quiet speech not lifted (%ld -> %ld)\n", in_peak, out_peak); fail = 1; }

	/* a loud sine: the limiter holds the peak under the ceiling, no wrap */
	miclimit_reset(&l, SET_Q8);
	int32_t max_abs = 0;
	for (int b = 0; b < 8; b++) {
		for (int i = 0; i < 160; i++) quiet[i] = (int16_t)((i % 16 < 8) ? 20000 : -20000);
		miclimit_block(&l, SET_Q8, quiet, out, 160);
		for (int i = 0; i < 160; i++) { int a = out[i] < 0 ? -out[i] : out[i]; if (a > max_abs) max_abs = a; }
	}
	printf("loudest output sample %d (a raw multiply at the set gain gives %d)\n",
	       max_abs, (20000 * SET_Q8) >> 8);
	if (max_abs > MICLIMIT_CEILING) { printf("peak passes the limiter ceiling\n"); fail = 1; }
	if (max_abs >= 32767) { printf("clipped at full scale\n"); fail = 1; }

	/* a new call starts again at the set gain */
	miclimit_reset(&l, SET_Q8);
	uint16_t first = l.gain_q8;
	miclimit_block(&l, SET_Q8, quiet, out, 160);
	miclimit_reset(&l, SET_Q8);
	if (l.gain_q8 != first) { printf("reset did not restore the start gain\n"); fail = 1; }
	return fail;
}
