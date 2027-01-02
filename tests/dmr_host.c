// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32 host test: the DMR driver (src/dmr.c) and the modem's color code set-up (src/c7000.c) on the PC, against
// a model of the registers they touch and of the interrupts they get. No radio and no chip: it checks the driver's own
// logic (what it writes, in which order, and when it gives up or starts again), not what the HR_C7000 makes of it.
//   gcc -O1 -w -Isrc -o build/dmr_host tests/dmr_host.c tests/dmr_host_c7.c && ./build/dmr_host
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>

#include "../src/hw.h"
#undef REG
volatile uint32_t *host_reg(uint32_t a);
#define REG(a) (*host_reg((uint32_t)(a)))
#define key_t wx_key_t		// (the driver's own name; the PC's headers have a type called that)
// the slot engine is tested whether or not this build has the voice code: dmr_tx's one check of it is a switch here
#include "../src/digivoice.h"
#undef voice_ready
static int voice_built = 1;
#define voice_ready voice_built
#include "../src/dmr.c"

int radio_tx_listen_only(void) { return 0; }	// F1: no trunking state in this host test

// ---- the registers: the modem's (0x11000000), the timers' (0x14000000); everything else one spare word. The
// request registers clear as the chip's do: a write to SYS_INTERP_CLEAR (0x3A0) takes its bits out of the list
// (0x398), one to INTERP_CLEAR (0x3B0) out of the pending word. A write is seen at the next access (the driver gets a
// pointer), which is soon enough: every access comes through here ----
static uint32_t c7[0x1000 / 4], tmr[0x100 / 4], spare, ts_pending;
static uint32_t last_off = 0xFFFFFFFF, last_val;
// The slot clock, as the chip's notes describe it: it runs in active timing (our own) and while the chip holds a
// sender's timing, and stops when the slot syncs are released with no sender there ("an empty channel gives no slot
// interrupts"). dead: the fault under test, no slot interrupts whatever is written
static int timing, sender, dead;
static uint32_t now_t, next_slot;
#define WLOG 4096
static struct { uint16_t off; uint32_t v; } wlog[WLOG];
static int wn;
static void settle(void)
{
	if (last_off != 0xFFFFFFFF && c7[last_off / 4] != last_val) {	// the last access was a write of another value
		uint32_t v = c7[last_off / 4];
		if (wn < WLOG) { wlog[wn].off = (uint16_t)last_off; wlog[wn].v = v; wn++; }
		if (last_off == 0x408 && (v & 0xC00000) == 0xC00000) timing = sender;	// both slot syncs released
		if (last_off == 0x400 && (v & 3) == 3 && !timing) { timing = 1; next_slot = now_t + 5u * 84000u; }	// active timing
	}
	if (c7[0x3A0 / 4]) { c7[0x398 / 4] &= ~c7[0x3A0 / 4]; c7[0x3A0 / 4] = 0; }
	if (c7[0x3B0 / 4]) { ts_pending &= ~c7[0x3B0 / 4]; c7[0x3B0 / 4] = 0; }
	last_off = 0xFFFFFFFF;
}
volatile uint32_t *host_reg(uint32_t a)
{
	settle();
	if ((a & 0xFFFFF000u) == 0x11000000u) { last_off = a & 0xFFF; last_val = c7[last_off / 4]; if (last_off == 0x3A0 || last_off == 0x3B0) last_val = 0; return &c7[last_off / 4]; }
	if ((a & 0xFFFFFF00u) == 0x14000000u) return &tmr[(a & 0xFF) / 4];
	return &spare;
}
#define R(o) (settle(), c7[(o) / 4])
static int wfind(int from, uint16_t off, uint32_t v) { settle(); if (from < 0) from = 0; for (int i = from; i < wn; i++) if (wlog[i].off == off && wlog[i].v == v) return i; return -1; }

// ---- time and interrupts. board_ticks() moves the clock 50 us a call, so loops that wait on it end; while the
// model's slot clock runs it gives the timeslot interrupt every 30 ms, the RF TX interrupt 2.6 ms before a slot the
// driver armed, and timer 5's after the burst, all only with interrupts on (not inside irq_off, not inside a handler) ----
static uint32_t rftx_at, t5_at;
static int masked, in_isr, rftx_due, t5_due;
static irq_fn handler[64];
static int key_on, key_off_n, stat_voice_out, stat_rfdmr, stat_ticks_given, stat_rftx_given;
static void run_isr(int src) { if (handler[src]) { in_isr++; handler[src](); in_isr--; } }
static void events(void)
{
	if (masked || in_isr) return;
	if (rftx_due && (int32_t)(now_t - rftx_at) >= 0) { rftx_due = 0; stat_rftx_given++; ts_pending |= 4; run_isr(IRQ_MODEM_RFTX); t5_due = 1; t5_at = now_t + 31250u * 84u; }
	if (t5_due && (int32_t)(now_t - t5_at) >= 0) { t5_due = 0; run_isr(IRQ_T5); }
	if (!dead && timing && (int32_t)(now_t - next_slot) >= 0) {
		next_slot += 30u * TICK_MS;
		stat_ticks_given++;
		ts_pending |= 3;
		run_isr(IRQ_MODEM_TSTX);
		settle();
		if (c7[0x408 / 4] == 0x80) { rftx_due = 1; rftx_at = next_slot - 2600u * 84u; }	// a burst armed for the next slot
	}
}
uint32_t board_ticks(void) { now_t += 4200; events(); return now_t; }
static void run_ms(uint32_t ms) { uint32_t end = now_t + ms * TICK_MS; while ((int32_t)(end - now_t) > 0) { board_ticks(); dmr_poll(); } }
static void idle_ms(uint32_t ms) { uint32_t end = now_t + ms * TICK_MS; while ((int32_t)(end - now_t) > 0) board_ticks(); }	// (no main loop: only interrupts)
uint32_t irq_off(void) { masked++; return 0; }
void irq_restore(uint32_t p) { (void)p; masked--; }
void irq_on(void) {}
void irq_set(int src, irq_fn fn) { handler[src] = fn; }
void irq_enable(int src, int on) { (void)src; (void)on; }
void delay_ms(uint32_t ms) { (void)ms; }

// ---- the rest of the radio, as little as the driver needs ----
rf_status_t rf;
void rf_dmr(int on, uint32_t hz) { (void)on; (void)hz; stat_rfdmr++; }
void rf_dmr_b_reset(void) {}
void rf_dmr_b_set(int a, int b) { (void)a; (void)b; }
int rf_dmr_b_af(void) { return rf.section != 'B'; }
int rf_dmr_level(void) { return -120; }

void rf_dmr_tx_setup(uint32_t hz, int power) { (void)hz; (void)power; }
int rf_dmr_key(int on) { if (on) { key_on++; rf.pa_keys++; } else key_off_n++; return on; }
int tx_policy_ok(uint32_t hz, int digital) { (void)hz; (void)digital; return 1; }
uint8_t cal_tx_center(void) { return 115; }
uint16_t cal_modcal(uint32_t hz) { (void)hz; return 0x4D4D; }
#ifdef VOICE_AMBE	// (without: the stand-ins of digivoice.h, as the radio has them)
void codec_decode(const uint8_t bits[49], int16_t pcm[CODEC_FRAME]) { (void)bits; memset(pcm, 0, sizeof(int16_t) * CODEC_FRAME); }
void codec_encode(const int16_t pcm[CODEC_FRAME], uint8_t bits[49]) { (void)pcm; memset(bits, 0, 49); }
int ambe_decode(const uint8_t *in9, uint8_t *bits49) { (void)in9; memset(bits49, 0, 49); return 0; }
void ambe_encode(const uint8_t *bits49, uint8_t *out9) { (void)bits49; memset(out9, 0, 9); }
#endif
void t3_rx(int dtype, const volatile uint8_t *b, int crc_ok, int slot, int cc) { (void)dtype; (void)b; (void)crc_ok; (void)slot; (void)cc; }
void voice_init(void) {}
int voice_room(void) { return 1; }
static int stat_loud;			// samples that are not silence
void voice_out(const int16_t *pcm) { for (int i = 0; i < CODEC_FRAME; i++) stat_loud += pcm[i] != 0; stat_voice_out++; }
void voice_idle_check(void) {}
void voice_stop(void) {}

