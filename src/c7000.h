// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdint.h>
void c7_init(uint8_t tx_center);
void c7_mic_gain(uint8_t db);			// 0..42 dB
void c7_mod_bias(uint8_t tx_center, uint16_t modcal);
void c7_tx_tone(int type, uint16_t value);	// 0 none, 1 CTCSS (0.1 Hz), 2 DCS, 3 DCS inverted (octal code)
void c7_fm_tx(int wide);			// FM PTT on: the mic (or a tone) on the carrier
void c7_fm_idle(void);
int c7_dcs_tail(void);
void c7_ctcss_tail(uint8_t t);			// 1.7 (N2UGS): 0 Off, 1 180, 2 120, 3 55 Hz, for the next CTCSS
int c7_ctcss_tail_run(int on);			// 1.7 (N2UGS): the CTCSS tail now; 1: the caller keeps the carrier
void c7_tone(uint32_t hz);			// a tone instead of the mic, 0 = off
void c7_tone_level(uint8_t l);		// 1.5: the next tones' deviation, 0xFF full (0: full)
extern volatile uint16_t c7_mic_pk;		// 1.5 (#76): the loudest mic sample the digital modes took since it was read
int c7_mic_peak(void);				// it, and from 0 again
void c7_tone_freq(uint32_t hz);
void c7_fm_rx(int wide);
void c7_play(int on);
int c7_audio_half(int16_t *out);
void c7_audio_pump(void);		// 1.4: the 2 ms timer interrupt takes the receive audio halves (voice.c)
void c7_audio_flush(void);
void c7_audio_off(void);			// test4: the pump off now (transmit); it starts again with the next c7_audio_half
extern volatile uint32_t c7_tap_lost;
void c7_dmr_init(void);
void c7_dmr_enter(uint8_t tx_center, uint16_t modcal, int cc, int any);
void c7_dmr_cc(int cc, int any);	// 1.3: the color code; any 0 = only that code is received (b12 sync threshold on)
uint32_t c7_rf_mode(void);		// Tools > DMR check
void c7_rf_mode_gain(int sixteenths);
void c7_rf_mode_flip(void);
void c7_rx_way(void);			// 1.3: RF_MODE's receive inversion by the RF driver's audio output (rf_dmr_b_af)
void c7_dmr_leave(void);
void c7_tap(int on);

void c7_phy_begin(uint8_t tx_center, uint16_t modcal, uint16_t dev_hz, uint8_t idle);	// physical-layer transmit
void c7_phy_end(void);
void c7_dtmf(uint16_t low, uint16_t high);	// DTMF pair on the transmitter (0 off)
void c7_mic_pcm(int on);		// mic samples to the CPU (VOX)
