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
#include "board.h"
#include "bench.h"
#include "flash.h"

// ---- everything port.c links against that isn't under test (as tests/port_bench.c) ----
saved_t saved; radio_view_t rv; rf_status_t rf; gps_t gps; wxtext_t wxt; dmr_msg_t dmr_msgs[DMR_NMSG]; int dmr_nmsg; uint32_t dmr_msg_seq; int nsats;
dmr_stats_t dmr_stats;
uint32_t host_dummy;
static uint8_t flash[0x1000000];
static int flush_count, dirty_flag;
int settings_pc_session;
int settings_pc_write;
static int test_tx, scan_blocked, dual_blocked;
void settings_dirty(void) { dirty_flag = 1; }
void settings_flush(void) { if (settings_pc_session) return; if (!dirty_flag) return; dirty_flag = 0; flush_count++; }
int settings_state(uint32_t *c) { *c = 1; return 1; }
int flash_save(uint32_t a, const void *b, uint32_t n) { memcpy(flash + (a & 0xFFFFFF), b, n); return 1; }
int flash_read(uint32_t a, void *b, uint32_t n) { memcpy(b, flash + (a & 0xFFFFFF), n); return 1; }
// the committed settings block, as settings_load() reads it from flash
#define MAGIC_SETTINGS 0x57580335u
typedef struct { saved_t s; uint32_t seq, seq_check; } settings_rec_t;
static uint32_t settings_sum(const saved_t *s)
{
	const uint8_t *p = (const uint8_t *)s;
	uint32_t h = 2166136261u;
	for (size_t i = 0; i < sizeof *s - 4; i++) h = (h ^ p[i]) * 16777619u;
	return h;
}
void settings_load(void)
{
	settings_rec_t *r = (settings_rec_t *)(flash + (FLASH_SETTINGS & 0xFFFFFF));
	if (r->s.magic == MAGIC_SETTINGS && r->s.check == settings_sum(&r->s) && r->seq_check == ~r->seq) saved = r->s;
	else { memset(&saved, 0, sizeof saved); saved.magic = MAGIC_SETTINGS; }
}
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
void chans_cache_clear(void) {}
int iddb_find(uint32_t id, char *c, char *n) { (void)id; (void)c; (void)n; return 0; } void iddb_reset(void) {}
void net_byte(int c) { (void)c; } void net_poll(uint32_t d) { (void)d; } void net_reset(void) {}
void radio_channels_reload(void) {} int radio_monitoring(void) { return 0; }
int radio_transmitting(void) { return test_tx; }
int radio_ptt(int on) { if (on && settings_pc_write) return 0; return 1; }
void radio_scan(int on) { if (on && settings_pc_write) { scan_blocked++; return; } }
void radio_dual(int on) { if (on && settings_pc_write) { dual_blocked++; return; } }
const char *radio_beacon(void) { return settings_pc_write ? "Settings are being written" : "Beacon sent"; }
void radio_repeaters_reload(void) {} int radio_repeaters_web(void) { return 0; }
int radio_text_send(const char *t) { (void)t; return 0; }
void radio_vfo(uint32_t hz) { (void)hz; } uint32_t rf_rx_max(void) { return 740000000u; }
void radio_cat_tune(uint32_t rx, uint32_t tx) { (void)rx; (void)tx; }
void radio_set_tone(uint16_t t) { (void)t; } void radio_set_rtone(uint16_t t) { (void)t; }
int ui_cat_mode(int v) { (void)v; return 0; }
void ui_pc_note(const char *w, uint32_t d, uint32_t t, int f) { (void)w; (void)d; (void)t; (void)f; }
void ui_aprs_map_invalidate(void) {}		// N6: the cable replaced the map; nothing on the host screen to drop
void wd_feed(void) {}				// N6: the map read feeds the watchdog; no watchdog here
void ui_tone_pc_write(void) {}			// 1.8: the host test has no Tone app to leave
int zone_count(void) { return 0; }
int pcread_area(int a, uint32_t s, int p, uint8_t o[1024]) { (void)a; (void)s; (void)p; (void)o; return 0; }
const char *pcread_area_name(int a) { (void)a; return ""; }
uint32_t pcread_area_used(int a) { (void)a; return 0; }
int pcread_zones(int first, uint8_t *out) { (void)first; (void)out; return 0; }
int pcread_crcs(int a, uint8_t *w, uint8_t *o) { (void)a; (void)w; (void)o; return 0; }
int pcread_chans(int z, int first, uint8_t *o) { (void)z; (void)first; (void)o; return 0; }
int sats_from_web(void) { return 0; } void sats_init(void) {} void track_clear(void) {} void track_flush(void) {}

