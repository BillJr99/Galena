/* Louder digital voice transmit: the shared encoder input gain.
 * Run by `make test`; reports deviation from unity, not loudness. */
#include <stdio.h>
#include <stdint.h>
#include "digivoice_gain.h"

int main(void)
{
	int fail = 0;
	/* a mid sample is lifted above unity (about +7 dB) */
	if (dig_voice_gain(1000) <= 1000) { printf("gain does not lift\n"); fail = 1; }
	/* quiet samples are not dropped to zero */
	if (dig_voice_gain(1) == 0) { printf("quiet sample lost\n"); fail = 1; }
	/* a loud sample clamps instead of wrapping */
	if (dig_voice_gain(32767) != 32767 || dig_voice_gain(-32768) != -32768) {
		printf("clamp failed\n"); fail = 1;
	}
	/* deviation check: measured against the input, not on air */
	int32_t out = dig_voice_gain(1000);
	printf("dig voice gain: %d in -> %ld out (deviation %+.1f%%, not measured)\n",
	       1000, (long)out, 100.0 * ((double)out - 1000.0) / 1000.0);
	return fail;
}
