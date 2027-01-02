// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: physical-layer transmit on the HR_C7000. The chip timing facts are RadioFoundry's bench measurements
// (docs/spec/modem-hrc7000.md 2.10, 10.2, 10.3):
//  - A slot boundary is the first of the PHY_RDY, TX timeslot or RX timeslot interrupts in a slot (another within half
//    a slot is the same one). The slot set up at a boundary goes on air about 5 ms later.
//  - Only the TX RAM half the next slot reads is written, alternating (writing both corrupted the end of the slot).
//  - A half's last byte is written at the following boundary: the chip reads it after the boundary that rewrites
//    the half, so written with the rest it went out two slots later.
//  - The first RF TX interrupt keys the RF and the PA, once, held to the end; then two more idle slots before the
//    first chunk, while the RF chain comes up.
//  - After the last chunk one idle slot, then at the next boundary: PA off, the chip back to FM.
#include "phy.h"
extern int radio_tx_listen_only(void);
#include "hw.h"
#include "board.h"
#include "rf.h"
#include "cal.h"
#include "c7000.h"
#include "mini.h"

#define C7(o)	REG(0x11000000u + (o))
#define TXRAM	((volatile uint8_t *)0x16000000u)
#define MIC	((volatile int16_t *)0x18000000u)
#define LEAD	2

phy_stats_t phy_stats;
enum { P_OFF, P_START, P_RUN, P_LAST, P_TAIL };
static volatile int st;
static int half, lead, last_due;
static volatile int pa, tick_any;
static uint8_t idle_b, last_byte, last_half;
static volatile uint32_t t_tick, t_begin;
static phy_source_t source;
static phy_mic_t mic;

static void fill(const uint8_t *c)		// the half the next slot reads; its last byte waits for the next boundary
{
	volatile uint8_t *ram = TXRAM + (half ? 0x24 : 0);
	for (int i = 0; i < 35; i++) ram[i] = c ? c[i] : idle_b;
	last_byte = c ? c[35] : idle_b; last_half = (uint8_t)half; last_due = 1;
	half ^= 1;
	C7(0x408) = 0x80;				// send in the coming slot
	phy_stats.slots++;
}

static void stop_now(void)
{
	C7(0x408) = 0;
	if (pa) { rf_dmr_key(0); pa = 0; }
	c7_phy_end();
	st = P_OFF;
}

static void boundary(void)
{
	uint32_t t = board_ticks();
	if (tick_any && t - t_tick < 15u * TICK_MS) return;	// the same slot's second interrupt
	tick_any = 1; t_tick = t;
	if (last_due) { (TXRAM + (last_half ? 0x24 : 0))[35] = last_byte; last_due = 0; }
	if (st == P_START && !pa) pa = rf_dmr_key(1);	// keyed late if the first try had no lock
	if (st == P_START && (!pa || lead > 0)) {	// not modulating yet: idle (the source waits)
		if (pa) lead--;
		fill(0);
		return;
	}
	if (st == P_TAIL) { stop_now(); return; }
	if (st == P_LAST) { fill(0); st = P_TAIL; return; }
	static uint8_t chunk[36];
	int r = source(chunk);
	if (r) {
		fill(chunk);
		phy_stats.chunks++;
		st = r == 2 ? P_LAST : P_RUN;
	} else {
		fill(0);
		if (st == P_RUN) phy_stats.underruns++;
	}
}

static void sys_isr(void)
{
	uint32_t seen = 0;
	for (int n = 0; n < 4; n++) {
		uint32_t l = C7(0x398);
		if (!l) break;
		C7(0x3A0) = l;
		uint32_t fresh = l & ~seen; seen |= l;
		if ((fresh & (1u << 12)) && st != P_OFF) boundary();
	}
}
static void ts_isr(void) { C7(0x3B0) = 3; if (st != P_OFF) boundary(); }
static void rftx_isr(void)
{
	C7(0x3B0) = 4;
	if (st != P_OFF && !pa) pa = rf_dmr_key(1);	// no lock: the PA stays off and the next slot tries again
}
static void pcm_isr(void)
{
	C7(0x3B0) = 0x10;
	if (st == P_OFF || !mic) return;
	static int16_t b[80];
	int pk = c7_mic_pk;				// 1.5 (#76): the mic meter on digital transmit
	for (int i = 0; i < 80; i++) { int v = MIC[i]; b[i] = (int16_t)v; if (v < 0) v = -v; if (v > pk) pk = v; }
	c7_mic_pk = (uint16_t)(pk > 65535 ? 65535 : pk);
	mic(b, 80);
}

