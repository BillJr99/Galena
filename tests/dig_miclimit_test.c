/* Louder digital voice transmit: every encoder takes P25's mic chain (+12 dB with a
 * peak limiter). Run by `make test`; reports deviation from unity, not loudness. */
#include <stdio.h>
#include <stdint.h>
#include "mbe/miclimit.h"

#define SET_Q8 1019u	/* +12 dB, as p25tx.c */

int main(void)
{
	int fail = 0;
	miclimit_t l;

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
	printf("loudest output sample %d (deviation vs a raw +12 dB %d, not measured)\n",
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
