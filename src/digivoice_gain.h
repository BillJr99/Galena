/* Louder digital voice transmit: one shared input gain for every digital encoder.
 * The encoders take 16-bit PCM at 8 kHz; this lifts it before the codec, with a hard
 * clamp so a loud sample cannot wrap. Measured value: not measured on air; the bench
 * steps below report deviation, not loudness. */
#ifndef DIGIVOICE_GAIN_H
#include <stdint.h>
#define DIGIVOICE_GAIN_H

#define DIG_VOICE_GAIN_Q8 1434u	/* about +15 dB over unity; P25 keeps its own limiter */

static inline int16_t dig_voice_gain(int16_t v)
{
	int32_t x = ((int32_t)v * (int32_t)DIG_VOICE_GAIN_Q8) >> 8;
	if (x > 32767) return 32767;
	if (x < -32768) return -32768;
	return (int16_t)x;
}

#endif