// ---- what the chip reports: a slot deframed (RX_TYPE_INFO) with the system interrupt ----
#define INFO_VOICE(n, cc)	(((uint32_t)(n) << 12) | ((uint32_t)(cc) << 4) | 1u)
#define INFO_DATA(t, cc)	(((uint32_t)(t) << 8) | ((uint32_t)(cc) << 4) | 2u)
#define INFO_NOTHING		0x00000015u
static void sender_on(void) { sender = 1; if (!timing) { timing = 1; next_slot = now_t + 9u * TICK_MS; } }	// the chip finds a sender: its slot ticks
static void deframed(uint32_t info) { settle(); c7[0x390 / 4] = info; c7[0x398 / 4] |= 8; run_isr(IRQ_MODEM_SYS); }
static void lc_to_rxram(uint32_t dst, uint32_t src) { volatile uint8_t *r = RXRAM; memset((void *)r, 0, 12); r[3] = (uint8_t)(dst >> 16); r[4] = (uint8_t)(dst >> 8); r[5] = (uint8_t)dst; r[6] = (uint8_t)(src >> 16); r[7] = (uint8_t)(src >> 8); r[8] = (uint8_t)src; }

static int fails, checks;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL line %d: %s  (", __LINE__, #c); printf(__VA_ARGS__); printf(")\n"); } } while (0)

static void fresh(char section, int cc_mode, uint32_t t0)
{
	if (active) dmr_stop();
	memset(c7, 0, sizeof c7); memset(&dmr_stats, 0, sizeof dmr_stats); memset(&dmr_diag, 0, sizeof dmr_diag);
	c7[0x39C / 4] = 0x1187F;		// the system interrupt mask, as c7_dmr_init leaves it
	c7[0x104 / 4] = 0x03269860;		// RF_MODE as c7_init leaves it
	wn = 0; ts_pending = 0; timing = sender = dead = 0; rftx_due = t5_due = 0; masked = in_isr = 0;
	key_on = key_off_n = stat_voice_out = 0; rf.pa_keys = 0; dmr_rftx_n = 0;
	now_t = t0; next_slot = now_t + 30u * TICK_MS;
	rf.section = section; dmr_cc_mode = (uint8_t)cc_mode;
	repeater = 0;
	dmr_start(441000000, 1, 1);
}

static void test_start(void)
{
	// the classic section, by itself: every color code, the fixed sync threshold (as every version before)
	fresh('A', 0, 1000);
	CHECK(R(0x384) == 0x101, "LOCAL_CC %X", R(0x384));
	CHECK(R(0x104) == 0x03268860, "RF_MODE %X", R(0x104));
	CHECK(dmr_diag.any == 1, "any %d", dmr_diag.any);
	CHECK(R(0x400) == 0xC0 && R(0x404) == 5 && R(0x408) == 0x40 && R(0x388) == 2 && R(0x100) == 0x6E, "receive set-up %X %X %X", R(0x400), R(0x404), R(0x408));
	// the restart's order: requests dropped, the mode pass, passive timing, slots off, syncs released, receive, slots on
	int a = wfind(0, 0x100, 0x80), b = wfind(a, 0x100, 0x6E), c = wfind(b, 0x400, 0xC0), d = wfind(c, 0x408, 0xC00000), e = wfind(d, 0x408, 0x40), f = wfind(e, 0x404, 5);
	CHECK(a >= 0 && b > a && c > b && d > c && e > d && f > e, "restart order %d %d %d %d %d %d", a, b, c, d, e, f);
	// the newer section, by itself: only the channel's code, the threshold that follows the signal, no inversion
	fresh('B', 0, 1000);
	CHECK(R(0x384) == 0x001, "LOCAL_CC %X", R(0x384));
	CHECK(R(0x104) == 0x03261860, "RF_MODE %X", R(0x104));
	CHECK(dmr_diag.any == 0, "any %d", dmr_diag.any);
	{ int cc = wfind(0, 0x384, 0x001), m = wfind(0, 0x104, 0x03261860); CHECK(cc >= 0 && m > cc, "cc_opt 0 before b12 goes on: %d %d", cc, m); }
	// set by hand, both ways on both sections
	fresh('B', 2, 1000);
	CHECK(R(0x384) == 0x101 && R(0x104) == 0x03260860 && dmr_diag.any == 1, "B any: %X %X", R(0x384), R(0x104));
	fresh('A', 1, 1000);
	CHECK(R(0x384) == 0x001 && R(0x104) == 0x03269860 && dmr_diag.any == 0, "A match: %X %X", R(0x384), R(0x104));
	// from the channel's code to every code while running (the mode key, then the tune): b12 off before cc_opt 1
	wn = 0; dmr_cc_mode = 2; dmr_stop(); dmr_start(441000000, 3, 1);
	{ int m = wfind(0, 0x104, 0x03268860), cc = wfind(0, 0x384, 0x103); CHECK(m >= 0 && cc > m, "b12 off before cc_opt 1: %d %d", m, cc); }
	CHECK(R(0x384) == 0x103 && !(R(0x104) & 0x1000), "any after match: %X %X", R(0x384), R(0x104));
	// leaving DMR puts the FM word back
	dmr_stop();
	CHECK(R(0x104) == 0x03269860 && R(0x100) == 0x80, "left: %X %X", R(0x104), R(0x100));
}

// a direct transmission with the slot clock running: three headers, voice A to F, the terminator; one burst every
// other slot, each keyed and unkeyed; then receive on our timing for 150 ms and the full restart
static void test_tx_refused(char section, uint32_t t0)	// a build with no AMBE voice code: no key-up at all, the receiver goes on
{
	fresh(section, 0, t0);
	int w0 = wn;
	voice_built = 0;
	CHECK(dmr_tx(1, 441000000, 0, 9, 1, 555555) == 0, "refused");
	CHECK(!dmr_transmitting() && wn == w0, "nothing set up: %d writes", wn - w0);
	run_ms(1000);
	CHECK(key_on == 0 && dmr_stats.tx_bursts == 0 && dmr_rftx_n == 0, "nothing on the air: %d keyed, %u bursts", key_on, dmr_stats.tx_bursts);
	CHECK(R(0x400) == 0xC0 && R(0x408) == 0x40, "still receiving: %X %X", R(0x400), R(0x408));
	voice_built = 1;
}
static void test_tx(char section, uint32_t t0)
{
	fresh(section, 0, t0);
	uint32_t restarts0 = dmr_stats.restarts;
	CHECK(dmr_tx(1, 441000000, 0, 9, 1, 555555) == 1, "key-up");
	CHECK(R(0x400) == 0xC3 && timing, "active timing %X", R(0x400));
	int w0 = wn;
	run_ms(1000);
	CHECK(dmr_transmitting(), "still sending");
	CHECK(dmr_diag.stalls == 0, "stalls %u", dmr_diag.stalls);
	// 1000 ms: 33 ticks, 16 or 17 armed: 3 headers and the voice bursts
	CHECK(dmr_diag.tx_ticks >= 32 && dmr_diag.tx_ticks <= 34, "tx ticks %u", dmr_diag.tx_ticks);
	CHECK(dmr_stats.tx_bursts >= 12 && dmr_stats.tx_bursts <= 14, "voice bursts %u", dmr_stats.tx_bursts);
	CHECK(dmr_rftx_n == dmr_stats.tx_bursts + 3 || dmr_rftx_n + 1 == dmr_stats.tx_bursts + 3, "bursts keyed %u for %u + 3", dmr_rftx_n, dmr_stats.tx_bursts);
	CHECK(key_on == (int)dmr_rftx_n && key_off_n >= key_on - 1, "PA on %d off %d", key_on, key_off_n);
	{ int h1 = wfind(w0, 0x418, 0x10), v1 = wfind(w0, 0x418, 0x08), v2 = wfind(w0, 0x418, 0x18), v6 = wfind(w0, 0x418, 0x58); CHECK(h1 >= 0 && v1 > h1 && v2 > v1 && v6 > v2, "headers then voice A, B .. F: %d %d %d %d", h1, v1, v2, v6); }
	uint32_t before = now_t;
	CHECK(dmr_tx(0, 0, 0, 0, 0, 0) == 0, "PTT up");
	CHECK(!dmr_transmitting(), "ended");
	CHECK((now_t - before) / TICK_MS < 520, "the end took %u ms", (now_t - before) / TICK_MS);
	CHECK(wfind(w0, 0x418, 0x20) > 0, "a terminator went out");
	CHECK(R(0x400) == 0xC0 && R(0x408) == 0x40, "receive on our timing: %X %X", R(0x400), R(0x408));
	CHECK(dmr_stats.restarts == restarts0 && timing, "no restart yet, our timing kept");
	run_ms(100);
	CHECK(dmr_stats.restarts == restarts0, "kept for an answer at 100 ms");
	run_ms(120);
	CHECK(dmr_stats.restarts == restarts0 + 1 && !timing, "released after 150 ms: %u", dmr_stats.restarts - restarts0);
	run_ms(3000);
	CHECK(dmr_stats.restarts == restarts0 + 1 && dmr_diag.stale == 0, "an empty channel is left alone: %u restarts, %u stale", dmr_stats.restarts - restarts0, dmr_diag.stale);
	CHECK(key_off_n == key_on, "PA off as often as on: %d %d", key_on, key_off_n);
}

