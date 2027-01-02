// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 William Mongan
// Host test for src/phy.c: a text burst that is refused must not leave its permission to the next transmission.
// Both calls are refused before the modem is touched, so no register is read or written.
#include "../src/phy.c"
#include <stdio.h>
int radio_tx_listen_only(void) { return 0; }	// F1: no trunking state in this host test
rf_status_t rf;
static int asked, digital;
int tx_policy_ok(uint32_t hz, int d) { (void)hz; asked++; digital = d; return 0; }
uint32_t irq_off(void) { return 0; }
void irq_restore(uint32_t p) { (void)p; }
void irq_set(int n, void (*f)(void)) { (void)n; (void)f; }
void irq_enable(int n, int on) { (void)n; (void)on; }
void irq_on(void) {}
uint32_t board_ticks(void) { return 0; }
uint32_t millis(void) { return 0; }
void delay_us(uint32_t us) { (void)us; }
void delay_ms(uint32_t ms) { (void)ms; }
int rf_dmr_key(int on) { (void)on; return 0; }
void rf_dmr_tx_setup(uint32_t hz, int p) { (void)hz; (void)p; }
uint8_t cal_tx_center(void) { return 0; }
uint16_t cal_modcal(uint32_t hz) { (void)hz; return 0; }
void c7_phy_begin(uint8_t a, uint16_t b, uint16_t c, uint8_t e) { (void)a; (void)b; (void)c; (void)e; }
void c7_phy_end(void) {}
volatile uint16_t c7_mic_pk;
int main(void)
{
	rf.section = '-'; phy_data_burst();
	int r1 = phy_tx_begin(146520000u, 0, 1050, 0, 0, 0);	// the radio chip is not there: refused
	rf.section = 'A';
	int r2 = phy_tx_begin(146520000u, 0, 1800, 0, 0, 0);	// a voice transmission asks for the digital voice rules
	int ok = !r1 && !r2 && asked == 1 && digital == 1;
	printf("%s a refused text burst leaves no permission behind (digital %d)\n", ok ? "ok  " : "FAIL", digital);
	return !ok;
}
