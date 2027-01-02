// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdint.h>

// AIS and TETRA share one receiver. First stop DMR and select rf_dmr(1, hz).
// Bench only: 25 kHz IF, nominal 32000 Hz, flat response to 9 kHz, gain and sign.
// Supply the magnitude and sign of a measured +1 kHz offset, or 0,0 if unknown.
// Samples stay signed and unscaled. No AGC, filtering or polarity correction.
typedef struct {
	uint32_t rate_hz;        // measured over 125 block intervals, zero until available
	uint32_t lost_blocks;    // overwritten halves since open
	uint16_t counts_per_khz;
	int8_t polarity;         // +1, -1 or 0 (unknown)
} wide_info_t;

int c7_wide_open(uint16_t counts_per_khz, int polarity);
int c7_wide_read(int16_t out[256]);  // 256 samples from the normal tap ring or 0
int c7_wide_info(wide_info_t *info); // 0 if closed
void c7_wide_close(void);
void c7_wide_block(void);           // audio pump only, once per captured half
#if defined(GALENA_SIM)
void wide_fake_on(int on);		// host test: the fake tap on/off (off: open fails, as on a radio without it)
void wide_fake_feed(const int16_t *s, int n);	// samples the next reads replay
const char *wide_fake_log(void);		// "OOCC": the open/close order the code asked for
#endif