// a direct key-up and no slot ticks: restarted after 200 ms, three times, then the transmission ends by itself; with
// ticks after the first restart it simply goes out
static void test_stall(char section, uint32_t t0)
{
	fresh(section, 0, t0);
	uint32_t restarts0 = dmr_stats.restarts;
	dead = 1;
	CHECK(dmr_tx(1, 441000000, 0, 9, 1, 555555) == 1, "key-up");
	run_ms(150);
	CHECK(dmr_diag.stalls == 0 && dmr_transmitting(), "150 ms: not yet (%u)", dmr_diag.stalls);
	int w0 = wn;
	run_ms(100);
	CHECK(dmr_diag.stalls == 1 && dmr_transmitting(), "250 ms: restarted once (%u)", dmr_diag.stalls);
	CHECK(dmr_stats.restarts == restarts0 + 1, "a full restart");
	{ int clr = wfind(w0, 0x3B0, 7), fm = wfind(w0, 0x100, 0x80), act = wfind(w0, 0x400, 0xC3); CHECK(clr >= 0 && fm > clr && act > fm, "requests dropped, the mode pass, active timing again: %d %d %d", clr, fm, act); }
	CHECK(R(0x400) == 0xC3 && R(0x408) == 0, "keyed up again: %X %X", R(0x400), R(0x408));
	dead = 0; next_slot = now_t + 5u * TICK_MS;	// now the clock runs
	run_ms(600);
	CHECK(dmr_diag.stalls == 1 && dmr_stats.tx_bursts >= 6, "it went out: %u stalls, %u voice bursts", dmr_diag.stalls, dmr_stats.tx_bursts);
	dead = 1;				// and stops for good
	run_ms(250); CHECK(dmr_diag.stalls == 2 && dmr_transmitting(), "second restart (%u)", dmr_diag.stalls);
	run_ms(210); CHECK(dmr_diag.stalls == 3 && dmr_transmitting(), "third restart (%u)", dmr_diag.stalls);
	run_ms(210); CHECK(dmr_diag.stalls == 4 && !dmr_transmitting(), "then it ends by itself (%u, sending %d)", dmr_diag.stalls, dmr_transmitting());
	CHECK(!dmr_tx_failed(), "not a repeater's failure");
	dmr_tx_cleanup();			// (radio.c does this when it sees the transmission ended)
	CHECK(R(0x400) == 0xC0 && R(0x408) == 0x40, "receiving: %X %X", R(0x400), R(0x408));
	CHECK(key_off_n >= key_on, "PA off: %d %d", key_on, key_off_n);
	// PTT let go while it is stalled: back at once, not after the 600 ms wait
	fresh(section, 0, t0 + 77);
	dead = 1;
	dmr_tx(1, 441000000, 0, 9, 1, 555555);
	run_ms(120);
	uint32_t before = now_t;
	dmr_tx(0, 0, 0, 0, 0, 0);
	CHECK(!dmr_transmitting() && R(0x400) == 0xC0, "PTT up in a stall: %X", R(0x400));
	CHECK((now_t - before) / TICK_MS <= 610, "took %u ms", (now_t - before) / TICK_MS);
}

// receive: a header, voice, a terminator; the timing dropped 390 ms after the last usable burst; slots the chip can't
// use are not a call and are dropped the same way; ticks with nothing deframed are stale after 600 ms
static void test_rx(char section, uint32_t t0)
{
	fresh(section, 0, t0);
	uint32_t restarts0 = dmr_stats.restarts;
	sender_on();
	lc_to_rxram(9, 444444);
	deframed(INFO_DATA(1, 1));		// a voice LC header
	CHECK(dmr_call.active && dmr_call.src == 444444 && dmr_call.dst == 9 && dmr_call.group, "the call: %u > %u", dmr_call.src, dmr_call.dst);
	for (int sf = 0; sf < 3; sf++) for (int n = 1; n <= 6; n++) { run_ms(60); deframed(INFO_VOICE(n, 1)); }
	run_ms(20);
	CHECK(dmr_stats.bursts == 18 && stat_voice_out == 54, "18 voice bursts, 54 frames played: %u %d", dmr_stats.bursts, stat_voice_out);
	CHECK(stat_loud == 0, "a call with no codec plays silence: %d samples", stat_loud);
	CHECK(dmr_diag.deframes == 19 && dmr_diag.usable == 19 && dmr_stats.unusable == 0, "counts %u %u %u", dmr_diag.deframes, dmr_diag.usable, dmr_stats.unusable);
	CHECK(dmr_stats.restarts == restarts0, "no restart in a call");
	run_ms(40); deframed(INFO_DATA(2, 1));	// the terminator
	CHECK(!dmr_call.active && dmr_stats.terms == 1, "the call ended");
	sender = 0;				// (the sender left; the chip keeps its timing until it is released)
	run_ms(300); CHECK(dmr_stats.restarts == restarts0 && timing, "timing kept 300 ms after it");
	run_ms(120); CHECK(dmr_stats.restarts == restarts0 + 1 && !timing, "dropped after 390 ms: %u", dmr_stats.restarts - restarts0);
	run_ms(2000); CHECK(dmr_stats.restarts == restarts0 + 1 && dmr_diag.stale == 0, "then quiet");
	// a sender the chip can't use (another timing, a weak signal): slots reported, none usable
	sender_on();
	for (int i = 0; i < 10; i++) { run_ms(30); deframed(INFO_NOTHING); }
	CHECK(!dmr_call.active && dmr_diag.usable == 20 && dmr_stats.unusable == 10, "not a call: %u usable, %u not", dmr_diag.usable, dmr_stats.unusable);
	CHECK(dmr_stats.restarts == restarts0 + 1, "still following at 300 ms");
	run_ms(130); CHECK(dmr_stats.restarts == restarts0 + 2, "dropped 390 ms after the first: %u", dmr_stats.restarts - restarts0);
	// slot ticks and nothing deframed at all
	uint32_t stale0 = dmr_diag.stale;
	run_ms(500); CHECK(dmr_diag.stale == stale0, "500 ms of bare ticks: not yet");
	run_ms(200); CHECK(dmr_diag.stale == stale0 + 1 && dmr_stats.restarts == restarts0 + 3, "stale after 600 ms: %u, restarts %u", dmr_diag.stale - stale0, dmr_stats.restarts - restarts0);
	run_ms(700); CHECK(dmr_diag.stale == stale0 + 2, "and again while the ticks go on: %u", dmr_diag.stale - stale0);
	sender = 0;				// the sender leaves: one more release, then no ticks and no restarts
	run_ms(5000); CHECK(dmr_diag.stale <= stale0 + 3 && !timing, "the last timing released: %u", dmr_diag.stale - stale0);
	{ uint32_t r = dmr_stats.restarts; run_ms(5000); CHECK(dmr_stats.restarts == r, "no ticks, no restarts: %u", dmr_stats.restarts - r); }
	// late entry: voice with no header plays too
	stat_voice_out = 0;
	sender_on();
	for (int n = 1; n <= 6; n++) { run_ms(60); deframed(INFO_VOICE(n, 1)); }
	run_ms(20);
	CHECK(stat_voice_out == 18, "late entry played: %d", stat_voice_out);
}

