// SPDX-License-Identifier: GPL-3.0-or-later
// src/port.c:440: in KISS (and CAT) mode the dispatcher sent every 0xAB to pc_byte, which swallowed it and the
// next byte. KISS escapes only 0xC0 and 0xDB, so an APRS info field may hold 0xAB: the frame the decoder
// reassembled was short and corrupt. The real src/port.c is driven here (port_bench_gen.py swaps its UART
// register reads for a byte FIFO), the way the TNC feeds it. The AB CD prefix still starts a PC page frame.
#include <stdio.h>
#include <string.h>
#include "port.h"
#include "settings.h"
#include "ui.h"
#include "rf.h"
#include "gps.h"
#include "dmr.h"
#include "wxtext.h"
#include "sats.h"
#include "pcread.h"

// ---- everything port.c links against that isn't under test (as tests/port_bench.c) ----
saved_t saved; radio_view_t rv; rf_status_t rf; gps_t gps; wxtext_t wxt; dmr_msg_t dmr_msgs[DMR_NMSG]; int dmr_nmsg; uint32_t dmr_msg_seq; int nsats;
uint32_t host_dummy;
static uint8_t flash[0x1000000];
void settings_dirty(void) {} void settings_flush(void) {} int settings_state(uint32_t *c) { *c = 1; return 1; }
int flash_save(uint32_t a, const void *b, uint32_t n) { memcpy(flash + (a & 0xFFFFFF), b, n); return 1; }
int flash_read(uint32_t a, void *b, uint32_t n) { memcpy(b, flash + (a & 0xFFFFFF), n); return 1; }
uint32_t flash_id(void) { return 0xC84018; }
void ui_reapply(void) {} void ui_refresh(void) {} void ui_key(int k) { (void)k; }
static uint8_t fr[4096]; static int fr_n;	// the frame the decoder hands to the APRS parser
int radio_aprs_raw(const uint8_t *f, int n) { if (n > (int)sizeof fr) n = sizeof fr; memcpy(fr, f, (size_t)n); fr_n = n; return n; }
void hotspot_enable(int on) { (void)on; } void hotspot_poll(void) {}
static void (*isr)(void);
void irq_set(int s, void (*f)(void)) { (void)s; isr = f; }
void irq_enable(int s, int on) { (void)s; (void)on; }
uint32_t irq_off(void) { return 0; } void irq_restore(uint32_t p) { (void)p; }
void disp_window(int x, int y, int w, int h) { (void)x; (void)y; (void)w; (void)h; }
void disp_push(const uint16_t *p, uint32_t n) { (void)p; (void)n; }
void backlight(int on) { (void)on; }
int chans_zones(void) { return 0; } uint32_t iddb_count(void) { return 0; }
int iddb_find(uint32_t id, char *c, char *n) { (void)id; (void)c; (void)n; return 0; } void iddb_reset(void) {}
void net_byte(int c) { (void)c; } void net_poll(uint32_t d) { (void)d; } void net_reset(void) {}
void radio_channels_reload(void) {} int radio_monitoring(void) { return 0; } int radio_ptt(int on) { (void)on; return 0; }
void radio_repeaters_reload(void) {} int radio_repeaters_web(void) { return 0; }
int radio_text_send(const char *t) { (void)t; return 0; }
void radio_vfo(uint32_t hz) { (void)hz; } uint32_t rf_rx_max(void) { return 740000000u; }
void radio_cat_tune(uint32_t rx, uint32_t tx) { (void)rx; (void)tx; }
void radio_set_tone(uint16_t t) { (void)t; } void radio_set_rtone(uint16_t t) { (void)t; }
int ui_cat_mode(int v) { (void)v; return 0; }
void ui_pc_note(const char *w, uint32_t d, uint32_t t, int f) { (void)w; (void)d; (void)t; (void)f; }
int zone_count(void) { return 0; }
int pcread_area(int a, uint32_t s, int p, uint8_t o[1024]) { (void)a; (void)s; (void)p; (void)o; return 0; }
const char *pcread_area_name(int a) { (void)a; return ""; }
uint32_t pcread_area_used(int a) { (void)a; return 0; }
int pcread_zones(int first, uint8_t *out) { (void)first; (void)out; return 0; }
int pcread_crcs(int a, uint8_t *w, uint8_t *o) { (void)a; (void)w; (void)o; return 0; }
int pcread_chans(int z, int first, uint8_t *o) { (void)z; (void)first; (void)o; return 0; }
int sats_from_web(void) { return 0; } void sats_init(void) {} void track_clear(void) {} void track_flush(void) {}

