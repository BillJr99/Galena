// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32 user interface: the iPhone-style home card, the app grid with its dock, Settings and the apps.
#pragma once
#include <stdint.h>

enum {
	K_NONE, K_0, K_1, K_2, K_3, K_4, K_5, K_6, K_7, K_8, K_9, K_STAR, K_HASH,
	K_OK, K_BACK, K_UP, K_DOWN, K_P1, K_P2, K_SK1, K_SK2, K_PTT, K_COUNT
};

// What the radio is doing, as the screens show it. The radio code fills it in
typedef struct {
	char name[17];		// channel name
	uint32_t hz;		// receive frequency
	uint16_t ch;		// channel number, 0 = VFO
	uint8_t mode;		// 0 FM, 1 DMR, 2 P25, 3 NXDN
	uint8_t sq;		// squelch 0..9
	uint8_t level;		// signal 0..12
	uint8_t rx, tx;
	uint8_t ts, cc;		// DMR timeslot, colour code
	uint16_t nac;		// P25
	uint32_t tg;		// DMR / P25 talkgroup
	uint32_t src;		// DMR / P25 caller ID
	uint8_t group;
	char tg_name[17];
	char b_name[17];	// side B
	uint32_t b_hz;
	uint32_t tx_hz;		// transmit frequency (a repeater offset makes it differ)
	uint8_t b_mode;
	uint16_t battery_mv;	// pack voltage (0 unknown)
	uint8_t battery;	// percent
	int16_t battery_raw;	// last ADC reading, -1 none
	uint8_t battery_ok;	// the ADC finished (not timed out)
	uint8_t hour, minute;	// local time (from GPS, or counted)
	uint8_t power;		// 0 low, 1 mid, 2 high
	uint16_t tone;		// receive CTCSS, 0.1 Hz
	uint8_t wide, am, scan, dual;	// dual: 1 on, 2 listening to B
	uint8_t vox;			// 1.2: the transmission was keyed by VOX (the home screen says so)
	uint8_t blocked;		// 1.3: a signal is here without the tone or code listened for (muted): the home screen says so
	uint16_t b_tone;		// the other side's receive tone or code
	uint8_t b_cc, b_ts;		// and its DMR colour code and slot
	uint32_t b_tg;			// and talk group
} radio_view_t;

extern radio_view_t rv;

void ui_init(void);
void ui_key(int key);
void ui_refresh(void);			// redraw the screen (a change made from the cable)		// a key press
int ui_cat_mode(int v);			// CAT: the VFO's mode (0 FM, 9 SSB, 10 AM)
void ui_knob(int dir);		// the channel knob: +1 one step clockwise, -1 back
void ui_knob_n(int n);		// PR #245: n queued clicks, the first the usual way and the rest of a VFO turn at once
void ui_redraw(void);		// the whole screen
void ui_tick(uint32_t ms);	// time passes: clock, GPS, toasts
uint32_t ui_backlight_ms(void);	// Settings > Backlight in ms, 0 = always on
int ui_gps_on(void);		// Settings > GPS
int ui_boot_sound(void);
int ui_sleep_due(void);
int ui_watchdog_on(void);
void ui_toast(const char *s);
int ui_zone_shown(int z);		// 1.4.1: the ZONES app lists zone z
void ui_pc_note(const char *what, uint32_t done, uint32_t total, int fin); // 1.3.1: the PC's work over the cable, on the screen
void ui_aprs_map_invalidate(void);	// the cable replaced the N6 map: drop the cached header
int ui_pc_active(void);		// 1.1: Settings > Watchdog		// 1.1: the sleep timer has run out
uint32_t ui_apo_ms(void);		// Settings > Auto power off, 0 off		// Settings > Start-up sound
void ui_key_raw(int key);
void ui_tone_screen_off(void);		// 1.8: screen dark leaves the Tone finder: the channel and squelch go back
void ui_tone_pc_write(void);		// 1.8: a cable write leaves the Tone finder the same way
void ui_ptt(int down);		// PTT pressed / released	// every key as it is held (the key test screen)
void ui_fm_pause(void);		// pause broadcast FM for a transmission that goes ahead (CAT/net PTT, hotspot)
int ui_fm_on(void);		// broadcast FM playing (tests)
void ui_reapply(void);			// settings changed from the PC: the keys and signalling to the radio
void ui_clean_start(void);		// 1.3, a personal build kept clean (WAVEX_NORPT) only: the VFO's offset, tone and code off
void ui_notes(int *txt, int *calls);	// 1.6 (the PC simulator's tests): DMR texts not read, private calls not answered
int ui_ched_n(void);			// 1.7 (the PC simulator's tests): the channel editor's rows
int ui_ct_state(void);			// 1.7 (the PC simulator's tests): the Contacts page's state
const char *ui_toast_text(void);		// (the PC simulator's tests): the last toast's text
const char *ui_cwb_note(void);		// (the PC simulator's tests): the CW beacon page's note
int ui_seed_rtc_local(const uint8_t rtc[7]);	// 1.7 (Eric, PR #157): the clock from the RTC at power-on
const char *ui_home_freq_text(void);		// (the PC simulator's tests): the last home frequency line
int ui_ched_row(int i, char *a, char *b);	// 1.7: one editor row, its label and value (0: no such row)