// a system request left pending with no handler run: dropped after 50 ms, and counted
static void test_stuck(uint32_t t0)
{
	fresh('B', 0, t0);
	settle(); c7[0x398 / 4] |= 8;		// (the interrupt was lost: the handler never runs)
	run_ms(30); CHECK(dmr_diag.stuck == 0 && (R(0x398) & 8), "30 ms: left alone");
	run_ms(40); CHECK(dmr_diag.stuck == 1 && !(R(0x398) & 8), "dropped after 50 ms: %u, list %X", dmr_diag.stuck, R(0x398));
	// a request that is being served is not one: the handler runs between the polls
	for (int i = 0; i < 20; i++) { run_ms(20); deframed(INFO_NOTHING); }
	CHECK(dmr_diag.stuck == 1, "served requests are not lost ones: %u", dmr_diag.stuck);
	// one the mask leaves out is not ours
	settle(); c7[0x398 / 4] |= 0x4000;
	run_ms(200); CHECK(dmr_diag.stuck == 1, "masked causes are not counted as lost: %u", dmr_diag.stuck);
	run_ms(400);				// (the receiver's restart after the unusable slots above drops every request)
	// a cause that comes while an older one waits: only the older one is dropped, the new one 50 ms after it came
	settle(); c7[0x398 / 4] = 4;
	run_ms(40); settle(); c7[0x398 / 4] |= 8;
	run_ms(20); CHECK(dmr_diag.stuck == 2 && (R(0x398) & 0xC) == 8, "the older one dropped, the new one kept: %u, list %X", dmr_diag.stuck, R(0x398));
	run_ms(70); CHECK(dmr_diag.stuck == 3 && !(R(0x398) & 0xC), "then the newer: %u, list %X", dmr_diag.stuck, R(0x398));
}

// through a repeater nothing changed: a key-up with the repeater silent waits for it (no stall check there), PTT up ends it
static void test_repeater(uint32_t t0)
{
	fresh('A', 0, t0);
	dmr_set_repeater(1);
	dead = 1;				// (whatever the reason: no slot ticks while it waits for the repeater)
	CHECK(dmr_tx(1, 446000000, 0, 9, 1, 555555) == 1, "key-up");
	CHECK(R(0x400) == 0xC3, "the wake-up in our own timing: %X", R(0x400));
	run_ms(1000);
	CHECK(dmr_diag.stalls == 0 && dmr_transmitting(), "1 s: still waking it: %u stalls, sending %d", dmr_diag.stalls, dmr_transmitting());
	dmr_tx(0, 0, 0, 0, 0, 0);
	CHECK(!dmr_transmitting() && R(0x400) == 0xC4, "PTT up: receiving through the repeater again: %X", R(0x400));
	// PTT held and the repeater never answers (out of range): three wake-ups of 700 ms, then it ends by itself as a
	// repeater's failure ("Repeater didn't answer"); it used to stay in TX with no error for as long as PTT was held
	dmr_tx(1, 446000000, 0, 9, 1, 555555);
	run_ms(1900);
	CHECK(dmr_transmitting(), "1.9 s: third wake-up still waiting");
	run_ms(400);
	CHECK(!dmr_transmitting() && dmr_tx_failed(), "2.3 s: ended, a repeater's failure (sending %d, failed %d)", dmr_transmitting(), dmr_tx_failed());
	CHECK(!dmr_tx_woke_take(), "not an answer");
	dmr_tx_cleanup();
	CHECK(key_off_n >= key_on, "PA off: %d %d", key_on, key_off_n);
	dmr_set_repeater(0);
	// the repeater heard (BS bursts with our colour code, TC alternating), then gone: up only while it is heard, by
	// the clock. It used to stay "up" for good once the slot ticks stopped, and PTT keyed blind with no wake-up
	fresh('A', 0, t0 + 5);
	dmr_set_repeater(1);
	sender_on();
	for (int i = 0; i < 8; i++) { run_ms(30); deframed(INFO_VOICE(1, 1) | 4u | ((uint32_t)(i & 1) << 22)); }
	CHECK(tc_locked(), "the repeater heard: up (agree %d)", tc_agree);
	CHECK(dmr_tx(1, 446000000, 0, 9, 1, 555555) == 1 && dmr_tx_woke_take(), "PTT with the repeater up: admitted at once, the OK beep");
	CHECK(R(0x400) != 0xC3, "no wake-up: %X", R(0x400));
	dmr_tx(0, 0, 0, 0, 0, 0); dmr_tx_cleanup();
	sender = 0; dead = 1;			// it goes quiet: no more slot ticks
	idle_ms(2000);
	CHECK(!tc_locked(), "2 s later: not up any more");
	dmr_tx(1, 446000000, 0, 9, 1, 555555);
	CHECK(R(0x400) == 0xC3 && !dmr_tx_woke_take(), "PTT then wakes it: %X", R(0x400));
	dmr_tx(0, 0, 0, 0, 0, 0); dmr_tx_cleanup();
	// a neighbour on the same frequency with another colour code is not our repeater
	fresh('A', 0, t0 + 9);
	dmr_set_repeater(1);
	sender_on(); dead = 0;
	for (int i = 0; i < 8; i++) { run_ms(30); deframed(INFO_VOICE(1, 2) | 4u | ((uint32_t)(i & 1) << 22)); }
	CHECK(!tc_locked(), "colour code 2 on a CC 1 channel: not our repeater");
	sender = 0;
	dmr_set_repeater(0);
}