// ---- the cable: a byte FIFO, and the firmware's own interrupt handler draining it ----
static uint32_t tk;
uint32_t board_ticks(void) { tk += 84000; return tk; }
static uint8_t in[256]; static int in_n; static uint8_t out[256]; static int out_n;
uint8_t host_rbr(void) { return in_n ? in[--in_n] : 0; }	// the test fills in[] back to front
uint32_t host_lsr(void) { return 0x60u | (in_n ? 1u : 0u); }
uint32_t host_usr(void) { return 2; }
uint32_t host_iir(void) { return 0xC1; }
void host_tx(uint8_t c) { if (out_n < (int)sizeof out) out[out_n++] = c; }
static void feed(const uint8_t *p, int n)
{
	in_n = 0;
	for (int i = n - 1; i >= 0; i--) in[in_n++] = p[i];	// host_rbr takes the top
	if (isr) isr();
}
static int fails, checks;
static void ok(const char *what, int c) { checks++; if (!c) { fails++; printf("FAIL %s\n", what); } }

int main(void)
{
	memset(&saved, 0, sizeof saved);
	saved.magic = 0x12345678; strcpy(saved.call, "N7WAV"); saved.dmr_id = 3112345;
	port_init();
	port_set_mode(PORT_KISS);

	// a heard frame: KISS C0 00, then five info bytes, one of them 0xAB, then C0
	const uint8_t kiss[] = { 0xC0, 0x00, 0x41, 0x42, 0xAB, 0x43, 0x44, 0xC0 };
	feed(kiss, (int)sizeof kiss);
	fr_n = -1;
	port_poll();
	ok("KISS: the whole frame reaches the APRS parser", fr_n == 5 && !memcmp(fr, "\x41\x42\xAB\x43\x44", 5));

	// the PC page still works in KISS mode: AB CD asks, and the answer comes back
	uint8_t q[6];
	q[0] = 0xAB; q[1] = 0xCD; q[2] = 'I'; q[3] = 0; q[4] = 0; q[5] = (uint8_t)(q[2] + q[3] + q[4]);
	out_n = 0;
	feed(q, (int)sizeof q);
	port_poll();
	ok("PC page in KISS mode: the answer came", out_n > 6 && out[2] == ('I' | 0x80));

	// an AB held for the next poll must still open the PC page when the CD arrives in that poll
	uint8_t ab = 0xAB;
	out_n = 0;
	feed(&ab, 1);
	port_poll();
	feed(q + 1, 5);			// CD 'I' 0 0 sum, the AB already held
	port_poll();
	ok("AB held at the end of one poll: the next poll opens the PC page", out_n > 6 && out[2] == ('I' | 0x80));

	// a PC-link mode must never read a KISS frame off the cable: C0 00 ... C0 is not radio data there
	port_set_mode(PORT_PC);
	fr_n = -1;
	feed(kiss, (int)sizeof kiss);
	port_poll();
	ok("PC mode: a C0-framed frame does not reach the APRS parser", fr_n == -1);

	port_set_mode(PORT_NMEA);
	fr_n = -1;
	feed(kiss, (int)sizeof kiss);
	port_poll();
	ok("NMEA mode: a C0-framed frame does not reach the APRS parser", fr_n == -1);

	printf("port_kiss_test: %d of %d checks passed\n", checks - fails, checks);
	return fails != 0;
}
