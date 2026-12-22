// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: the radio's factory calibration (read only, from the data flash page with block ID 2)
#pragma once
#include <stdint.h>
int cal_load(void);			// 1 if the factory page was found
int cal_valid(void);
uint8_t cal_sub_level(int dcs);		// 1.2.1: the FD6818's CTCSS (0) / DCS (1) transmit level
uint8_t cal_tx_center(void);		// TX I/Q center (128 without calibration)
uint16_t cal_rx_adjust(void);		// 1.1.2: the receive frequency adjust (RF_MOD_BIAS high half)
uint16_t cal_modcal(uint32_t hz);	// modulation balance word for RF_MOD_BIAS
void cal_set_high_full(int on);		// 1.5 (PR #86): 1 (default, as stock): High is the PA's top; 0: 5 W, as rated
int cal_high_full(void);
uint16_t cal_drive(uint32_t hz, int level);	// PA drive (DAC B): level 0 low (about 1 W), 1 mid (about 5 W), 2 high
uint8_t cal_reg40(uint32_t hz);		// FD6818 0x40 byte on FM transmit (TX deviation)
uint32_t cal_page(void);			// where the factory page was found (0 = none)
uint32_t cal_radio_id(void);		// 1.2: CRC-32 of the calibration working image (the radio ID in About)