// 1.5 (GitHub #75): what Baofeng's own firmware and the other makes send to a radio by its ID, and the answers owed
static void csbk_in(const uint8_t *b10) { volatile uint8_t *r = RXRAM; for (int i = 0; i < 12; i++) r[i] = i < 10 ? b10[i] : 0; deframed(INFO_DATA(3, 1)); }
#define ID3(x) (uint8_t)((x) >> 16), (uint8_t)((x) >> 8), (uint8_t)(x)
static void test_csbk(uint32_t t0)
{
	const uint32_t me = 3187654, him = 3100001, other = 3100002;
	fresh('A', 0, t0);
	dmr_set_my_id(me);
	rp_type = 0; tms_to = 0;
	sender_on();
	uint32_t s0 = dmr_ev.seq;
	// a radio check, ETSI's form (FID 0, octet 3 = 80, 4-6 the radio checked): answered, the same with octet 3 = 00
	{ uint8_t q[10] = { 0x80 | 0x24, 0x00, 0x00, 0x80, ID3(me), ID3(him) }; csbk_in(q);
	  CHECK(dmr_ev.seq == s0 + 1 && dmr_ev.kind == 'P' && dmr_ev.from == him, "ETSI check: ev %c from %u", dmr_ev.kind, dmr_ev.from);
	  CHECK(rp_type == 0x30 && rp_b[0] == 0xA4 && rp_b[1] == 0 && rp_b[3] == 0x00 && !memcmp(rp_b + 4, q + 4, 6), "ETSI answer: %02X %02X %02X", rp_b[0], rp_b[1], rp_b[3]); }
	// not while the other radio may still send: 70 ms clear first
	run_ms(30);
	CHECK(dmr_reply_poll(441000000, 0, 1) == 0 && rp_type == 0x30, "30 ms after: waits");
	run_ms(60);
	uint32_t b0 = dmr_stats.tx_bursts;
	CHECK(dmr_reply_poll(441000000, 0, 1) == 1 && dmr_transmitting() && rp_type == 0, "90 ms after: sent");
	run_ms(400);
	CHECK(dmr_stats.tx_bursts - b0 == 2 && bt[0] == 0x30 && bt[1] == 0x30 && !dmr_transmitting(), "the answer went twice as a CSBK, then the end: %u bursts, sending %d", dmr_stats.tx_bursts - b0, dmr_transmitting());
	CHECK(TXRAM[0] == 0xA4 && TXRAM[3] == 0x00 && TXRAM[6] == (uint8_t)me && TXRAM[9] == (uint8_t)him, "the CSBK in TX RAM: %02X %02X", TXRAM[0], TXRAM[3]);
	dmr_tx_cleanup();
	// Motorola's form (FID 10, octet 3 = 00 asking, 4-6 the checker, 7-9 the radio checked): answered with 80
	{ uint8_t q[10] = { 0x80 | 0x24, 0x10, 0x00, 0x00, ID3(him), ID3(me) }; csbk_in(q);
	  CHECK(dmr_ev.kind == 'P' && dmr_ev.from == him && rp_type == 0x30 && rp_b[1] == 0x10 && rp_b[3] == 0x80 && !memcmp(rp_b + 4, q + 4, 6), "Motorola check: %c %u %02X", dmr_ev.kind, dmr_ev.from, rp_b[3]); }
	// refused (DMR replies off, a receive-only channel): dropped, nothing sent
	run_ms(100);
	CHECK(dmr_reply_poll(441000000, 0, 0) == 0 && rp_type == 0 && !dmr_transmitting(), "not allowed: dropped");
	// a check for another radio, an answer for another: nothing
	s0 = dmr_ev.seq;
	{ uint8_t q[10] = { 0x80 | 0x24, 0x00, 0x00, 0x80, ID3(other), ID3(him) }; csbk_in(q); }
	{ uint8_t q[10] = { 0x80 | 0x24, 0x00, 0x00, 0x00, ID3(him), ID3(other) }; csbk_in(q); }
	CHECK(dmr_ev.seq == s0 && rp_type == 0, "others' checks: nothing (%u events)", dmr_ev.seq - s0);
	// the answer to our own check (ETSI: octet 3 = 00, 7-9 us), and Motorola's (80, 4-6 us)
	{ uint8_t q[10] = { 0x80 | 0x24, 0x00, 0x00, 0x00, ID3(him), ID3(me) }; csbk_in(q); }
	CHECK(dmr_ev.seq == s0 + 1 && dmr_ev.kind == 'Q' && dmr_ev.from == him && rp_type == 0, "our check answered (ETSI): %c %u", dmr_ev.kind, dmr_ev.from);
	{ uint8_t q[10] = { 0x80 | 0x24, 0x00, 0x00, 0x00, ID3(him), ID3(me) }; run_ms(60); csbk_in(q); }
	CHECK(dmr_ev.seq == s0 + 1, "its second copy: shown once (%u events)", dmr_ev.seq - s0);
	run_ms(1600);
	{ uint8_t q[10] = { 0x80 | 0x24, 0x10, 0x00, 0x80, ID3(me), ID3(him) }; csbk_in(q); }
	CHECK(dmr_ev.seq == s0 + 2 && dmr_ev.kind == 'Q' && dmr_ev.from == him && rp_type == 0, "our check answered (Motorola): %c %u", dmr_ev.kind, dmr_ev.from);
	// a private call asks first (UU_V_Req): Proceed (UU_Ans_Rsp, octet 3 = 20) to it, from us, its service options
	{ uint8_t q[10] = { 0x80 | 0x04, 0x00, 0x24, 0x00, ID3(me), ID3(him) }; csbk_in(q);
	  CHECK(dmr_ev.kind == 'C' && dmr_ev.from == him && rp_type == 0x30 && rp_b[0] == 0x85 && rp_b[2] == 0x24 && rp_b[3] == 0x20 && id24(rp_b + 4) == him && id24(rp_b + 7) == me, "private call: %c %02X %02X %02X", dmr_ev.kind, rp_b[0], rp_b[2], rp_b[3]); }
	// too late (2 s): dropped
	sender = 0; run_ms(2100);
	CHECK(dmr_reply_poll(441000000, 0, 1) == 0 && rp_type == 0 && !dmr_transmitting(), "2 s later: dropped");
	// a call alert to us: shown, acknowledged (Ack_Rsp, the IDs the other way); our own acknowledged: K
	sender_on();
	{ uint8_t q[10] = { 0x80 | 0x1F, 0x00, 0x00, 0x00, ID3(me), ID3(him) }; csbk_in(q);
	  CHECK(dmr_ev.kind == 'L' && dmr_ev.from == him && rp_type == 0x30 && rp_b[0] == 0xA0 && id24(rp_b + 4) == him && id24(rp_b + 7) == me, "call alert: %c %02X", dmr_ev.kind, rp_b[0]); }
	rp_type = 0;
	{ uint8_t q[10] = { 0x80 | 0x20, 0x00, 0x00, 0x00, ID3(me), ID3(him) }; csbk_in(q); }
	CHECK(dmr_ev.kind == 'K' && dmr_ev.from == him && rp_type == 0, "our alert acknowledged: %c", dmr_ev.kind);
	// no ID set: nothing at all
	dmr_set_my_id(0); s0 = dmr_ev.seq;
	{ uint8_t q[10] = { 0x80 | 0x24, 0x00, 0x00, 0x80, ID3(me), ID3(him) }; csbk_in(q); }
	CHECK(dmr_ev.seq == s0 && rp_type == 0, "no ID of our own: nothing");
	dmr_set_my_id(me);
	// a check of our own goes out as ETSI's CSBK, twice
	sender = 0; run_ms(500); b0 = dmr_stats.tx_bursts;
	CHECK(dmr_send_check(441000000, 0, him, 0) == 1, "check sent");
	run_ms(400);
	CHECK(dmr_stats.tx_bursts - b0 == 2 && TXRAM[0] == 0xA4 && TXRAM[3] == 0x80 && id24(TXRAM + 4) == him && id24(TXRAM + 7) == me, "our check: %u bursts, %02X %02X", dmr_stats.tx_bursts - b0, TXRAM[0], TXRAM[3]);
	dmr_tx_cleanup();
}
// a data packet as the chip gives it: the header, then rate 1/2 blocks (12 octets; a confirmed one's 2 first are its
// serial number and CRC-9), the CRC-32 at the end
static void packet_in(int confirmed, uint32_t dst, uint32_t src, int ns, const uint8_t *user, int n)
{
	static uint8_t pk[24 * 12]; int bl = confirmed ? 10 : 12;
	int blocks = (n + 4 + bl - 1) / bl, pad = blocks * bl - 4 - n;
	memset(pk, 0, sizeof pk); memcpy(pk, user, (size_t)n);
	uint32_t c = crc32_dmr(pk, n + pad);
	pk[n + pad] = (uint8_t)c; pk[n + pad + 1] = (uint8_t)(c >> 8); pk[n + pad + 2] = (uint8_t)(c >> 16); pk[n + pad + 3] = (uint8_t)(c >> 24);
	uint8_t h[10] = { (uint8_t)(((pad & 0x10) ? 0x10 : 0) | (confirmed ? 0x43 : 0x02)), (uint8_t)(4 << 4 | (pad & 0x0F)), ID3(dst), ID3(src), (uint8_t)(0x80 | blocks), (uint8_t)(confirmed ? (ns & 7) << 4 : 0) };
	volatile uint8_t *r = RXRAM;
	for (int i = 0; i < 12; i++) r[i] = i < 10 ? h[i] : 0;
	run_ms(60); deframed(INFO_DATA(6, 1));
	for (int k = 0; k < blocks; k++) {
		for (int i = 0; i < 12; i++) r[i] = confirmed ? (i < 2 ? 0 : pk[k * 10 + i - 2]) : pk[k * 12 + i];
		run_ms(60); deframed(INFO_DATA(7, 1));
	}
}
static int udp_text(uint8_t *ip, uint32_t dst, uint32_t src, int port, const uint8_t *data, int dn)
{
	int n = 28 + dn; memset(ip, 0, (size_t)n);
	ip[0] = 0x45; ip[2] = (uint8_t)(n >> 8); ip[3] = (uint8_t)n; ip[8] = 64; ip[9] = 17;
	ip[12] = 12; ip[13] = (uint8_t)(src >> 16); ip[14] = (uint8_t)(src >> 8); ip[15] = (uint8_t)src;
	ip[16] = 12; ip[17] = (uint8_t)(dst >> 16); ip[18] = (uint8_t)(dst >> 8); ip[19] = (uint8_t)dst;
	ip[22] = (uint8_t)(port >> 8); ip[23] = (uint8_t)port; ip[24] = (uint8_t)((n - 20) >> 8); ip[25] = (uint8_t)(n - 20);
	memcpy(ip + 28, data, (size_t)dn);
	return n;
}
// 1.6 (GitHub #75): Tools > DMR check's raw page: a text read, a packet nothing reads (8-bit text to an unknown port: kept
// whole, not shown), and the last three CSBKs (a preamble left out)
static void test_capture(uint32_t t0)
{
	const uint32_t me = 3187654, him = 3100001;
	fresh('A', 0, t0);
	dmr_set_my_id(me); rp_type = 0; tms_to = 0; dmr_nmsg = 0; memset(&dmr_cap, 0, sizeof dmr_cap);
	uint8_t ip[200], d[120]; int n, k = 0;
	for (const char *s = "Hi CAP"; *s; s++) { d[k++] = 0; d[k++] = (uint8_t)*s; }
	sender_on(); n = udp_text(ip, me, him, 5016, d, k); packet_in(1, me, him, 2, ip, n);
	CHECK(dmr_nmsg == 1 && dmr_cap.shown && !dmr_cap.crc_bad && (dmr_cap.hdr[0] & 0x0F) == 3 && (dmr_cap.hdr[1] >> 4) == 4 && dmr_cap.n >= n + 4 && dmr_cap.pkt[0] == 0x45 && dmr_cap.pkt[9] == 17,
	      "capture: a text read: DPF %d SAP %d n %u shown %d", dmr_cap.hdr[0] & 0x0F, dmr_cap.hdr[1] >> 4, dmr_cap.n, dmr_cap.shown);
	sender = 0; run_ms(300); dmr_tx_cleanup();
	k = 0; for (const char *s = "8-bit text here"; *s; s++) d[k++] = (uint8_t)*s;
	sender_on(); n = udp_text(ip, me, him, 5017, d, k); packet_in(1, me, him, 3, ip, n);
	CHECK(dmr_nmsg == 1 && !dmr_cap.shown && dmr_cap.n >= n + 4 && !memcmp(dmr_cap.pkt, ip, (size_t)n) && id24(dmr_cap.hdr + 2) == me && id24(dmr_cap.hdr + 5) == him,
	      "capture: a packet not read, kept whole: shown %d n %u", dmr_cap.shown, dmr_cap.n);
	sender = 0; run_ms(300); dmr_tx_cleanup();
	uint8_t cs[4][10] = { { 0x80 | 0x3D, 0, 0, 0, ID3(me), ID3(him) }, { 0x80 | 0x24, 0x10, 0x00, 0x00, ID3(him), ID3(me) },
			      { 0x80 | 0x1F, 0x00, 0x00, 0x00, ID3(me), ID3(him) }, { 0x80 | 0x24, 0x68, 0x00, 0x80, ID3(me), ID3(him) } };
	for (int i = 0; i < 4; i++) { csbk_in(cs[i]); run_ms(60); }
	CHECK(dmr_cap.ncsbk == 3 && !memcmp(dmr_cap.csbk[0], cs[3], 10) && !memcmp(dmr_cap.csbk[1], cs[2], 10) && !memcmp(dmr_cap.csbk[2], cs[1], 10),
	      "capture: the last three CSBKs, newest first, the preamble left out (%u)", dmr_cap.ncsbk);
	rp_type = 0; run_ms(1200); dmr_tx_cleanup(); dmr_nmsg = 0;
}
// The DMR data interop the firmware takes from RadioFoundry (core/dmr/call/dmr_lc.c, MIT): ETSI GPS Info in a voice
// call (FLCO 8) and talker alias in all four formats (FLCO 4 header, 5-7 blocks). The frames are built here from the
// ETSI TS 102 361-2 7.2.18 layouts; no real call data.
static void alias_in(const uint8_t lc[12]) { volatile uint8_t *r = RXRAM; for (int i = 0; i < 12; i++) r[i] = i < 9 ? lc[i] : 0; settle(); c7[0x390 / 4] = INFO_DATA(0, 1); c7[0x398 / 4] |= 8u | 4u; run_isr(IRQ_MODEM_SYS); }

