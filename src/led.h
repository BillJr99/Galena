// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Manuel - EA7JRS
// WaveX DM-32: what the top LED shows, as the status LEDs of the APRS LoRa+ tracker (TX, RX, MSG, EMG). The LED has a
// green and a red part; both on is taken as orange. Called every main-loop tick (main.c), it says which parts are on.
#pragma once
#include <stdint.h>

enum { LED_OFF, LED_RXTX, LED_BLINK, LED_ALL };	// Settings > Display & sound > LED
typedef struct {
	uint8_t mode;		// LED_*
	uint8_t tx, rx;		// transmitting; receiving (the audio open)
	uint8_t blocked;	// a signal muted by the tone or code listened for
	uint8_t emerg;		// your emergency on, or one received / a weather alert on the screen
	uint8_t notice;		// something unread: an APRS message, a text, a page
	uint8_t scanning;	// a scan running
	uint8_t batt_low;	// under 15 %
	uint8_t lit;		// the screen is lit
} led_in_t;
// LED_RXTX and LED_BLINK as before: red transmitting, green receiving, and with LED_BLINK a green blink every 5 s
// while the screen is dim. LED_ALL, in this order (the first that applies):
//   transmitting  red
//   emergency     red 0.25 s on, 0.25 s off (green in the gaps while receiving), as the tracker's alarm
//   receiving     green
//   muted signal  orange
//   unread        orange 1 s every 5 s, as the tracker's message LED (it is blue on the T-TWR; this LED has no blue)
//   scanning      a short green blink every second
//   battery low   a short red blink every 5 s (screen dim)
//   idle          a short green blink every 5 s (screen dim)
void led_step(const led_in_t *in, uint32_t dt, int *green, int *red);
