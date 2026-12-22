// Copyright (C) 2026 Manuel - EA7JRS
// SPDX-License-Identifier: GPL-3.0-or-later
// The CAT (src/cat.inc) as hamlib's TS-2000 driver and the APRS LoRa+ Rotor box (Kenwood) drive it for a satellite pass:
// VFO A down, VFO B up, split, CTCSS, mode, Doppler steps, and the status lines they read back
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "ui.h"
#include "radio.h"
radio_view_t rv;
static char out[4096]; static int outn;
void port_write(const uint8_t *p, int n) { memcpy(out + outn, p, (size_t)n); outn += n; out[outn] = 0; }
static uint32_t tun_rx, tun_tx; static int tunes, mode_now, ptt, refresh;
static uint16_t tone_tx, tone_rx;
void radio_cat_tune(uint32_t rx, uint32_t tx) { tun_rx = rx; tun_tx = tx; tunes++; rv.hz = rx; rv.tx_hz = tx; }
void radio_set_tone(uint16_t t) { tone_tx = t; }
void radio_set_rtone(uint16_t t) { tone_rx = t; }
int radio_ptt(int d) { if (d && rv.tx_hz > 146000000 && rv.tx_hz < 430000000) return 0; ptt = d; rv.tx = (uint8_t)d; return 1; }
void ui_refresh(void) { refresh++; }
int ui_cat_mode(int v) { mode_now = v; rv.mode = v == 9 ? 9 : 0; rv.am = v == 10; return 1; }
uint32_t rf_rx_max(void) { return 740000000u; }
#include "cat.inc"
static int fails, checks;
static void send(const char *s) { outn = 0; out[0] = 0; for (; *s; s++) cat_byte(*s); }
static void is(const char *what, const char *got, const char *want) { checks++; if (strcmp(got, want)) { fails++; printf("FAIL %s: got \"%s\" want \"%s\"\n", what, got, want); } }
static void ok(const char *what, int c) { checks++; if (!c) { fails++; printf("FAIL %s\n", what); } }
int main(void)
{
	rv.hz = rv.tx_hz = 145500000; rv.level = 6; rv.sq = 3;
	send("ID;"); is("ID", out, "ID019;");
	send("FA;"); is("FA read", out, "FA00145500000;");
	send("IF;"); ok("IF is 38 characters", strlen(out) == 38); is("IF", out, "IF00145500000""0000+0000000000""0""4""0""0""0""0""13""0;");
	// the rotor box: a FM satellite pass (SO-50: down 436.795, up 145.850 + 67.0 Hz)
	send("FA00436795000;FB00145850000;FR0;FT1;");
	ok("split: receive A, transmit B", tun_rx == 436795000 && tun_tx == 145850000);
	send("FR;FT;"); is("FR FT", out, "FR0;FT1;");
	send("FB;"); is("FB is the uplink", out, "FB00145850000;");
	send("TN01;TO1;"); ok("CTCSS 67.0 Hz on", tone_tx == 670);
	send("TN;TO;"); is("TN TO", out, "TN01;TO1;");
	send("MD4;MD;"); is("MD", out, "MD4;"); ok("MD4 = FM", mode_now == 0);
	send("IF;"); ok("IF split, tone", strlen(out) == 38 && out[32] == '1' && out[33] == '1' && !memcmp(out + 34, "01", 2));
	// Doppler steps: only what changes retunes
	int t0 = tunes; send("FA00436795000;"); ok("same frequency: no retune", tunes == t0);
	send("FA00436794000;FB00145851000;"); ok("Doppler steps", tun_rx == 436794000 && tun_tx == 145851000 && tunes == t0 + 2);
	send("SM0;"); is("SM0", out, "SM00015;");
	send("TX;"); ok("PTT up on the uplink", ptt == 1 && out[0] == 0); send("RX;"); ok("PTT down", ptt == 0);
	// back to simplex, tone off
	send("FT0;TO0;"); ok("simplex", tun_tx == tun_rx && tone_tx == 0);
	send("OS;OF;"); is("no offset", out, "OS0;OF000000000;");
	// SSB (linear transponder), no LSB
	send("MD2;"); ok("MD2 = SSB", mode_now == 9); send("MD;"); is("MD2", out, "MD2;");
	send("MD1;"); is("no LSB", out, "?;");
	send("MD5;"); ok("MD5 = AM", mode_now == 10); send("MD4;");
	send("CN08;CT1;"); ok("tone squelch 85.4 Hz", tone_rx == 854); send("IF;"); ok("IF CTCSS", out[33] == '2' && !memcmp(out + 34, "08", 2)); send("CT0;");
	// a repeater: VFO A on 145.600, transmitting on B 145.000
	send("FA00145600000;FB00145000000;FT1;OS;OF;"); is("shift -", out, "OS0;OF000600000;");
	send("FT0;");
	// out of range, nonsense, lower case, the radio tuned by hand meanwhile
	t0 = tunes; send("FA00001000000;"); ok("10 kHz refused", tunes == t0);
	send("XX;"); is("unknown", out, "?;");
	send("fa;"); is("lower case", out, "FA00145600000;");
	rv.hz = rv.tx_hz = 433500000; send("FA;"); is("tuned by hand", out, "FA00433500000;");
	send("FB00300000000;FT1;TX;"); is("PTT refused outside the band", out, "?;");
	send("DA;PS;AI;"); is("data, power, AI", out, "DA0;PS1;AI0;");
	// what rigctld (net.c) calls: hamlib's set_split_vfo / set_split_freq / set_ctcss_tone / set_mode
	send("FT0;FR0;"); cat_split(0); cat_set_hz(0, 437800000); cat_split(1); cat_set_hz(2, 145990000);
	ok("rigctld split", tun_rx == 437800000 && tun_tx == 145990000 && cat_split(-1) == 1 && cat_get(2) == 145990000);
	cat_tone(0, 1, 885); ok("rigctld C 885", tone_tx == 885 && cat_tone(0, -1, 0) == 885);
	send("TN;"); is("TN of 88.5 Hz", out, "TN09;");
	cat_tone(0, 1, 0); ok("rigctld tone off", tone_tx == 0); cat_tone(0, 1, 1); ok("U TONE 1: the tone set before", tone_tx == 885);
	ok("rigctld M USB", cat_md(2) && mode_now == 9 && cat_md(-1) == 2); ok("rigctld M LSB refused", !cat_md(1));
	cat_split(0); ok("rigctld split off", tun_tx == tun_rx && !cat_split(-1));
	cat_vfo(1); ok("rigctld V VFOB", tun_rx == 145990000 && cat_vfo(-1) == 1); cat_vfo(0);
	printf("cat_test: %d of %d checks passed\n", checks - fails, checks);
	return fails != 0;
}
