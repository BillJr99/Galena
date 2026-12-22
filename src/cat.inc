// The CAT on the cable; split, tones, mode and offset: Copyright (C) 2026 Manuel - EA7JRS, GPL-3.0-or-later
// Included by port.c (and by tests/cat_test.c): needs port_write, rv, radio_*, ui_refresh, ui_cat_mode, rf_rx_max
// ---- CAT: a Kenwood TS-2000 subset, so hamlib (rigctl / rigctld, model 2014), flrig and logging programs can read
// and set the frequency, read the mode and S-meter and key the radio. Commands end in ';', answers too
static char cat[40]; static int cat_n;
static void cat_out(const char *s) { port_write((const uint8_t *)s, (int)strlen(s)); }
static char *cat_u(char *p, uint32_t v, int w) { for (int i = w - 1; i >= 0; i--) { p[i] = (char)('0' + v % 10); v /= 10; } return p + w; }
static int cat_mode(void) { return rv.am ? 5 : rv.mode == 9 ? 2 : rv.mode ? 9 : 4; }	// FM 4, AM 5, USB 2, digital as FSK 9
// What hamlib's TS-2000 driver (rigctld) and the APRS LoRa+ Rotor box (Kenwood) need for satellites: VFO A and
// B with split (FR / FT: receive on one, transmit on the other, the uplink on B), CTCSS (TN / TO to send, CN / CT to
// listen for), the mode (MD 4 FM, 2 USB, 5 AM), the offset (OS / OF), and a Doppler correction every second or two
// without a settings write each time (radio_cat_tune). The VFO the radio shows is the one received on
static uint32_t cat_a, cat_b, cat_set; static uint8_t cat_rxv, cat_txv, cat_to, cat_ct; static uint16_t cat_tt = 1000, cat_rt = 1000;	// tones in 0.1 Hz
static const uint16_t cat_ctcss[42] = { 670, 693, 719, 744, 770, 797, 825, 854, 885, 915, 948, 974, 1000, 1035, 1072, 1109, 1148, 1188, 1230, 1273,
	1318, 1365, 1413, 1462, 1514, 1567, 1622, 1679, 1738, 1799, 1862, 1928, 2035, 2065, 2107, 2181, 2257, 2291, 2336, 2418, 2503, 0 };	// TS-2000: 01 = 67.0 Hz (42: 1750 Hz, not a CTCSS)
