// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Manuel - EA7JRS
// WaveX DM-32: the LED patterns, stepped 10 ms at a time as the main loop does (led.c)
#include <stdio.h>
#include <string.h>
#include "../src/led.h"
static int checks, fails;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL "); printf(__VA_ARGS__); printf("\n"); } } while (0)
static int gon, ron, both, flashes;	// ms with green, red, both; how many times it lit
static void run(led_in_t in, int ms)
{
	int g, r, was = 0; gon = ron = both = flashes = 0;
	for (int i = 0; i < ms; i += 10) { led_step(&in, 10, &g, &r); gon += g * 10; ron += r * 10; both += g && r ? 10 : 0; if ((g || r) && !was) flashes++; was = g || r; }
}
int main(void)
{
	led_in_t z; memset(&z, 0, sizeof z);
	led_in_t a = z; a.mode = LED_OFF; a.tx = 1; a.rx = 1; run(a, 3000); CHECK(!gon && !ron, "off");
	a = z; a.mode = LED_RXTX; a.tx = 1; run(a, 1000); CHECK(ron == 1000 && !gon, "RX/TX: transmitting red");
	a = z; a.mode = LED_RXTX; a.rx = 1; run(a, 1000); CHECK(gon == 1000 && !ron, "RX/TX: receiving green");
	a = z; a.mode = LED_RXTX; a.notice = 1; a.emerg = 1; a.blocked = 1; run(a, 6000); CHECK(!gon && !ron, "RX/TX: nothing else, as before");
	a = z; a.mode = LED_BLINK; run(a, 10000); CHECK(flashes == 2 && gon == 120 && !ron, "blink: every 5 s, %d flashes %d ms", flashes, gon);
	a.lit = 1; run(a, 10000); CHECK(!gon, "blink: not with the screen lit");
	a = z; a.mode = LED_ALL; a.tx = 1; a.emerg = 1; a.rx = 1; run(a, 1000); CHECK(ron == 1000 && !gon, "all: transmitting wins");
	a = z; a.mode = LED_ALL; a.emerg = 1; run(a, 2000); CHECK(ron == 1000 && flashes >= 4 && flashes <= 5 && !gon, "all: emergency, 2 flashes a second: %d %d", ron, flashes);
	a.rx = 1; run(a, 2000); CHECK(ron == 1000 && gon == 1000 && !both, "all: emergency while receiving: green in the gaps");
	a = z; a.mode = LED_ALL; a.rx = 1; a.blocked = 1; a.notice = 1; run(a, 1000); CHECK(gon == 1000 && !ron, "all: receiving");
	a = z; a.mode = LED_ALL; a.blocked = 1; a.notice = 1; run(a, 1000); CHECK(both == 1000, "all: a muted signal, orange");
	a = z; a.mode = LED_ALL; a.notice = 1; a.lit = 1; run(a, 10000); CHECK(flashes >= 2 && flashes <= 3 && both == 2000 && gon == 2000, "all: unread, orange 1 s every 5 s: %d %d", flashes, both);
	a = z; a.mode = LED_ALL; a.scanning = 1; a.lit = 1; run(a, 5000); CHECK(flashes >= 5 && flashes <= 6 && gon == 200 && !ron, "all: scanning, one a second: %d", flashes);
	a = z; a.mode = LED_ALL; a.batt_low = 1; run(a, 10000); CHECK(ron == 120 && gon == 120 && flashes == 4, "all: battery low, red and the idle green: %d %d %d", ron, gon, flashes);
	a.lit = 1; run(a, 10000); CHECK(!ron && !gon, "all: battery low, not with the screen lit");
	printf("led_test: %d checks, %d failed\n", checks, fails);
	return fails != 0;
}