// An alias LC set for text in one of the four formats, as an ETSI sender packs it: format 0 is 7-bit characters from
// the header's first data bit, 1 and 2 are 8-bit octets from its second, 3 is 16-bit big-endian code units
static int ta_lcs(const char *text, int fmt, int announce, uint8_t lcs[4][12])
{
	int width = fmt == 0 ? 7 : fmt == 3 ? 16 : 8, at = fmt == 0 ? 0 : 1;
	uint8_t stream[217]; int n = 0, nb = 0;
	memset(stream, 0, sizeof stream);
	for (const char *s = text; *s && n < 31; s++, n++) {
		uint32_t cp = (uint8_t)*s;
		for (int b = width - 1; b >= 0; b--) stream[at + nb++] = (uint8_t)((cp >> b) & 1);
	}
	memset(lcs, 0, 4 * 12);
	if (announce) n = announce;	// the length a sender announces (UTF-8 senders count characters, some overstate it)
	lcs[0][0] = 4; lcs[0][2] = (uint8_t)((fmt << 6) | ((n & 31) << 1) | stream[0]);
	for (int i = 0; i < 48; i++) lcs[0][3 + i / 8] |= (uint8_t)(stream[1 + i] << (7 - i % 8));
	int blocks = 0;
	for (int b = 1; 49 + 56 * (b - 1) < at + nb && b <= 3; b++) {
		lcs[b][0] = (uint8_t)(4 + b);
		for (int i = 0; i < 56; i++) lcs[b][2 + i / 8] |= (uint8_t)(stream[49 + 56 * (b - 1) + i] << (7 - i % 8));
		blocks = b;
	}
	return blocks + 1;
}