static int data_next;	// the next transmission is a short data burst (WaveX text): allowed where FM is
void phy_data_burst(void) { data_next = 1; }
int phy_tx_begin(uint32_t tx_hz, int power, uint16_t dev_hz, uint8_t idle, phy_source_t src, phy_mic_t m)
{
	if (radio_tx_listen_only()) return 0;	// F1: last barrier for every physical-layer transmit
	int data = data_next;
	data_next = 0;				// for this call only, also when it is refused
	if (st != P_OFF) return 0;
	if (rf.section == '-') return 0;
	if (!tx_policy_ok(tx_hz, !data)) return 0;
	source = src; mic = m; idle_b = idle;
	memset(&phy_stats, 0, sizeof phy_stats);
	uint32_t p = irq_off();
	irq_set(IRQ_MODEM_SYS, sys_isr); irq_set(IRQ_MODEM_TSTX, ts_isr); irq_set(IRQ_MODEM_TSRX, ts_isr);
	irq_set(IRQ_MODEM_RFTX, rftx_isr); irq_set(IRQ_PCM_WR, pcm_isr);
	rf_dmr_tx_setup(tx_hz, power);
	half = 0; last_due = 0; lead = LEAD; pa = 0; tick_any = 0;
	c7_phy_begin(cal_tx_center(), cal_modcal(tx_hz), dev_hz, idle);
	C7(0x3A0) = C7(0x398); C7(0x3B0) = 0x1F;
	t_begin = board_ticks();
	st = P_START;
	irq_restore(p);
	irq_enable(IRQ_MODEM_SYS, 1); irq_enable(IRQ_MODEM_TSTX, 1); irq_enable(IRQ_MODEM_TSRX, 1);
	irq_enable(IRQ_MODEM_RFTX, 1); irq_enable(IRQ_PCM_WR, 1);
	irq_on();
	return 1;
}

static void irqs_off(void)
{
	irq_enable(IRQ_MODEM_SYS, 0); irq_enable(IRQ_MODEM_TSTX, 0); irq_enable(IRQ_MODEM_TSRX, 0);
	irq_enable(IRQ_MODEM_RFTX, 0); irq_enable(IRQ_PCM_WR, 0);
}

void phy_poll(void)
{
	if (st == P_OFF) return;
	// test4: the time and the slot interrupt's stamps read together, with interrupts off. Read one after the other, a
	// slot interrupt in between left its stamp later than "now": the difference wrapped to a huge number and the
	// watchdog stopped a transmission that was running fine ("Transmit stopped (no slots)")
	uint32_t p = irq_off();
	uint32_t now = board_ticks(), tt = t_tick, tb = t_begin;
	int any = tick_any, keyed = pa;
	irq_restore(p);
	// the watchdog: no slot for 200 ms, or no RF TX interrupt 200 ms after the start
	if ((any && now - tt > 200u * TICK_MS) || (!any && now - tb > 200u * TICK_MS) ||
	    (!keyed && now - tb > 200u * TICK_MS)) {
		p = irq_off();
		if (st != P_OFF) { phy_stats.stalls++; stop_now(); }
		irq_restore(p);
	}
	if (st == P_OFF) irqs_off();
}
int phy_busy(void)
{
	if (st == P_OFF) { irqs_off(); return 0; }
	return 1;
}
void phy_abort(void)
{
	uint32_t p = irq_off();
	if (st != P_OFF) stop_now();
	irq_restore(p);
	irqs_off();
}
