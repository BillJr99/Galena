// SPDX-License-Identifier: GPL-3.0-or-later
// Host test for the real tx_policy_ok() and rf_tx_why() in src/rf.c.
//
// The test includes src/rf.c, so it calls the firmware functions themselves; no
// rule is copied here. The expected values come from the source comments and the
// law they cite: the FCC grant / EU type examination range 136-174 and 400-470
// MHz (src/rf.c tx_hw_ok), the Cospas-Sarsat 406.0-406.1 MHz band (ITU RR
// 5.266/5.267), the personal radio channels 462.550-462.725 and 467.550-467.725
// MHz (owner decision), the AIS channels 161.975 and 162.025 MHz (src/ais.h),
// and the Galena install bands 144-148 and 420-450 MHz (src/rf.h). The marine
// reason is the source's own 156.0-162.025 MHz line.
//
//   gcc -O1 -w -Isrc -o build/tx_policy_test tests/tx_policy_test.c
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <sys/mman.h>
#include <unistd.h>

// ---- the hardware and the rest of the firmware, stubbed ----
uint32_t millis(void) { return 0; }
void delay_us(uint32_t us) { (void)us; }
void delay_ms(uint32_t ms) { (void)ms; }
uint32_t irq_off(void) { return 0; }
void irq_restore(uint32_t psr) { (void)psr; }
void c7_mod_bias(uint8_t c, uint16_t m) { (void)c; (void)m; }
void c7_tx_tone(int t, uint16_t v) { (void)t; (void)v; }
void c7_fm_tx(int wide) { (void)wide; }
void c7_fm_idle(void) {}
void c7_ctcss_tail(uint8_t t) { (void)t; }
int c7_ctcss_tail_run(int on) { (void)on; return 0; }
void c7_fm_rx(int wide) { (void)wide; }
void c7_play(int on) { (void)on; }
void c7_wide_close(void) {}
int cal_valid(void) { return 1; }
uint8_t cal_sub_level(int dcs) { (void)dcs; return 0; }
uint8_t cal_tx_center(void) { return 128; }
uint16_t cal_modcal(uint32_t hz) { (void)hz; return 0; }
uint16_t cal_drive(uint32_t hz, int level) { (void)hz; (void)level; return 0; }
uint8_t cal_reg40(uint32_t hz) { (void)hz; return 0; }
void radio_duty_add(uint32_t ms) { (void)ms; }
int radio_tx_listen_only(void) { return 0; }
int settings_pc_write;		// rf.c: the PC session's write flag (no session here)

#include "../src/rf.c"

// The installer finds "WXTXPOL" in the image and writes the byte after it. The
// struct is const in this test's image, so make its page writable and write the
// same byte, exactly as the installer would before a flash.
static void policy_mode(int m)
{
	long pg = sysconf(_SC_PAGESIZE);
	uintptr_t page = (uintptr_t)&txpol & ~((uintptr_t)pg - 1);
	if (mprotect((void *)page, (size_t)pg, PROT_READ | PROT_WRITE) != 0) { perror("mprotect"); _exit(2); }
	*(volatile uint8_t *)((char *)&txpol + 8) = (uint8_t)m;
}

static int fails, oks;
static const char *SYNTH = "TX synthesizer did not lock\nTry again (Radio check counts it)";
static const char *NOTBAND = "Not in this install's TX bands\nTX: 2 m and 70 cm";
static const char *NOLOW = "No transmitter below 136 MHz\nTX: 136-174, 400-470 MHz";
static const char *NOFREQ = "No transmitter on this frequency\nTX: 136-174, 400-470 MHz";
static const char *DISTRESS = "406.0-406.1 MHz: distress\nbeacons, never transmitted";
static const char *MARINE = "Marine VHF: receive only\nTX: 2 m and 70 cm";
static const char *LISTEN = "Listen-only install\n(chosen in the installer)";
static const char *AIS = "AIS channel: never transmitted";
static const char *TETRA = "TETRA receive only";
static const char *PCWRITE = "Settings are being written\nWait for the PC session";
static const char *CHIP = "Radio chip not locked";

static void check(uint32_t hz, int digital, int want_ok, const char *want_why)
{
	int ok = tx_policy_ok(hz, digital);
	const char *why = rf_tx_why(hz, digital);
	if (ok != want_ok || strcmp(why, want_why)) {
		fails++;
		printf("FAIL %u digital=%d: ok=%d want %d; why=\"%s\" want \"%s\"\n",
		       hz, digital, ok, want_ok, why, want_why);
	} else {
		oks++;
	}
}

// The verdict and the words must agree: a refusal never reports the synthesizer
// line, and the synthesizer line only appears when the policy allows.
static uint32_t sweep(uint32_t lo, uint32_t hi, uint32_t step)
{
	uint32_t bad = 0;
	for (uint32_t hz = lo; hz <= hi; hz += step) {
		int ok = tx_policy_ok(hz, 0);
		const char *why = rf_tx_why(hz, 0);
		if (ok == 0 && !strcmp(why, SYNTH)) { bad++; if (bad < 4) printf("FAIL sweep %u: refused but synthesizer line\n", hz); }
		if (ok == 1 && strcmp(why, SYNTH) && strcmp(why, CHIP)) { bad++; if (bad < 4) printf("FAIL sweep %u: allowed but policy words \"%s\"\n", hz, why); }
	}
	return bad;
}

