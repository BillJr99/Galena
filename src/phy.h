// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: transmit on the HR_C7000's physical layer: a 144-symbol chunk per 30 ms slot, from a source (P25)
#pragma once
#include <stdint.h>

typedef int (*phy_source_t)(uint8_t out[36]);	// 1 a chunk, 2 the last one, 0 none ready (an idle slot goes)
typedef void (*phy_mic_t)(const int16_t *x, int n);	// the microphone, 80 samples every 10 ms

typedef struct { uint32_t slots, underruns, chunks, stalls; } phy_stats_t;
extern phy_stats_t phy_stats;

void phy_data_burst(void);	// call right before phy_tx_begin: a text burst, allowed on GMRS as FM is
int phy_tx_begin(uint32_t tx_hz, int power, uint16_t dev_hz, uint8_t idle, phy_source_t src, phy_mic_t mic);
void phy_poll(void);		// main loop: the watchdog
int phy_busy(void);		// still transmitting (the last chunk and the idle tail included). Not a plain question: when
				// the layer is off it also turns the modem's interrupts off (DMR's and VOX's), so only while it sends
void phy_abort(void);