static void cat_sync(void)		// the radio tuned by hand meanwhile: the VFO received on follows it
{
	if (rv.hz == cat_set) return;
	if (cat_rxv) cat_b = rv.hz; else cat_a = rv.hz;
	if (cat_rxv == cat_txv) { if (cat_txv) cat_b = rv.hz; else cat_a = rv.hz; }
	cat_set = rv.hz;
}
static void cat_apply(void)
{
	uint32_t rx = cat_rxv ? cat_b : cat_a, tx = cat_txv ? cat_b : cat_a;
	if (rx < 16000000 || rx > rf_rx_max()) return;
	if (tx < 16000000) tx = rx;
	static uint32_t lrx, ltx;
	if (rx == lrx && tx == ltx && rv.hz == rx) return;	// (nothing new: no retune, no redraw)
	lrx = rx; ltx = tx;
	radio_cat_tune(rx, tx); cat_set = rx; ui_refresh();
}
static void cat_tones(void)
{
	radio_set_tone(cat_to ? cat_tt : 0); radio_set_rtone(cat_ct ? cat_rt : 0);
	ui_refresh();
}
static uint32_t cat_tnum(uint16_t t) { for (int i = 0; i < 41; i++) if (cat_ctcss[i] >= t) return (uint32_t)i + 1; return 41; }	// TN's number of a tone
// the same state for rigctld (net.c, port 4532): hamlib's names, VFO A and B, split, tones
uint32_t cat_get(int which) { cat_sync(); return which == 2 ? (cat_b ? cat_b : rv.tx_hz) : which == 1 ? cat_a : cat_rxv ? cat_b : cat_a; }	// 0 the VFO received on, 1 A, 2 B
int cat_set_hz(int which, uint32_t hz)	// 0 the VFO received on, 1 A, 2 B (the split's transmit frequency)
{
	if (hz < 16000000 || hz > rf_rx_max()) return 0;
	cat_sync();
	if (which == 0) which = cat_rxv ? 2 : 1;
	if (which == 1) cat_a = hz; else cat_b = hz;
	cat_apply(); return 1;
}
int cat_split(int on) { if (on >= 0) { cat_sync(); if (!cat_b) cat_b = cat_a; cat_rxv = 0; cat_txv = (uint8_t)!!on; cat_apply(); } return cat_rxv != cat_txv; }	// < 0 reads
int cat_vfo(int b) { if (b >= 0) { cat_sync(); if (!cat_b) cat_b = cat_a; int sp = cat_rxv != cat_txv; cat_rxv = (uint8_t)b; if (!sp) cat_txv = (uint8_t)b; cat_apply(); } return cat_rxv; }	// the VFO received on (B: 1); < 0 reads
uint16_t cat_tone(int rx, int set, uint16_t t)	// a CTCSS tone in 0.1 Hz (0: off), to send or (rx) to listen for; set < 0 reads
{
	if (set >= 0) { if (t >= 600 && t <= 2600) { if (rx) cat_rt = t; else cat_tt = t; } if (rx) cat_ct = t != 0; else cat_to = t != 0; cat_tones(); }
	return rx ? (cat_ct ? cat_rt : 0) : (cat_to ? cat_tt : 0);
}
int cat_md(int set)	// the mode as TS-2000's MD (4 FM, 2 USB, 5 AM): set > 0 changes it, 0 if the radio can't; < 0 reads
{
	if (set < 0) return cat_mode();
	int m = set == 4 ? 0 : set == 2 ? 9 : set == 5 ? 10 : -1;	// (the SSB is USB: no LSB)
	return m >= 0 && ui_cat_mode(m);
}
static int cat_num(int from, uint32_t *v)	// the digits after the command; 0 if none
{
	if (cat_n <= from) return 0;
	uint32_t x = 0; for (int i = from; i < cat_n; i++) { if (cat[i] < '0' || cat[i] > '9') return 0; x = x * 10 + (uint32_t)(cat[i] - '0'); }
	*v = x; return 1;
}
static void cat_cmd(void)
{
	char o[48], *q = o;
	uint32_t v;
	cat_sync();
	char c0 = cat[0], c1 = cat[1];
	if (c0 == 'F' && (c1 == 'A' || c1 == 'B')) {
		if (cat_num(2, &v)) { if (v >= 16000000 && v <= rf_rx_max()) { if (c1 == 'A') cat_a = v; else cat_b = v; cat_apply(); } return; }
		*q++ = 'F'; *q++ = c1; q = cat_u(q, c1 == 'A' ? cat_a : cat_b ? cat_b : rv.tx_hz ? rv.tx_hz : cat_a, 11);
	} else if (c0 == 'F' && (c1 == 'R' || c1 == 'T')) {	// the VFO received / sent on: split when they differ
		if (cat_n > 2) { uint8_t w = cat[2] == '1'; if (c1 == 'R') cat_rxv = w; else cat_txv = w; if (!cat_b) cat_b = cat_a; cat_apply(); return; }
		*q++ = 'F'; *q++ = c1; *q++ = (char)('0' + (c1 == 'R' ? cat_rxv : cat_txv));
	} else if (c0 == 'I' && c1 == 'F') {	// the status: frequency, step, RIT, TX, mode, VFO, scan, split, tone, its number, shift
		*q++ = 'I'; *q++ = 'F'; q = cat_u(q, rv.hz, 11); memcpy(q, "0000+0000000000", 15); q += 15; *q++ = rv.tx ? '1' : '0';
		*q++ = (char)('0' + cat_mode()); *q++ = (char)('0' + cat_rxv); *q++ = '0'; *q++ = cat_rxv != cat_txv ? '1' : '0';
		*q++ = cat_ct ? '2' : cat_to ? '1' : '0'; q = cat_u(q, cat_tnum(cat_ct ? cat_rt : cat_tt), 2);
		*q++ = !rv.tx_hz || rv.tx_hz == rv.hz || cat_rxv != cat_txv ? '0' : rv.tx_hz > rv.hz ? '1' : '2';	// tone 1 TONE, 2 CTCSS; the shift
	} else if (c0 == 'M' && c1 == 'D') {
		if (cat_n > 2) { if (!cat_md(cat[2] - '0')) cat_out("?;"); return; }
		*q++ = 'M'; *q++ = 'D'; *q++ = (char)('0' + cat_mode());
	} else if ((c0 == 'T' && c1 == 'N') || (c0 == 'C' && c1 == 'N')) {	// the CTCSS tone's number: to send (TN), to listen for (CN)
		if (cat_num(2, &v)) { if (v >= 1 && v <= 41) { if (c0 == 'T') cat_tt = cat_ctcss[v - 1]; else cat_rt = cat_ctcss[v - 1]; cat_tones(); } return; }
		*q++ = c0; *q++ = 'N'; q = cat_u(q, cat_tnum(c0 == 'T' ? cat_tt : cat_rt), 2);
	} else if ((c0 == 'T' && c1 == 'O') || (c0 == 'C' && c1 == 'T')) {	// the tone on or off
		if (cat_n > 2) { if (c0 == 'T') cat_to = cat[2] == '1'; else cat_ct = cat[2] == '1'; cat_tones(); return; }
		*q++ = c0; *q++ = c1; *q++ = (char)('0' + (c0 == 'T' ? cat_to : cat_ct));
	} else if (c0 == 'O' && c1 == 'S') {	// the repeater shift: 0 none, 1 +, 2 -
		if (cat_n > 2) return;
		int32_t d = (int32_t)rv.tx_hz - (int32_t)rv.hz; *q++ = 'O'; *q++ = 'S'; *q++ = !rv.tx_hz || !d || cat_rxv != cat_txv ? '0' : d > 0 ? '1' : '2';
	} else if (c0 == 'O' && c1 == 'F') {
		if (cat_n > 2) return;
		int32_t d = rv.tx_hz ? (int32_t)rv.tx_hz - (int32_t)rv.hz : 0; *q++ = 'O'; *q++ = 'F'; q = cat_u(q, (uint32_t)(d < 0 ? -d : d), 9);
	} else if (c0 == 'S' && c1 == 'M') { memcpy(q, "SM0", 3); q += 3; q = cat_u(q, (uint32_t)(rv.level > 12 ? 12 : rv.level) * 30 / 12, 4); }
	else if (c0 == 'T' && c1 == 'X') { if (!radio_ptt(1)) { cat_out("?;"); return; } ui_refresh(); return; }
	else if (c0 == 'R' && c1 == 'X') { radio_ptt(0); ui_refresh(); return; }
	else if (c0 == 'I' && c1 == 'D') { memcpy(q, "ID019", 5); q += 5; }
	else if (c0 == 'P' && c1 == 'S') { if (cat_n > 2) return; memcpy(q, "PS1", 3); q += 3; }
	else if (c0 == 'A' && c1 == 'I') { if (cat_n > 2) return; memcpy(q, "AI0", 3); q += 3; }
	else if (c0 == 'D' && c1 == 'A') { if (cat_n > 2) return; memcpy(q, "DA0", 3); q += 3; }	// no data mode
	else if (c0 == 'S' && c1 == 'P') { if (cat_n > 2) return; *q++ = 'S'; *q++ = 'P'; *q++ = '0'; }
	else if (c0 == 'S' && c1 == 'Q') { if (cat_n > 3) return; memcpy(q, "SQ0", 3); q += 3; q = cat_u(q, (uint32_t)rv.sq * 255 / 9, 3); }
	else if (c0 == 'R' && c1 == 'M') { memcpy(q, "RM10000", 7); q += 7; }
	else { cat_out("?;"); return; }
	*q++ = ';'; *q = 0;
	cat_out(o);
}
static void cat_byte(int c)
{
	if (c == ';') { if (cat_n >= 2) cat_cmd(); cat_n = 0; return; }
	if (c == '\r' || c == '\n' || c == ' ') return;
	if (c >= 'a' && c <= 'z') c -= 32;
	if (cat_n < (int)sizeof cat - 1) cat[cat_n++] = (char)c; else cat_n = 0;
}