int main(void)
{
	section = 'A';			// the chip locked, the normal case
	dvmem_owner = DV_NONE;
	settings_pc_write = 0;

	// ---- mode 0: the Galena install bands, 144-148 and 420-450 ----
	policy_mode(0);
	check(143999999, 0, 0, NOTBAND);
	check(144000000, 0, 1, SYNTH);
	check(148000000, 0, 1, SYNTH);
	check(148000001, 0, 0, NOTBAND);
	check(419999999, 0, 0, NOTBAND);
	check(420000000, 0, 1, SYNTH);
	check(450000000, 0, 1, SYNTH);
	check(450000001, 0, 0, NOTBAND);
	// the digital flag is not used by either function
	check(146520000, 1, 1, SYNTH);

	// ---- mode 2: the radio's full factory range, 136-174 and 400-470 ----
	policy_mode(2);
	check(135999999, 0, 0, NOLOW);
	check(136000000, 0, 1, SYNTH);
	check(174000000, 0, 1, SYNTH);
	check(174000001, 0, 0, NOFREQ);
	check(399999999, 0, 0, NOFREQ);
	check(400000000, 0, 1, SYNTH);
	check(470000000, 0, 1, SYNTH);
	check(470000001, 0, 0, NOFREQ);

	// ---- the 406.0-406.1 MHz distress band, inside the hardware range ----
	check(405999999, 0, 1, SYNTH);
	check(406000000, 0, 0, DISTRESS);
	check(406100000, 0, 0, DISTRESS);
	check(406100001, 0, 1, SYNTH);

	// ---- the personal radio channels, refused in any mode ----
	check(462549999, 0, 1, SYNTH);
	check(462550000, 0, 0, NOTBAND);
	check(462725000, 0, 0, NOTBAND);
	check(462725001, 0, 1, SYNTH);
	check(467549999, 0, 1, SYNTH);
	check(467550000, 0, 0, NOTBAND);
	check(467725000, 0, 0, NOTBAND);
	check(467725001, 0, 1, SYNTH);

	// ---- the AIS channels, refused by the occupied width either side ----
	check(161962500, 0, 1, SYNTH);		// just below the AIS A touch (strict >)
	check(161962501, 0, 0, AIS);
	check(161975000, 0, 0, AIS);		// AIS channel A
	check(161987499, 0, 0, AIS);
	check(161987500, 0, 1, SYNTH);
	check(162012500, 0, 1, SYNTH);
	check(162012501, 0, 0, AIS);
	check(162025000, 0, 0, AIS);		// AIS channel B
	check(162037499, 0, 0, AIS);
	check(162037500, 0, 1, SYNTH);

	// ---- a marine channel (mode 0: outside 2 m and 70 cm) ----
	policy_mode(0);
	check(155999999, 0, 0, NOTBAND);
	check(156000000, 0, 0, MARINE);
	check(156800000, 0, 0, MARINE);		// channel 16
	check(161000000, 0, 0, MARINE);
	// the marine upper edge is masked by the AIS B touch: AIS is checked first
	check(162025000, 0, 0, AIS);

	// ---- the listen-only install: nothing transmits ----
	policy_mode(1);
	check(146520000, 0, 0, LISTEN);
	check(433000000, 0, 0, LISTEN);
	check(100000000, 0, 0, NOLOW);		// the hardware still speaks first

	// ---- the owners ----
	policy_mode(0);
	dvmem_owner = DV_TETRA;
	check(146520000, 0, 0, TETRA);
	dvmem_owner = DV_AIS;
	check(161975000, 0, 0, AIS);		// the AIS channel is still refused
	check(146520000, 0, 1, SYNTH);		// the AIS owner is not a policy barrier
	dvmem_owner = DV_NONE;

	// ---- the PC session writing the live settings ----
	settings_pc_write = 1;
	check(146520000, 0, 0, PCWRITE);
	settings_pc_write = 0;

	// ---- the chip not locked: the words are about the chip, not the policy ----
	section = '-';
	check(146520000, 0, 1, CHIP);		// the policy still allows it
	check(161975000, 0, 0, AIS);		// the AIS channel is refused first
	section = 'A';

	// ---- sweep the whole range in 500 Hz steps, in every install mode ----
	policy_mode(0);
	uint32_t bad = sweep(100000000u, 500000000u, 500u);
	policy_mode(2);
	bad += sweep(100000000u, 500000000u, 500u);
	policy_mode(1);
	bad += sweep(100000000u, 500000000u, 500u);
	fails += (int)bad;

	printf("tx policy: %d checks passed, %d failed\n", oks, fails);
	return fails != 0;
}