static void test_alias_gps(uint32_t t0)
{
	const uint32_t me = 3187654, him = 3100001;
	uint8_t lcs[4][12];
	static const struct { const char *text; int fmt, announce; const char *want; } cases[] = {
		{ "AB", 0, 0, "AB" }, { "AB", 1, 0, "AB" }, { "AB", 2, 0, "AB" }, { "AB", 3, 0, "AB" },
		{ "ABCDEFGHIJKLMNOP", 0, 0, "ABCDEFGHIJKLMNOP" }, { "ABCDEFGHIJKLMNOP", 1, 0, "ABCDEFGHIJKLMNOP" },
		{ "A\xC3\xA9" "B", 2, 3, "A?B" },	// UTF-8: a two-byte character is one character, announced as three
		{ "AB", 0, 10, "AB" },		// a sender that announces more characters than it sends: the zero padding ends the text
		{ "AB", 2, 9, "AB" },
	};
	for (unsigned c = 0; c < sizeof cases / sizeof cases[0]; c++) {
		fresh('A', 0, t0); dmr_set_my_id(me); sender_on();
		lc_to_rxram(9, him); deframed(INFO_DATA(1, 1));	// a voice LC header: a call from him
		int n = ta_lcs(cases[c].text, cases[c].fmt, cases[c].announce, lcs);
		for (int k = 0; k < n; k++) { alias_in(lcs[k]); run_ms(60); }
		CHECK(!strcmp(dmr_call.alias, cases[c].want), "alias format %d, %d LCs, announced %d: '%s', want '%s'", cases[c].fmt, n, cases[c].announce, dmr_call.alias, cases[c].want);
	}
	// a GPS Info (FLCO 8): 3-bit error, 25-bit longitude, 24-bit latitude, both two's complement
	fresh('A', 0, t0); dmr_set_my_id(me); sender_on();
	lc_to_rxram(9, him); deframed(INFO_DATA(1, 1));
	memset(lcs, 0, sizeof lcs);
	lcs[0][0] = 8; lcs[0][1] = 0;
	{ int32_t lon_e5 = 12000000, lat_e5 = 4500000;	// 120 deg E, 45 deg N in Galena's 1e-5 degree
	  uint32_t lonf = (uint32_t)(((int64_t)lon_e5 * 0x2000000) / 36000000LL) & 0x1FFFFFF;
	  uint32_t latf = (uint32_t)(((int64_t)lat_e5 * 0x1000000) / 18000000LL) & 0xFFFFFF;
	  lcs[0][2] = (uint8_t)((3 << 1) | (lonf >> 24)); lcs[0][3] = (uint8_t)(lonf >> 16); lcs[0][4] = (uint8_t)(lonf >> 8); lcs[0][5] = (uint8_t)lonf;
	  lcs[0][6] = (uint8_t)(latf >> 16); lcs[0][7] = (uint8_t)(latf >> 8); lcs[0][8] = (uint8_t)latf; }
	alias_in(lcs[0]); run_ms(60);
	const dmr_pos_t *ps = dmr_pos_of(him);
	// the field rounds (180e5 / 2^24 = 10.728 a step), so the position comes back within a step and a half
	CHECK(ps && abs(ps->lat_e5 - 4500000) <= 1 && abs(ps->lon_e5 - 12000000) <= 1, "GPS Info: lat %d lon %d", ps ? ps->lat_e5 : 0, ps ? ps->lon_e5 : 0);
	// a GPS Info with a zero position is no fix: nothing heard
	fresh('A', 0, t0); dmr_set_my_id(me); sender_on();
	memset(dmr_pos, 0, sizeof dmr_pos);	// fresh() does not clear the heard positions: this case is about the LC
	lc_to_rxram(9, him); deframed(INFO_DATA(1, 1));
	memset(lcs, 0, sizeof lcs); lcs[0][0] = 8; lcs[0][1] = 0;
	alias_in(lcs[0]); run_ms(60);
	// 0, 0 is the ETSI "no fix"; Galena's pos_add drops it, so the caller keeps no position.
	CHECK(dmr_pos_of(him) == 0, "a zero GPS Info is no fix");
	sender = 0; run_ms(300); dmr_tx_cleanup();
}
static void test_texts(uint32_t t0)
{
	const uint32_t me = 3187654, him = 3100001;
	fresh('A', 0, t0);
	dmr_set_my_id(me); rp_type = 0; tms_to = 0; dmr_nmsg = 0;
	sender_on();
	uint8_t ip[200], d[120]; int n, k;
	// ETSI's text (UDP 5016, UTF-16BE), confirmed: shown, and the data acknowledged (response header, class 0 type 1, N(S))
	k = 0; for (const char *s = "Hello WaveX"; *s; s++) { d[k++] = 0; d[k++] = (uint8_t)*s; }
	n = udp_text(ip, me, him, 5016, d, k);
	packet_in(1, me, him, 5, ip, n);
	CHECK(dmr_nmsg == 1 && !strcmp(dmr_msgs[0].text, "Hello WaveX") && dmr_msgs[0].src == him, "ETSI text: %d '%s'", dmr_nmsg, dmr_nmsg ? dmr_msgs[0].text : "");
	CHECK(rp_type == 0x60 && rp_b[0] == 0x01 && (rp_b[1] >> 4) == 4 && id24(rp_b + 2) == him && id24(rp_b + 5) == me && rp_b[9] == (1 << 3 | 5), "the ACK owed: %02X %02X %02X", rp_b[0], rp_b[1], rp_b[9]);
	// the same packet again (our ACK was missed): acknowledged again, not shown twice
	rp_type = 0;
	packet_in(1, me, him, 5, ip, n);
	CHECK(dmr_nmsg == 1 && rp_type == 0x60, "sent again: %d shown, ACK %02X", dmr_nmsg, rp_type);
	sender = 0; run_ms(100); uint32_t b0 = dmr_stats.tx_bursts;
	CHECK(dmr_reply_poll(441000000, 0, 1) == 1, "the ACK goes");
	run_ms(300);
	CHECK(dmr_stats.tx_bursts - b0 == 1 && bt[0] == 0x60 && !dmr_transmitting() && TXRAM[0] == 0x01 && TXRAM[9] == (1 << 3 | 5), "one response header: %u", dmr_stats.tx_bursts - b0);
	dmr_tx_cleanup();
	// Motorola's TMS (UDP 4007): length, header E0 (an ACK asked for), no address, sequence 8A 04, then UTF-16LE with CR LF
	sender_on();
	k = 0; d[k++] = 0; d[k++] = 0; d[k++] = 0xE0; d[k++] = 0x00; d[k++] = 0x8A; d[k++] = 0x04;
	for (const char *s = "\r\nMoto 73"; *s; s++) { d[k++] = (uint8_t)*s; d[k++] = 0; }
	d[1] = (uint8_t)(k - 2);
	n = udp_text(ip, me, him, 4007, d, k);
	packet_in(0, me, him, 0, ip, n);
	CHECK(dmr_nmsg == 2 && !strcmp(dmr_msgs[1].text, "Moto 73"), "TMS text: '%s'", dmr_nmsg > 1 ? dmr_msgs[1].text : "");
	CHECK(tms_to == him && tms_seq == 10 && tms_hi == 0 && rp_type == 0, "the TMS ACK owed: to %u seq %u", tms_to, tms_seq);
	sender = 0; run_ms(100);
	CHECK(dmr_reply_poll(441000000, 0, 1) == 1 && tms_to == 0, "the TMS ACK goes");
	{ int ok = 0; for (int b = 0; b < nb; b++) if (bt[b] == 0x70 && bd[b][0] == 0x45) { const uint8_t *a = bd[b + 2]; ok = (bd[b + 1][10] << 8 | bd[b + 1][11]) == 4007 && a[4] == 0x00 && a[5] == 0x03 && a[6] == 0xBF && a[7] == 0x00 && a[8] == 0x0A; break; }
	  CHECK(ok, "the TMS ACK: 00 03 BF 00 0A to UDP 4007"); }
	run_ms(800); dmr_tx_cleanup();
	// 1.5.1 (EA7JRS's PR #103, closed: 1.5 reads TMS its own way): a TMS text with an address before the sequence and
	// encoding octets (BrandMeister's SMS service, MOTOTRBO), no ACK asked (A0): the text is still read whole
	{
		static const uint8_t addr[2][4] = { { '3', '1', '0', '0' }, { 0x00, 0x2F, 0xD7, 0x41 } };
		int nsave = dmr_nmsg;		// (the checks after these count from here)
		for (int a = 0; a < 2; a++) {
			int m0 = dmr_nmsg;
			sender_on();
			k = 0; d[k++] = 0; d[k++] = 0; d[k++] = 0xA0; d[k++] = 4; for (int i = 0; i < 4; i++) d[k++] = addr[a][i];
			d[k++] = (uint8_t)(0x80 | (11 + a)); d[k++] = 0x04;
			for (const char *s = "Hello BM"; *s; s++) { d[k++] = (uint8_t)*s; d[k++] = 0; }
			d[1] = (uint8_t)(k - 2);
			n = udp_text(ip, me, him + 1 + (uint32_t)a, 4007, d, k);
			packet_in(0, me, him + 1 + (uint32_t)a, 0, ip, n);
			CHECK(dmr_nmsg == m0 + 1 && !strcmp(dmr_msgs[dmr_nmsg - 1].text, "Hello BM") && tms_to == 0, "TMS with an address (%s): '%s'", a ? "binary" : "ASCII", dmr_nmsg > m0 ? dmr_msgs[dmr_nmsg - 1].text : "");
			sender = 0; run_ms(300); dmr_tx_cleanup();
		}
		dmr_nmsg = nsave;
	}
	// a text with a header of its own before the UTF-16LE (Hytera's, Baofeng's) on 5016: the text where it is
	sender_on();
	k = 0; d[k++] = 0x09; d[k++] = 0x00; d[k++] = 0xA1; d[k++] = 0x00; d[k++] = 0x1C; d[k++] = 0x00; d[k++] = 0x00; d[k++] = 0x01; d[k++] = 0x0A; d[k++] = 0x2F; d[k++] = 0xB0; d[k++] = 0xC6; d[k++] = 0x00; d[k++] = 0x0A; d[k++] = 0x2F; d[k++] = 0xB0; d[k++] = 0xC5;
	for (const char *s = "Net at 8"; *s; s++) { d[k++] = (uint8_t)*s; d[k++] = 0; }
	d[k++] = 0x5A; d[k++] = 0x03;
	n = udp_text(ip, me, him, 5016, d, k);
	packet_in(0, me, him, 0, ip, n);
	CHECK(dmr_nmsg == 3 && !strcmp(dmr_msgs[2].text, "Net at 8"), "a header then UTF-16LE: '%s'", dmr_nmsg > 2 ? dmr_msgs[2].text : "");
	// Baofeng's own and Anytone's "DMR standard": UTF-16LE on 5016, nothing before it
	sender_on();
	k = 0; for (const char *s = "Hello from stock"; *s; s++) { d[k++] = (uint8_t)*s; d[k++] = 0; }
	n = udp_text(ip, me, him, 5016, d, k);
	packet_in(0, me, him, 0, ip, n);
	CHECK(dmr_nmsg == 4 && !strcmp(dmr_msgs[3].text, "Hello from stock"), "DMR standard (UTF-16LE) read: '%s'", dmr_nmsg > 3 ? dmr_msgs[3].text : "");
	// ours: Standard (the setting's first value) little-endian, ETSI big-endian, WaveX's own "#WX..." big-endian always
	sender = 0; run_ms(500);
	dmr_text_format(0);
	CHECK(dmr_send_text(441000000, 0, him, 0, me, "Hi") == 1, "Standard text sent");
	{ int ok = 0; for (int b = 0; b < nb; b++) if (bt[b] == 0x70 && bd[b][0] == 0x45) { const uint8_t *a = bd[b + 2];
		ok = (bd[b + 1][10] << 8 | bd[b + 1][11]) == 5016 && a[4] == 'H' && a[5] == 0 && a[6] == 'i' && a[7] == 0; break; }
	  CHECK(ok, "Standard: 'H' 00 'i' 00 on UDP 5016"); }
	run_ms(1200); dmr_tx_cleanup();
	dmr_text_format(1);
	CHECK(dmr_send_text(441000000, 0, him, 0, me, "Hi") == 1, "ETSI text sent");
	{ int ok = 0; for (int b = 0; b < nb; b++) if (bt[b] == 0x70 && bd[b][0] == 0x45) { const uint8_t *a = bd[b + 2];
		ok = (bd[b + 1][10] << 8 | bd[b + 1][11]) == 5016 && a[4] == 0 && a[5] == 'H' && a[6] == 0 && a[7] == 'i'; break; }
	  CHECK(ok, "ETSI: 00 'H' 00 'i' on UDP 5016"); }
	run_ms(1200); dmr_tx_cleanup();
	dmr_text_format(2);
	CHECK(dmr_send_text(441000000, 0, him, 0, me, "#WXH CH|1|1|0|0|1") == 1, "a shared channel sent");
	{ int ok = 0; for (int b = 0; b < nb; b++) if (bt[b] == 0x70 && bd[b][0] == 0x45) { const uint8_t *a = bd[b + 2];
		ok = (bd[b + 1][10] << 8 | bd[b + 1][11]) == 5016 && a[4] == 0 && a[5] == '#' && a[6] == 0 && a[7] == 'W'; break; }
	  CHECK(ok, "WaveX's own text: ETSI on 5016 whatever the setting (WaveX 1.4 reads it)"); }
	run_ms(1500); dmr_tx_cleanup();
	// our own as TMS (Settings > Text format: Motorola): 4007, A0, no address, sequence, then UTF-16LE
	sender = 0; run_ms(500);
	dmr_text_format(2);
	CHECK(dmr_send_text(441000000, 0, him, 0, me, "Hi") == 1, "TMS text sent");
	{ int ok = 0; for (int b = 0; b < nb; b++) if (bt[b] == 0x70 && bd[b][0] == 0x45) { const uint8_t *a = bd[b + 2];
		ok = (bd[b + 1][10] << 8 | bd[b + 1][11]) == 4007 && a[4] == 0x00 && a[5] == 8 && a[6] == 0xA0 && a[7] == 0x00 && (a[8] & 0x80) && a[9] == 0x04 && a[10] == 'H' && a[11] == 0 && bd[b + 3][0] == 'i' && bd[b + 3][1] == 0; break; }
	  CHECK(ok, "TMS layout: 00 08 A0 00 8s 04 'H' 00 'i' 00"); }
	run_ms(1200); dmr_tx_cleanup();
	dmr_text_format(0);
	test_capture(t0);
}

