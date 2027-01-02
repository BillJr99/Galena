// SPDX-License-Identifier: GPL-3.0-or-later
// Tests/ships AIS receiver: the two marine channels in turn (src/aisrx.c ais_tick) and the wide tap's
// refusal, on the PC. Pure C: the receiver stands on the shared dvmem and calls radio_vfo, c7_wide_open,
// c7_wide_close and board_ticks, which this test supplies.
//
// The dwell is a time counted from the caller's milliseconds (radio_tick's argument), not the radio's
// 84 MHz board_ticks, which wraps in 51 s.
 #include <stdio.h>
 #include <string.h>
 #include <math.h>
 #include "../src/aisrx.h"
 #include "../src/dvmem.h"
 #include "../src/fmath.h"			// geo.c's own maths, as tests/geo_test.c supplies on a PC
 #include "../src/geo.h"			// the detail screen's range, whose units the review checked
 
 double m_sin(double x) { return sin(x); } double m_cos(double x) { return cos(x); }
 double m_sqrt(double x) { return sqrt(x); } double m_atan2(double y, double x) { return atan2(y, x); }
 double m_asin(double x) { return asin(x); } double m_fmod(double x, double y) { double r = fmod(x, y); return r < 0 ? r + y : r; }

static int fails, checks;
#define CHECK(c, m) do { checks++; if (!(c)) { printf("FAIL %s\n", m); fails++; } else printf("ok   %s\n", m); } while (0)

// ---- the board and the receiver the app talks to ----

static unsigned now_ms;			// the caller's clock, in milliseconds
static unsigned tuney_hz;		// the last channel radio_vfo was given
static int tune_n;			// how many times it was called
static int tap_opens = 1;		// 0: the wide tap refuses (a voice build, or a chip that will not)
static int tap_closed;
void radio_vfo(uint32_t hz);
static void pump(void) { uint32_t hz = ais_retune_hz(); if (hz) radio_vfo(hz); }

uint32_t board_ticks(void) { return now_ms * 84000u; }		// 84 MHz, as the radio counts
void radio_vfo(uint32_t hz) { tuney_hz = hz; tune_n++; }
int c7_wide_open(unsigned gain, int sign) { (void)gain; (void)sign; return tap_opens; }
void c7_wide_close(void) { tap_closed++; }

// geo_metres_e5 is what the detail screen's range is taken from (src/geo.c)
static void test_units(void)
{
 	// 0.01 degrees north is 1111.95 m: geo_metres_e5 answers in metres, so the detail screen's "Away" line
 	// must format it (put_dist_m) rather than divide by 1000 and label the result "m"
 	uint32_t m = geo_metres_e5(3653000, -629000, 3654000, -629000);
 	CHECK(m == 1112u, "geo_metres_e5 answers in metres, not kilometres");
}

static void test_dwell(void)
{
	unsigned chan;
	ais_rx_t *r = (ais_rx_t *)dvmem;

	tap_opens = 1; tap_closed = 0; tune_n = 0; tuney_hz = 0; now_ms = 0;
	CHECK(ais_open(1) == 1, "the receiver opens when the wide tap opens");
	CHECK(r->running == 1 && ais_running() == 1, "it says it is running");
	CHECK(ais_refuse() == 0, "no refusal while it runs");
	ais_mode(1);							// Both channels in turn

	ais_tick(AIS_DWELL_MS - 1);			// just short of it
	pump();
	chan = r->chan;
	CHECK(tune_n == 0 && chan == 0, "no channel change before the dwell");
	ais_tick(1);					// the dwell is reached by time, not by a count of ticks
	pump();
	CHECK(tune_n == 1 && tuney_hz == AIS_CH_B_HZ && r->chan == 1, "the dwell moves the receiver to channel B");
	ais_tick(AIS_DWELL_MS);
	pump();
	CHECK(tune_n == 2 && tuney_hz == AIS_CH_A_HZ && r->chan == 0, "the next dwell moves it back to channel A");

	CHECK(ais_open(0) == 0 && r->running == 0, "closing stops the receiver");
}

static void test_refusal(void)
{
	ais_rx_t *r = (ais_rx_t *)dvmem;

	tap_opens = 0; tap_closed = 0; tune_n = 0; now_ms = 0;
	CHECK(ais_open(1) == 0, "a refused wide tap will not open the receiver");
	CHECK(ais_refuse() == 1, "it reports the refusal");
	CHECK(tune_n == 0, "a refused tap tunes nothing");
	for (unsigned ms = 0; ms < AIS_DWELL_MS * 2; ms += 1000) { ais_tick(1000); pump(); }
	CHECK(tune_n == 0, "nothing retunes while the tap is refused");
	CHECK(ais_open(0) == 0 && ais_refuse() == 0, "leaving the app clears the refusal");
}

int main(void)
{
	test_units();
	test_dwell();
	test_refusal();
	printf("%d checks, %d failed\n", checks, fails);
	return fails != 0;
}