// ---- bench telemetry (src/bench.c): the cable command is exercised here, so only the inputs it reads are stubbed ----
static uint32_t fake_ms = 3721000u;
uint32_t millis(void) { return fake_ms; }
uint32_t board_stack_free(void) { return 1480u; }
crash_t crash_log;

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
	if (!isr) return;
	while (in_n) isr();					// the interrupt drains at most 64 bytes a call
}
static int fails, checks;
static void ok(const char *what, int c) { checks++; if (!c) { fails++; printf("FAIL %s\n", what); } }

static void send_pc_frame(uint8_t cmd, const uint8_t *payload, int len)
{
	uint8_t hdr[5] = { 0xAB, 0xCD, cmd, (uint8_t)len, (uint8_t)(len >> 8) };
	uint8_t sum = (uint8_t)(hdr[2] + hdr[3] + hdr[4]);
	for (int i = 0; i < len; i++) sum = (uint8_t)(sum + payload[i]);
	out_n = 0;
	feed(hdr, 5);
	port_poll();
	for (int off = 0; off < len; ) {
		int chunk = len - off;
		if (chunk > 128) chunk = 128;
		feed(payload + off, chunk);
		port_poll();
		off += chunk;
	}
	feed(&sum, 1);
	port_poll();
}

static int reply_checksum_ok(int len)
{
	if (out_n != len + 6 || out[0] != 0xAB || out[1] != 0xCD) return 0;
	if ((out[3] | (out[4] << 8)) != len) return 0;
	uint8_t s = 0;
	for (int i = 2; i < 5 + len; i++) s = (uint8_t)(s + out[i]);
	return s == out[5 + len];
}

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

	// ---- bench telemetry ('v'): 16-byte LE record byte by byte, 'c' clears, unknown refused, 'H' unchanged ----
	port_set_mode(PORT_PC);
	crash_log.magic = CRASH_MAGIC;
	crash_log.fresh = 1;
	crash_log.wd_quick = 0;
	crash_log.vec = 7;
	crash_log.count = 3;
	bench_clear();
	bench_start();
	bench_start();					// 2 resets
	crash_log.fresh = 0;				// main.c clears it before the cable runs; the latched cause must survive
	rv.battery_mv = 0;				// unread -> 0xFFFF
	gps.fix = 1; gps.had_fix = 1; gps.quality = 2;	// 0x01 | 0x02 | (2<<2) = 0x0B
	dmr_stats.bad_data = 4; dmr_stats.bad_frames = 5;	// 9

	send_pc_frame('v', 0, 0);
	ok("telemetry: empty 'v' returns valid 22-byte frame", reply_checksum_ok(16) && out[2] == ('v' | 0x80));
	const uint8_t *r = out + 5;
	// Little-endian layout matching docs/BENCH-TELEMETRY.md and BenchTelemetry.kt
	ok("telemetry: bytes 0..3 magic 0x47425431 LE", r[0] == 0x31 && r[1] == 0x54 && r[2] == 0x42 && r[3] == 0x47);
	ok("telemetry: bytes 4..5 uptime_s 3721 LE", r[4] == (3721 & 0xFF) && r[5] == (3721 >> 8));
	ok("telemetry: bytes 6..7 stack_free 1480 LE", r[6] == (1480 & 0xFF) && r[7] == (1480 >> 8));
	ok("telemetry: byte 8 resets == 2", r[8] == 2);
	ok("telemetry: byte 9 cause == 3 (crash)", r[9] == 3);
	ok("telemetry: byte 10 vec == 7", r[10] == 7);
	ok("telemetry: byte 11 crashes == 3", r[11] == 3);
	ok("telemetry: bytes 12..13 unread batt_mv == 0xFFFF", r[12] == 0xFF && r[13] == 0xFF);
	ok("telemetry: byte 14 satfix == 0x0B", r[14] == 0x0B);
	ok("telemetry: byte 15 crc_bad == 9", r[15] == 9);

	rv.battery_mv = 4180;
	send_pc_frame('v', 0, 0);
	ok("telemetry: bytes 12..13 batt_mv 4180 LE", reply_checksum_ok(16) && r[12] == (4180 & 0xFF) && r[13] == (4180 >> 8));

	uint8_t arg_c = 'c';
	send_pc_frame('v', &arg_c, 1);
	ok("telemetry: 'v c' clears resets and returns 16 bytes", reply_checksum_ok(16) && out[2] == ('v' | 0x80) && r[8] == 0);
	send_pc_frame('v', 0, 0);
	ok("telemetry: resets stays 0 after clear", reply_checksum_ok(16) && r[8] == 0);

	uint8_t arg_x = 'x';
	send_pc_frame('v', &arg_x, 1);
	ok("telemetry: unknown 1-byte arg refused", reply_checksum_ok(1) && out[2] == ('v' | 0x80) && out[5] == 0);
	uint8_t arg_xy[2] = { 'x', 'y' };
	send_pc_frame('v', arg_xy, 2);
	ok("telemetry: 2-byte arg refused", reply_checksum_ok(1) && out[2] == ('v' | 0x80) && out[5] == 0);

	// 'H' stays "your channels", unchanged: short payload refused, valid 1027-byte part 0 accepted.
	send_pc_frame('H', 0, 0);
	ok("channels 'H': empty payload refused as on main", reply_checksum_ok(1) && out[2] == ('H' | 0x80) && out[5] == 0);
	static uint8_t ch_part[3 + 1024];
	ch_part[0] = 0; ch_part[1] = 0; ch_part[2] = 0;	// sector 0, part 0
	send_pc_frame('H', ch_part, (int)sizeof ch_part);
	ok("channels 'H': valid part 0 accepted as on main", reply_checksum_ok(1) && out[2] == ('H' | 0x80) && out[5] == 1);

	// ---- the PC settings session ('O' / 'R' / 'W' / 'C'): it edits the live block, with an undo ----
	flush_count = 0; dirty_flag = 0;
	uint8_t w[2 + 6] = { 0x28, 0x07, 'K', '7', 'A', 'B', 'C', 0 };	// offset 1832 = saved.call
	send_pc_frame('O', 0, 0);
	ok("settings 'O': answered", reply_checksum_ok(1) && out[2] == ('O' | 0x80) && out[5] == 1);
	send_pc_frame('W', w, 8);
	ok("settings 'W': the live block is edited, not flushed", reply_checksum_ok(1) && out[5] == 1 && !strcmp(saved.call, "K7ABC") && flush_count == 0);
	send_pc_frame('O', 0, 0);
	{
		uint8_t rq[4] = { 0x28, 0x07, 16, 0 };
		send_pc_frame('R', rq, 4);
		ok("settings 'O' again: the uncommitted edit is put back", reply_checksum_ok(16) && !memcmp(out + 5, "N7WAV", 5));
	}
	send_pc_frame('W', w, 8);
	send_pc_frame('C', 0, 0);
	ok("settings 'C': the edit is committed and flushed", reply_checksum_ok(1) && out[5] == 1 && !strcmp(saved.call, "K7ABC") && flush_count == 1);

	// M1: a session whose undo overflowed is put back by reloading the committed block from flash
	settings_rec_t cr; memset(&cr, 0, sizeof cr);
	cr.s = saved; cr.s.magic = MAGIC_SETTINGS; cr.s.check = settings_sum(&cr.s);
	cr.seq = 1; cr.seq_check = ~cr.seq;
	memcpy(flash + (FLASH_SETTINGS & 0xFFFFFF), &cr, sizeof cr);
	send_pc_frame('O', 0, 0);
	for (int off = 4; off < 1300; off += 256) {
		uint8_t chunk[2 + 256]; chunk[0] = (uint8_t)off; chunk[1] = (uint8_t)(off >> 8); memset(chunk + 2, 0xFF, 256);
		send_pc_frame('W', chunk, (int)sizeof chunk);
	}
	ok("settings M1: the big write lands in the live block", ((const uint8_t *)&saved)[100] == 0xFF);
	send_pc_frame('O', 0, 0);
	ok("settings M1: a new open reloads the committed block", ((const uint8_t *)&saved)[100] == 0);

	// M1: a flush while a session is staged is held; the commit flushes
	flush_count = 0; dirty_flag = 0;
	send_pc_frame('O', 0, 0);
	send_pc_frame('W', w, 8);
	ok("settings M1: staged holds the flush", settings_pc_session && flush_count == 0);
	settings_flush();
	ok("settings M1: a direct flush while staged is held", flush_count == 0);
	send_pc_frame('C', 0, 0);
	ok("settings M1: the commit flushes", !settings_pc_session && flush_count == 1);

	// M1: a session left with no command for the timeout is ended the same way
	strcpy(saved.call, "N7WAV");
	send_pc_frame('O', 0, 0);
	send_pc_frame('W', w, 8);
	ok("settings M1: the edit is live before the timeout", !strcmp(saved.call, "K7ABC") && settings_pc_session);
	for (int i = 0; i < PORT_SESSION_TIMEOUT_MS + 10; i++) port_poll();
	ok("settings M1: the timeout puts the edit back", !strcmp(saved.call, "N7WAV") && !settings_pc_session);

	// M1: a session started by a bare write (no 'O') also ends on the timeout
	send_pc_frame('W', w, 8);
	ok("settings M1: a bare write starts a session", !strcmp(saved.call, "K7ABC") && settings_pc_session);
	for (int i = 0; i < PORT_SESSION_TIMEOUT_MS + 10; i++) port_poll();
	ok("settings M1: the timeout puts the bare session back", !strcmp(saved.call, "N7WAV") && !settings_pc_session);

	// M2: a write while a transmission runs is refused, and a write blocks every key-up path
	test_tx = 1; scan_blocked = dual_blocked = 0;
	send_pc_frame('O', 0, 0);
	send_pc_frame('W', w, 8);
	ok("settings M2: a write while transmitting is refused", reply_checksum_ok(1) && out[5] == 0 && !strcmp(saved.call, "N7WAV") && !settings_pc_write);
	test_tx = 0;
	send_pc_frame('W', w, 8);
	ok("settings M2: a write blocks PTT", settings_pc_write && !radio_ptt(1));
	radio_scan(1); radio_dual(1);
	ok("settings M2: a write holds scan and dual watch", scan_blocked == 1 && dual_blocked == 1);
	ok("settings M2: a write holds the beacon", !strcmp(radio_beacon(), "Settings are being written"));
	send_pc_frame('C', 0, 0);
	ok("settings M2: the commit lets the key-up paths run", !settings_pc_write && radio_ptt(1));

	// M2: a session with only 'O' or 'R' does not block
	send_pc_frame('O', 0, 0);
	uint8_t rq2[4] = { 0x28, 0x07, 16, 0 };
	send_pc_frame('R', rq2, 4);
	ok("settings M2: only 'O'/'R' does not block", !settings_pc_write && radio_ptt(1));
	send_pc_frame('O', 0, 0);
	ok("settings M2: a new open ends the read-only session", !settings_pc_write);

	printf("port_kiss_test: %d of %d checks passed\n", checks - fails, checks);
	return fails != 0;
}