int main(void)
{
	// the buffers the driver reaches by address: TX / RX RAM and the voice RAM (0x16000000), the mic's samples (0x18000000)
	if (mmap((void *)0x16000000u, 0x2000, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0) != (void *)0x16000000u ||
	    mmap((void *)0x18000000u, 0x2000, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0) != (void *)0x18000000u) { printf("no memory at the modem's addresses\n"); return 2; }
	// a missing write makes the chain at the restart's order pass -1 into the next search, so the search must not
	// start before the log: this run is built with -fsanitize=address, which reports the read of wlog[-1]
	wn = 0;
	CHECK(wfind(-1, 0x100, 0x80) == -1, "wfind from -1 finds nothing in an empty log");
	static const uint32_t starts[] = { 1000, 0xFFFFFFFFu - 300u * TICK_MS, 0xFFFFFFFFu - 2500u * TICK_MS, 0x7FFFFFFFu - 400u * TICK_MS };	// (the 51 s count wraps inside the test)
	test_start();
	for (unsigned i = 0; i < sizeof starts / sizeof starts[0]; i++) {
		for (int s = 0; s < 2; s++) { test_tx_refused("AB"[s], starts[i]); test_tx("AB"[s], starts[i]); test_stall("AB"[s], starts[i]); test_rx("AB"[s], starts[i]); }
		test_stuck(starts[i]); test_repeater(starts[i]); test_csbk(starts[i]); test_alias_gps(starts[i]); test_texts(starts[i]);
	}
	if (fails) { printf("dmr_host: %d of %d checks FAILED\n", fails, checks); return 1; }
	printf("dmr_host: %d checks passed (start-up words on both RF sections, a direct over, a key-up without slot ticks, receive and its restarts, a lost request, the repeater path left alone, the standard CSBKs answered, texts in three formats; with the clock wrapping)\n", checks);
	return 0;
}
