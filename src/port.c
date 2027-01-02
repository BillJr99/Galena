// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: the cable's serial port (port.h). Receive by interrupt into a ring; send by polling, after the line has
// been quiet (RadioFoundry gotchas.md 16.5: on the DM-32 the RX line is the PTT line, and both ends driving it at once
// latched the pad).
#include <string.h>
#include "port.h"
#include "version.h"
#include "hw.h"
#include "board.h"
#include "settings.h"
#include "flash.h"
#include "track.h"
#include "iddb.h"
#include "gfx.h"
#include "ui.h"
#include "radio.h"
#include "hotspot.h"
#include "rf.h"
#include "gps.h"
#include "dmr.h"
#include "bench.h"
#include "t3.h"
#include "wxtext.h"
#include "net.h"
#include "sats.h"
#include "chans.h"
#include "pcread.h"
#include "aprs_map.h"
_Static_assert(TICK_MS == APRS_MAP_TICK_MS, "the map timeout assumes the board tick rate");
void net_out(const uint8_t *p, int n) { if (port_mode() == PORT_NET) port_write(p, n); }

#define IRQ_UART0 12
#define U_IER(b)  REG((b) + 0x04)
#define U_IIR(b)  REG((b) + 0x08)
const char *const port_names[PORT_N] = { "PC link", "Hotspot", "KISS TNC", "CAT", "NMEA out", "Network" };

#define RXN 2048
static uint8_t rx[RXN];
static volatile uint32_t rx_h, rx_t, rx_n, rx_err;
static void uart_isr(void)
{
	(void)U_IIR(UART0);
	(void)U_USR(UART0);		// 1.1.2: a busy-detect interrupt (LCR written while busy) clears only this way
	for (int g = 0; g < 64; g++) {
		uint32_t l = U_LSR(UART0);
		if (l & 0x1Eu) rx_err++;	// 1.1.2: overrun, parity, framing or break: counted for Radio check
		if (!(l & 1u)) break;
		uint8_t c = (uint8_t)U_THR(UART0);
		if (rx_h - rx_t < RXN) rx[rx_h++ & (RXN - 1)] = c;
		rx_n++;
	}
}
// 1.1.2: when the cable last brought a byte, as the main loop saw it. Until now the interrupt stamped the time itself
// (rx_last) and the main loop compared it with a time it had read a little earlier. An interrupt landing between the
// two put the stamp after that time, the difference went negative, and as an unsigned number that is huge: "no byte
// for 500 ms, the frame was cut short" came out true in the middle of a frame, and the frame was dropped without an
// answer. The idle loop spends about a sixth of its time between those two reads, so every interrupt of a frame after
// its first had that chance: a 10-byte read request (two interrupts) got through five times in six, a 264-byte
// settings write (33) almost never, a 1 KB part (130) never. That was "reading works, sending doesn't: 0 bytes came
// back", on every cable, since 0.8. Now the interrupt only counts, and both times are read here, in this order
static uint32_t seen_n, seen_t;
static int traffic;			// a byte in the last 200 ms
static void rx_watch(void)
{
	uint32_t n = rx_n, now = board_ticks();
	if (n != seen_n) { seen_n = n; seen_t = now; traffic = 1; }
	else if (traffic && now - seen_t >= 200u * TICK_MS) traffic = 0;	// (latched: the 51 s wrap of the tick can't bring it back)
}
int port_getc(void) { if (rx_t == rx_h) return -1; return rx[rx_t++ & (RXN - 1)]; }
uint32_t port_rx_count(void) { return rx_n; }
static int aprs_map_flash_read(void *ctx, uint32_t off, void *buf, uint32_t len)
{
	wd_feed();
	return flash_read((uint32_t)(uintptr_t)ctx + off, buf, len);
}
static uint8_t map_seen[(FLASH_MAP_END - FLASH_MAP) / 4096u / 8];
static uint32_t map_last, map_ms;
static uint8_t map_part;
static int map_loading;
static uint32_t pc_ok, pc_bad;		// 1.1.2: PC frames taken, and refused for their checksum
uint32_t port_frames_ok(void) { return pc_ok; }
uint32_t port_errors(void) { return pc_bad + rx_err; }
// 1.1.2: from rx_watch. The old test against the interrupt's stamp came true again for 200 ms every 51.1 s after the
// last byte (the 32-bit tick wraps), and a press makes a byte of its own (a break): PTT held for longer than that let
// go for a moment
int port_ptt_masked(void) { rx_watch(); return traffic; }
// the computer is sending right now (port_write would wait for the line to be quiet first)
int port_line_busy(void) { rx_watch(); return traffic && board_ticks() - seen_t < 3u * TICK_MS; }
int port_mode(void) { return saved.x[101] < PORT_N ? saved.x[101] : 0; }
void port_set_mode(int m) { if (m != port_mode()) net_reset(); saved.x[101] = (uint8_t)m; settings_dirty(); hotspot_enable(m == PORT_HOTSPOT); }

void port_init(void)
{
	U_FCR(UART0) = 0x47;		// FIFOs on, RX trigger at 4 (1.1.2; it was 8: 12 characters, 1 ms, to answer in)
	(void)U_LSR(UART0); (void)U_USR(UART0); (void)U_IIR(UART0);	// nothing left over from start-up
	irq_set(IRQ_UART0, uart_isr);
	U_IER(UART0) = 0x05;		// received data, line status
	irq_enable(IRQ_UART0, 1);
	hotspot_enable(port_mode() == PORT_HOTSPOT);
}

void port_write(const uint8_t *p, int n)
{
	for (uint32_t t0 = board_ticks();;) {		// the line quiet for 3 ms first (50 ms at most)
		rx_watch();
		uint32_t now = board_ticks();
		if (!traffic || now - seen_t >= 3u * TICK_MS || now - t0 >= 50u * TICK_MS) break;
	}
	for (int i = 0; i < n; i++) {
		for (int s = 0; s < 20000 && !(U_USR(UART0) & 2u); s++) {}
		U_THR(UART0) = p[i];
	}
}

// ---- KISS: frames heard queue here (the decoder may run at interrupt time), the main loop sends them ----
static uint8_t kq[1024];
static volatile uint32_t kq_h, kq_t;
void port_kiss_ax25(const uint8_t *f, int n)
{
	if (port_mode() != PORT_KISS || n > 330) return;
	uint32_t need = (uint32_t)n * 2 + 4;
	if (sizeof kq - (kq_h - kq_t) < need) return;
	kq[kq_h++ % sizeof kq] = 0xC0; kq[kq_h++ % sizeof kq] = 0x00;
	for (int i = 0; i < n; i++) {
		if (f[i] == 0xC0) { kq[kq_h++ % sizeof kq] = 0xDB; kq[kq_h++ % sizeof kq] = 0xDC; }
		else if (f[i] == 0xDB) { kq[kq_h++ % sizeof kq] = 0xDB; kq[kq_h++ % sizeof kq] = 0xDD; }
		else kq[kq_h++ % sizeof kq] = f[i];
	}
	kq[kq_h++ % sizeof kq] = 0xC0;
}
static uint8_t kin[340]; static int kin_n, kin_esc, kin_on;
static void kiss_byte(int c)
{
	if (c == 0xC0) {
		if (kin_on && kin_n > 1 && (kin[0] & 0x0F) == 0) radio_aprs_raw(kin + 1, kin_n - 1);	// a data frame: send it
		kin_n = 0; kin_esc = 0; kin_on = 1;
		return;
	}
	if (!kin_on) return;
	if (c == 0xDB) { kin_esc = 1; return; }
	if (kin_esc) { c = c == 0xDC ? 0xC0 : c == 0xDD ? 0xDB : c; kin_esc = 0; }
	if (kin_n < (int)sizeof kin) kin[kin_n++] = (uint8_t)c; else kin_on = 0;
}

// ---- PC link: AB CD cmd len(2, LE) payload sum8(cmd .. payload); the answer has cmd | 0x80 ----
#include "cat.inc"
// 1.5: the PC settings session edits the live block in place and keeps a small undo of the changed
// bytes. A session left uncommitted is put back on the next open and is never flushed; the old full
// copy of `saved` (2,120 bytes of RAM) is gone. If a session changes more than UNDO_MAX bytes the
// undo gives up and the next open starts from the edits, so a normal edit stays small.
#define UNDO_MAX 1024
#define UNDO_MAX_ENT 24
static uint8_t undo_buf[UNDO_MAX];
static uint16_t undo_off[UNDO_MAX_ENT], undo_len[UNDO_MAX_ENT];
static uint8_t undo_n, undo_full;
static int undo_total, staged;
static void undo_clear(void) { undo_n = 0; undo_total = 0; undo_full = 0; }
static void undo_add(uint32_t off, const uint8_t *old, const uint8_t *nw, uint32_t len)
{
	uint32_t i = 0;
	while (i < len) {
		while (i < len && old[i] == nw[i]) i++;
		if (i >= len) return;
		uint32_t start = off + i;
		int covered = 0;
		for (int e = 0; e < undo_n; e++) {
			uint32_t e0 = undo_off[e], e1 = e0 + undo_len[e];
			if (start >= e0 && start < e1) { start = e1; covered = 1; break; }
		}
		if (covered) { i = start - off; continue; }
		uint32_t j = i;
		while (j < len && old[j] != nw[j]) j++;
		uint32_t end = off + j;
		for (int e = 0; e < undo_n; e++) {
			uint32_t e0 = undo_off[e];
			if (e0 > start && e0 < end) end = e0;
		}
		uint32_t n = end - start;
		if (undo_n >= UNDO_MAX_ENT || undo_total + (int)n > UNDO_MAX) { undo_full = 1; return; }
		memcpy(undo_buf + undo_total, old + (start - off), n);
		undo_off[undo_n] = (uint16_t)start; undo_len[undo_n] = (uint16_t)n; undo_n++;
		undo_total += (int)n;
		i = end - off;
	}
}
static void undo_apply(void)
{
	uint32_t pos = 0;
	for (int e = 0; e < undo_n; e++) {
		memcpy((uint8_t *)&saved + undo_off[e], undo_buf + pos, undo_len[e]);
		pos += undo_len[e];
	}
}
static uint32_t sess_t;			// board_ticks() of the last PC command
// End the open session: put back the undo, or reload the committed block when the undo gave up
// (a whole-settings restore is larger than the undo), then let a flush through. If the undo gave up
// and the radio itself changed a setting during the session, the reload drops that change: the undo
// cannot tell it from the PC's writes. The PC page writes the whole block, so this is rare.
static void session_end(void)
{
	if (!staged) return;
	if (undo_full) settings_load(); else undo_apply();
	undo_clear();
	staged = 0;
	settings_pc_session = 0;
	settings_pc_write = 0;
	settings_flush();		// a UI edit during the session, if any
	ui_reapply();			// the radio's cached keys and signalling back to the old values
}
uint8_t port_sect[4096];	// also chans.c's write buffer
#define sect port_sect
static uint8_t fr[1100]; static int fr_n, fr_len;
static int reboot_ms = -1;
// 1.1.2: after a PC-link answer whatever came in while it went out is dropped: our own answer heard back on
// cables that join the two lines (it was taken as a command, and the refusal heard back again, without end) or noise.
// The PC never sends before the whole answer is in
static void drop_echo(void)
{
	for (uint32_t t0 = board_ticks(); !(U_LSR(UART0) & 0x40u) && board_ticks() - t0 < 200u * TICK_MS;) {}	// all out
	for (uint32_t t0 = board_ticks(); board_ticks() - t0 < 300u * (TICK_MS / 1000u);) {}	// and 300 us more
	uint32_t ps = irq_off();
	for (int g = 0; g < 64 && (U_LSR(UART0) & 1u); g++) (void)U_THR(UART0);
	rx_t = rx_h;
	irq_restore(ps);
	fr_n = 0;
}
static void reply(uint8_t cmd, const uint8_t *p, int n)
{
	static uint8_t o[1040];		// 1.1: room for a 1024-byte part ('L', 'Z')
	if (n > 1030) n = 1030;
	o[0] = 0xAB; o[1] = 0xCD; o[2] = cmd | 0x80; o[3] = (uint8_t)n; o[4] = (uint8_t)(n >> 8);
	uint8_t s = o[2] + o[3] + o[4];
	for (int i = 0; i < n; i++) { o[5 + i] = p[i]; s += p[i]; }
	o[5 + n] = s;
	port_write(o, n + 6);
	drop_echo();
}
static void reboot(void)
{
	settings_flush();
	REG(WDT + 0x00) = WDT_KEY; REG(WDT + 0x10) = 0;
	REG(WDT + 0x04) = (uint32_t)((((1ull << 35) - 24000u)) >> 32) & 7u;
	REG(WDT + 0x08) = (uint32_t)((1ull << 35) - 24000u);
	REG(WDT + 0x0C) = 0x03F80000u;
	REG(WDT + 0x14) = 0x55AADD22u;
	REG(WDT + 0x10) = 1;
	REG(WDT + 0x00) = 0;
	for (;;) {}
}
static void pc_frame(uint8_t cmd, const uint8_t *p, int n)
{
	sess_t = board_ticks();
	// 1.8: any cable write leaves the Tone finder, so the channel and squelch go back on the radio.
	if (!(cmd == 'I' || cmd == 'S' || cmd == 'R' || cmd == 'N' || cmd == 'k' || cmd == 'c' ||
	      cmd == 'L' || cmd == 'r' || cmd == 'h' || cmd == 'v'))
		ui_tone_pc_write();
	uint8_t a[64];
	switch (cmd) {
	case 'I': {					// who we are
		memset(a, 0, sizeof a);
		memcpy(a, "WAVEX DM-32 " WAVEX_VERSION, sizeof("WAVEX DM-32 " WAVEX_VERSION) - 1);
		a[24] = (uint8_t)sizeof(saved_t); a[25] = (uint8_t)(sizeof(saved_t) >> 8); a[26] = 5;
		uint32_t id = flash_id(); memcpy(a + 28, &id, 4);
		a[32] = (uint8_t)port_mode();
		reply(cmd, a, 40);
		return;
	}
	case 'O': session_end(); staged = 1; settings_pc_session = 1; a[0] = 1; reply(cmd, a, 1); return;	// open: a session edits the live block
	case 'R': {					// read the settings block: offset, length
		if (n < 4) break;
		uint32_t off = (uint32_t)(p[0] | p[1] << 8), len = (uint32_t)(p[2] | p[3] << 8);
		const uint8_t *s = (const uint8_t *)&saved;
		if (len > 512 || off + len > sizeof(saved_t)) break;
		reply(cmd, s + off, (int)len);
		if (off == 0) ui_pc_note("reading settings", 0, 0, 0);	// 1.3.1
		return;
	}
	case 'W': {					// write into the live block: offset, bytes
		if (n < 2) break;
		uint32_t off = (uint32_t)(p[0] | p[1] << 8), len = (uint32_t)(n - 2);
		if (off < 4 || off + len > sizeof(saved_t) - 4) break;	// never the magic or the check word
		if (radio_transmitting()) break;	// a transmission is running: answer busy, write nothing
		if (!staged) { staged = 1; undo_clear(); settings_pc_session = 1; }
		settings_pc_write = 1;
		undo_add(off, (const uint8_t *)&saved + off, p + 2, len);
		memcpy((uint8_t *)&saved + off, p + 2, len);
		a[0] = 1; reply(cmd, a, 1);
		ui_pc_note("writing settings", 0, 0, 0);	// 1.3.1
		return;
	}
	case 'C': {					// commit: the edits become the settings, saved now
		if (!staged) break;
		staged = 0; settings_pc_session = 0; settings_pc_write = 0; undo_clear();
		settings_dirty(); settings_flush();
		ui_reapply();
		uint32_t cnt; a[0] = (uint8_t)(settings_state(&cnt) == 1);
		reply(cmd, a, 1);
		// 1.3.1: never a restart after a save, even when asked ([1], the website's pages): on these radios the restart
		// lets go of the power latch and the screen stays dark until the radio is turned off and on. The settings are
		// saved and applied as far as they can be live; the radio says to turn it off and on to start with all of them
		ui_pc_note(a[0] ? "Settings saved\nTurn the radio off and on" : "Settings: saving failed", 0, 0, 1);
		return;
	}
	case 'B': {					// the boot screen: sector (2), part 0-3, 1024 bytes
		if (n != 3 + 1024) break;
		uint32_t s = (uint32_t)(p[0] | p[1] << 8); int part = p[2];
		if (s >= 40 || part > 3) break;
		memcpy(sect + 1024 * part, p + 3, 1024);
		a[0] = 1;
		if (part == 3) a[0] = (uint8_t)flash_save(BOOT_IMG_ADDR + 4096u * s, sect, 4096);
		if (part == 3) { if (s) ui_pc_note("writing start-up picture", s, 37, 0); else ui_pc_note("Start-up picture written", 0, 0, 1); }	// 1.3.1
		reply(cmd, a, 1);
		return;
	}
	case 'D': {					// the DMR ID database: sector (2), part 0-3, 1024 bytes; sector 0 (the header) last
		if (n != 3 + 1024) break;
		uint32_t sc = (uint32_t)(p[0] | p[1] << 8); int part = p[2];
		if (sc >= (FLASH_IDDB_END - FLASH_IDDB) / 4096u || part > 3) break;
		memcpy(sect + 1024 * part, p + 3, 1024);
		a[0] = 1;
		if (part == 3) { a[0] = (uint8_t)flash_save(FLASH_IDDB + 4096u * sc, sect, 4096); if (sc == 0) iddb_reset(); }
		if (part == 3) { if (sc) ui_pc_note("writing DMR IDs", sc, 0, 0); else ui_pc_note("DMR IDs written", 0, 0, 1); }	// 1.3.1
		reply(cmd, a, 1);
		return;
	}
	case 'K': {					// no ID database
		memset(sect, 0xFF, sizeof sect);
		a[0] = (uint8_t)flash_save(FLASH_IDDB, sect, 4096); iddb_reset();
		reply(cmd, a, 1);
		return;
	}
	case 'Q': {					// repeaters from the website: sector (2), part 0-3, 1024 bytes; sector 0 (the header) last
		if (n != 3 + 1024) break;
		uint32_t sc = (uint32_t)(p[0] | p[1] << 8); int part = p[2];
		if (sc >= (FLASH_RPT_END - FLASH_RPT) / 4096u || part > 3) break;
		memcpy(sect + 1024 * part, p + 3, 1024);
		a[0] = 1;
		if (part == 3) { a[0] = (uint8_t)flash_save(FLASH_RPT + 4096u * sc, sect, 4096); if (sc == 0) radio_repeaters_reload(); }
		if (part == 3) { if (sc) ui_pc_note("writing repeaters", sc, 0, 0); else ui_pc_note("Repeaters written", 0, 0, 1); }	// 1.3.1
		reply(cmd, a, 1);
		return;
	}
	case 'H': {					// your channels (1.1): sector (2), part 0-3, 1024 bytes; sector 0 (the header) last
		if (n != 3 + 1024) break;
		uint32_t sc = (uint32_t)(p[0] | p[1] << 8); int part = p[2];
		if (sc >= (FLASH_CH_END - FLASH_CH) / 4096u || part > 3) break;
		memcpy(sect + 1024 * part, p + 3, 1024);
		a[0] = 1;
		if (part == 3) { a[0] = (uint8_t)flash_save(FLASH_CH + 4096u * sc, sect, 4096); if (sc == 0) radio_channels_reload(); else chans_cache_clear(); }	// 1.8: no channel kept decoded from before the write
		if (part == 3) { if (sc) ui_pc_note("writing channels", sc, 47, 0); else ui_pc_note("Channels written", 0, 0, 1); }	// 1.3.1 (sector 0, the header, comes last)
		reply(cmd, a, 1);
		return;
	}
	case 'L': {					// read your channels back: sector (2), part 0-3 -> 1024 bytes
		if (n != 3) break;
		uint32_t sc = (uint32_t)(p[0] | p[1] << 8); int part = p[2];
		if (sc >= (FLASH_CH_END - FLASH_CH) / 4096u || part > 3) break;
		if (!flash_read(FLASH_CH + 4096u * sc + 1024u * (uint32_t)part, sect, 1024)) break;
		reply(cmd, sect, 1024);
		if (part == 0) ui_pc_note("reading channels", sc + 1, 48, 0);	// 1.3.1
		return;
	}
 	case 'Z': {					// the GPS track (1.1): sector 0-7, part 0-3 -> 1024 bytes (whatever is in memory goes first)
		if (n != 2 || p[0] >= (FLASH_TRACK_END - FLASH_TRACK) / 4096u || p[1] > 3) break;
		if (p[0] == 0 && p[1] == 0) track_flush();
		if (p[1] == 0) ui_pc_note("reading GPS track", p[0] + 1u, 8, 0);	// 1.3.1
		if (!flash_read(FLASH_TRACK + 4096u * p[0] + 1024u * p[1], sect, 1024)) break;
		reply(cmd, sect, 1024);
		return;
	}
	case 'A': track_clear(); a[0] = 1; reply(cmd, a, 1); return;	// the GPS track cleared
	case 'Y': {					// no channels of your own (the header only; the rest is rewritten on the next send)
		memset(sect, 0xFF, sizeof sect);
		a[0] = (uint8_t)flash_save(FLASH_CH, sect, 4096); radio_channels_reload();
		reply(cmd, a, 1);
		return;
	}
	case 'J': {					// back to WaveX's own repeater list
		memset(sect, 0xFF, sizeof sect);
		a[0] = (uint8_t)flash_save(FLASH_RPT, sect, 4096); radio_repeaters_reload();
		reply(cmd, a, 1);
		return;
	}
	case 'U': {					// satellites from the website: part 0-3 of the one sector (1024 bytes each)
		if (n != 1 + 1024 || p[0] > 3) break;
		memcpy(sect + 1024 * p[0], p + 1, 1024);
		a[0] = 1;
		if (p[0] == 3) { a[0] = (uint8_t)flash_save(FLASH_TLE, sect, 4096); sats_init(); }
		if (p[0] == 3) ui_pc_note("Satellites written", 0, 0, 1); else ui_pc_note("writing satellites", p[0] + 1u, 4, 0);	// 1.3.1
		reply(cmd, a, 1);
		return;
	}
	case 'V': {					// back to the built-in satellites
		memset(sect, 0xFF, sizeof sect);
		a[0] = (uint8_t)flash_save(FLASH_TLE, sect, 4096); sats_init();
		reply(cmd, a, 1);
		return;
	}
	case 'N': {					// what the radio holds: ID records, repeaters (0: built-in), satellites, from the web
		static uint8_t o[16]; memset(o, 0, sizeof o);
		uint32_t ids = iddb_count(); int rp = radio_repeaters_web();
		memcpy(o, &ids, 4); memcpy(o + 4, &rp, 4); o[8] = (uint8_t)nsats; o[9] = (uint8_t)sats_from_web(); { uint8_t h[4]; o[10] = flash_read(BOOT_IMG_ADDR, h, 4) && !memcmp(h, "WXBI", 4); }
		{ extern int chans_zones(void); o[11] = (uint8_t)chans_zones(); o[12] = 1; }	// your channel zones; o[12]: knows 'H'/'L'/'Y' (1.1)
		o[13] = 7;			// 1.4.1: bit 0 knows 'r' (read back), bit 1 'k' / 'c' (every zone), bit 2 'h' (sector checksums)
		reply(cmd, o, 16);
		return;
	}
	case 'r': {					// 1.4.1: read back what the PC wrote: area (pcread.h), sector (2), part 0-3 -> 1024 bytes
		if (n != 4) break;
		uint32_t sc = (uint32_t)(p[1] | p[2] << 8);
		if (!pcread_area(p[0], sc, p[3], sect)) break;
		reply(cmd, sect, 1024);
		if (p[3] == 0) ui_pc_note(pcread_area_name(p[0]), sc + 1, pcread_area_used(p[0]), 0);
		return;
	}
	case 'v': {					// bench telemetry: no argument -> 16-byte record; 'c' -> clear and return it
		if (n > 1 || (n == 1 && p[0] != 'c')) break;
		if (n == 1 && p[0] == 'c') bench_clear();
		bench_t b; bench_gather(&b);
		uint8_t out[16];
		memcpy(out, &b, sizeof b);	// LE on this target; docs/BENCH-TELEMETRY.md
		reply(cmd, out, sizeof out);
		return;
	}
	case 'w': {					// Con+ bench capture: counters and the last 16 raw CSBK payloads
		if (n) break;
		uint8_t cap[242];
		int len = t3_conplus_capture(cap, sizeof cap);
		if (!len) break;
		reply(cmd, cap, len);
		return;
	}
	case 'h': {					// 1.4.1: a CRC-32 of each channel-area sector: area 0 -> 0, 48, 48 x u32
		if (n != 1) break;
		int len = pcread_crcs(p[0], sect, sect);
		if (!len) break;
		reply(cmd, sect, len);
		return;
	}
	case 'k': {					// 1.4.1: the zones as the radio lists them: first -> count, first, n, n x 22 bytes
		if (n != 1) break;
		reply(cmd, sect, pcread_zones(p[0], sect));
		return;
	}
	case 'c': {					// 1.4.1: a zone's channels: zone, first (2) -> zone, first (2), n, n x 40-byte records
		if (n != 3) break;
		int z = p[0], i0 = p[1] | p[2] << 8;
		reply(cmd, sect, pcread_chans(z, i0, sect));
		if (i0 == 0) ui_pc_note("reading zones", (uint32_t)z + 1, (uint32_t)zone_count(), 0);
		return;
	}
	// ---- N6: a street map, written only through one checked load ----
	case 'n': {					// start a load: forget the mark now, so an interrupted write is no map
		uint32_t blank = 0xFFFFFFFFu;
		a[0] = (uint8_t)flash_save(FLASH_MAP_FLAG, &blank, sizeof blank);
		memset(map_seen, 0, sizeof map_seen); map_last = 0; map_part = 0;
		map_loading = 1; map_ms = board_ticks();
		ui_aprs_map_invalidate();
		reply(cmd, a, 1);
		return;
	}
	case 'm': case 'p': {				// checked flag, sector (2), part 0-3, 1024 bytes; header or mark last
		if (n != 4 + 1024) break;
		int ismap = cmd == 'm';
		uint32_t sc = (uint32_t)(p[1] | p[2] << 8);
		int part = p[3];
		uint32_t lim = ismap ? (FLASH_MAP_FLAG - FLASH_MAP) / 4096u : (FLASH_MAP_END - FLASH_MAP) / 4096u;
		if (!p[0] || !map_loading) break;		// the host says it checked; the load had a start
		if (aprs_map_timed_out(board_ticks(), map_ms)) { map_loading = 0; break; }
		if (sc >= lim || part != map_part) { map_loading = 0; ui_aprs_map_invalidate(); break; }
		memcpy(port_sect + 1024 * part, p + 4, 1024);
		map_ms = board_ticks();
		if (part < 3) { map_part++; a[0] = 1; reply(cmd, a, 1); return; }
		map_part = 0;
		a[0] = (uint8_t)flash_save(FLASH_MAP + 4096u * sc, port_sect, 4096);
		if (!a[0]) { map_loading = 0; ui_aprs_map_invalidate(); reply(cmd, a, 1); return; }
		if (ismap && sc == 0) {				// the header was written last: check the whole image
			for (uint32_t k = 1; k <= map_last; k++)
				if (!(map_seen[k >> 3] & (1u << (k & 7)))) { a[0] = 0; break; }
			uint32_t size = 0;
			if (a[0] && (!flash_read(FLASH_MAP + 8, &size, sizeof size) ||
				     size < APRS_MAP_HEADER || size > FLASH_MAP_MAX)) a[0] = 0;
			if (a[0] && !aprs_map_check((void *)(uintptr_t)FLASH_MAP, aprs_map_flash_read, size)) a[0] = 0;
			if (a[0]) {
				uint32_t flag = APRS_MAP_FLAG;
				a[0] = (uint8_t)flash_save(FLASH_MAP_FLAG, &flag, sizeof flag);
				if (a[0]) ui_pc_note("Street map written", 0, 0, 1);
			} else {
				flash_save(FLASH_MAP_FLAG, &(uint32_t){ ~APRS_MAP_FLAG }, 4);
				ui_pc_note("Street map: CRC failed", 0, 0, 1);
			}
			map_loading = 0; ui_aprs_map_invalidate();
			reply(cmd, a, 1);
			return;
		}
		if (ismap) {
			map_seen[sc >> 3] |= (uint8_t)(1u << (sc & 7));
			if (sc > map_last) map_last = sc;
			if (sc) ui_pc_note("writing street map", sc, map_last, 0);
		} else if (sc == (FLASH_MAP_FLAG - FLASH_MAP) / 4096u) {
			// put-back: the saved mark sector was written last, so a broken restore leaves no half map
			map_loading = 0; ui_aprs_map_invalidate();
			ui_pc_note("Old street-map area restored", 0, 0, 1);
		}
		a[0] = 1; reply(cmd, a, 1);
		return;
	}
	case 'E': {					// no boot screen
		memset(sect, 0xFF, sizeof sect);
		a[0] = (uint8_t)flash_save(BOOT_IMG_ADDR, sect, 4096);
		reply(cmd, a, 1);
		return;
	}
	// ---- the PC page's Remote: what the radio shows, its keys, a frequency, a text ----
	case 'S': {					// status (64 bytes)
		static uint8_t s[64];
		memset(s, 0, sizeof s);
		uint32_t hz = rv.tx ? rv.tx_hz : rv.hz;
		memcpy(s, &hz, 4); s[4] = rv.mode; s[5] = (uint8_t)(rv.rx | rv.tx << 1 | rv.scan << 2 | rv.am << 3 | radio_monitoring() << 4);
		s[6] = rv.level > 12 ? 12 : rv.level;	// (the PC page's scale ends at S9+30)
		int16_t d = (int16_t)rf.dbm; memcpy(s + 7, &d, 2);
		memcpy(s + 9, &rv.src, 4); memcpy(s + 13, &rv.tg, 4);
		memcpy(s + 17, rv.name, 16);
		char call[8], name[16]; if (rv.src && iddb_find(rv.src, call, name)) memcpy(s + 33, call, 7);
		memcpy(s + 40, &rv.battery_mv, 2); s[42] = rv.battery;
		s[43] = gps.fix; s[44] = gps.used; memcpy(s + 45, &gps.lat_e5, 4); memcpy(s + 49, &gps.lon_e5, 4);
		s[53] = rv.sq; s[54] = rv.wide; memcpy(s + 55, &rv.tx_hz, 4);
		s[59] = (uint8_t)(wxt.seq + dmr_msg_seq);	// a new text came: the page asks for them ('G')
		reply(cmd, s, 64);
		return;
	}
	case 'P': if (n && p[0] > 0 && p[0] < 22) ui_key(p[0]); a[0] = 1; reply(cmd, a, 1); return;	// a key, as if pressed
	case 'F': {					// the VFO to this frequency (Hz)
		if (n < 4) break;
		uint32_t hz; memcpy(&hz, p, 4);
		if (hz < 16000000 || hz > rf_rx_max()) break;
		radio_vfo(hz); ui_refresh();
		a[0] = 1; reply(cmd, a, 1);
		return;
	}
	case 'T': {					// send a text (DMR to the talk group, or a WaveX text with the Text app open)
		char t[52]; int k = n < 50 ? n : 50; memcpy(t, p, (size_t)k); t[k] = 0;
		a[0] = (uint8_t)(radio_text_send(t) != 0); reply(cmd, a, 1);
		return;
	}
	case 'G': {					// the texts: index (0 = newest); 1 mine, 1 dmr, the text
		if (n < 1) break;
		int i = p[0], nw = wxt.n, nd = dmr_nmsg;
		static uint8_t o[72]; memset(o, 0, sizeof o);
		if (i < nw) { const wx_msg_t *m = &wxt.log[nw - 1 - i]; o[0] = m->st != WX_GOT; o[1] = 0; memcpy(o + 4, &(uint32_t){ m->from }, 4); strncpy((char *)o + 8, m->t, 60); }
		else if (i - nw < nd) { const dmr_msg_t *m = &dmr_msgs[nd - 1 - (i - nw)]; o[0] = m->mine; o[1] = 1; memcpy(o + 4, &m->src, 4); strncpy((char *)o + 8, m->text, 60); }
		else { reply(cmd, o, 0); return; }
		reply(cmd, o, 72);
		return;
	}
	case 'M': if (n && p[0] < PORT_N) port_set_mode(p[0]); a[0] = (uint8_t)port_mode(); reply(cmd, a, 1); return;
	case 'X': a[0] = 1; reply(cmd, a, 1); reboot_ms = 100; return;
	}
	a[0] = 0; reply(cmd, a, 1);			// refused
}
static void pc_byte(int c)
{
	if (fr_n == 0 && c != 0xAB) return;
	if (fr_n == 1 && c != 0xCD) { fr_n = c == 0xAB; return; }
	if (fr_n == 2 && !((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z'))) { fr_n = c == 0xAB; return; }	// 1.1.2: commands are letters, answers not (1.4.1: lowercase too)
	fr[fr_n++] = (uint8_t)c;
	if (fr_n == 5) { fr_len = fr[3] | fr[4] << 8; if (fr_len > 1090) { fr_n = 0; return; } }
	if (fr_n >= 5 && fr_n == 6 + fr_len) {
		uint8_t s = 0;
		for (int i = 2; i < 5 + fr_len; i++) s += fr[i];
		fr_n = 0;
		if (s == fr[5 + fr_len]) { pc_ok++; pc_frame(fr[2], fr + 5, fr_len); } else pc_bad++;
	}
}

// where a cable byte goes in each mode: CAT and KISS have their own framing, every other mode is the PC page
// (NMEA included, as before: its line discipline drops what it does not want)
static void mode_byte(int m, int c)
{
	if (m == PORT_CAT) cat_byte(c);
	else if (m == PORT_KISS) kiss_byte(c);
	else pc_byte(c);
}

void port_poll(void)
{
	if (map_loading && aprs_map_timed_out(board_ticks(), map_ms)) map_loading = 0;
	static uint32_t last;
	rx_watch();				// on every pass, in every cable mode: the PTT gate reads it too
	uint32_t now = board_ticks();
	if (reboot_ms >= 0) { uint32_t d = (now - last) / TICK_MS; if (d) { last = now; reboot_ms -= (int)d; if (reboot_ms <= 0) reboot(); } return; }
	last = now;
	if (staged && now - sess_t >= PORT_SESSION_TIMEOUT_MS * TICK_MS) session_end();
	int m = port_mode();
	if (m == PORT_HOTSPOT) { hotspot_poll(); return; }
	if (m == PORT_NET) {
		for (int c, g = 0; g < 512 && (c = port_getc()) >= 0; g++) net_byte(c);
		static uint32_t nl; uint32_t d = (now - nl) / TICK_MS; if (d) { nl += d * TICK_MS; net_poll(d); }
		return;
	}
	// a frame cut short: nothing more of it for 500 ms. 1.1.2: by the main loop's own two times (rx_watch: seen_t was
	// read before now), with nothing waiting in the ring
	if (fr_n && rx_t == rx_h && now - seen_t > 500u * TICK_MS) fr_n = 0;
	static int hold = -1, hold_mode = -1;	// an 0xAB held back to see whether 0xCD follows it, and the mode it was held in
	if (hold_mode != m) hold = -1;			// a mode change drops the held byte: the PC page keeps every byte as before
	hold_mode = m;
	for (int g = 0; g < 256; g++) {
		int c = hold >= 0 ? hold : port_getc();
		hold = -1;
		if (c < 0) break;
		if (fr_n) { pc_byte(c); continue; }
		if (m != PORT_CAT && m != PORT_KISS) { pc_byte(c); continue; }	// only CAT and KISS hold 0xAB for AB CD
		if (c != 0xAB) { mode_byte(m, c); continue; }
		int d = port_getc();
		if (d < 0) { hold = c; break; }
		if (d == 0xCD) { pc_byte(0xAB); pc_byte(0xCD); continue; }	// the PC page frame starts AB CD
		mode_byte(m, 0xAB);
		if (d == 0xAB) hold = d; else mode_byte(m, d);
	}
	if (m == PORT_KISS && kq_h != kq_t) {
		static uint8_t o[256]; int n = 0;
		while (kq_t != kq_h && n < (int)sizeof o) o[n++] = kq[kq_t++ % sizeof kq];
		port_write(o, n);
	}
}

void port_nmea(char c)
{
	static uint8_t line[100]; static int n;
	if (port_mode() != PORT_NMEA) { n = 0; return; }
	if (n < (int)sizeof line) line[n++] = (uint8_t)c;
	if (c == '\n') { if (line[0] == '$') port_write(line, n); n = 0; }
}
// ---- clone: this radio's settings and channels to another WaveX DM-32 over a radio-to-radio cable. This radio
// plays the PC page's part (I, O, W, C); the other one just needs Cable = PC link. Its own identity stays: callsign,
// SSID, DMR and NXDN IDs, the unused bytes that held WaveX's privacy keys, and PIN are not sent
static int clone_cmd(uint8_t cmd, const uint8_t *p, int n, uint8_t *ans, int ms)
{
	static uint8_t f[300];
	f[0] = 0xAB; f[1] = 0xCD; f[2] = cmd; f[3] = (uint8_t)n; f[4] = (uint8_t)(n >> 8);
	uint8_t s = (uint8_t)(f[2] + f[3] + f[4]);
	for (int i = 0; i < n; i++) { f[5 + i] = p[i]; s += p[i]; }
	f[5 + n] = s;
	while (port_getc() >= 0) {}
	port_write(f, n + 6);
	static uint8_t r[80]; int rn = 0, len = -1;
	for (uint32_t t0 = board_ticks(); board_ticks() - t0 < (uint32_t)ms * TICK_MS;) {
		int c = port_getc();
		if (c < 0) continue;
		if (rn == 0 && c != 0xAB) continue;
		if (rn == 1 && c != 0xCD) { rn = c == 0xAB; continue; }
		if (rn < (int)sizeof r) r[rn] = (uint8_t)c;
		rn++;
		if (rn == 5) { len = r[3] | r[4] << 8; if (len > 70) { rn = 0; continue; } }
		if (rn >= 5 && rn == 6 + len) {
			uint8_t k = 0; for (int i = 2; i < 5 + len; i++) k += r[i];
			if (k != r[5 + len] || r[2] != (cmd | 0x80)) { rn = 0; continue; }	// (our own frame echoed, or noise)
			if (ans) memcpy(ans, r + 5, (size_t)len);
			return len;
		}
	}
	return -1;
}
// What the other radio keeps of its own in a copy: its call sign, SSID, DMR and NXDN IDs, the unused bytes that held
// WaveX's privacy keys, the cable's job (x[64..101]; 1.5.1: x[102..103], the Custom APRS frequency, goes across) and the power-on PIN. 1.5.1: as
// ranges (a byte-a-byte table here took 2 KB of RAM for good, for this one rare copy)
static int clone_keeps(uint32_t off)
{
	static const struct { uint16_t at, n; } k[] = {
		{ __builtin_offsetof(saved_t, call), sizeof saved.call }, { __builtin_offsetof(saved_t, ssid), 1 },
		{ __builtin_offsetof(saved_t, dmr_id), sizeof saved.dmr_id }, { __builtin_offsetof(saved_t, nxdn_id), sizeof saved.nxdn_id },
		{ __builtin_offsetof(saved_t, x) + 64, 38 }, { __builtin_offsetof(saved_t, x) + 200, 5 } };
	for (unsigned i = 0; i < sizeof k / sizeof k[0]; i++) if (off >= k[i].at && off < (uint32_t)k[i].at + k[i].n) return 1;
	return 0;
}
const char *port_clone(void)
{
	uint8_t a[72];
	if (port_mode() != PORT_PC) return "Set Cable to PC link";
	int n = clone_cmd('I', 0, 0, a, 800);
	if (n < 26) return "No radio on the cable";
	if ((a[24] | a[25] << 8) != sizeof(saved_t)) return "Other radio: other version";
	if (clone_cmd('O', 0, 0, a, 800) < 1) return "Other radio didn't answer";
	const uint8_t *base = (const uint8_t *)&saved;
	uint8_t buf[2 + 200];
	for (uint32_t off = 4; off < sizeof(saved_t) - 4;) {
		if (clone_keeps(off)) { off++; continue; }
		uint32_t end = off; while (end < sizeof(saved_t) - 4 && !clone_keeps(end) && end - off < 200) end++;
		buf[0] = (uint8_t)off; buf[1] = (uint8_t)(off >> 8); memcpy(buf + 2, base + off, end - off);
		if (clone_cmd('W', buf, (int)(2 + end - off), a, 800) < 1 || !a[0]) return "A write was refused";
		off = end;
	}
	uint8_t go = 1;
	if (clone_cmd('C', &go, 1, a, 4000) < 1 || !a[0]) return "Other radio couldn't save";
	return "";					// done: the other radio restarts with the copy
}

// ---- the boot screen ----
int boot_screen(void)
{
	uint8_t h[16];
	if (!flash_read(BOOT_IMG_ADDR, h, sizeof h) || memcmp(h, "WXBI", 4)) return 0;
	int w = h[4] | h[5] << 8, ht = h[6] | h[7] << 8;
	if (w != LCD_W || ht != LCD_H) return 0;
	static color_t row[LCD_W];
	disp_window(0, 0, LCD_W, LCD_H);
	for (int y = 0; y < LCD_H; y++) {
		flash_read(BOOT_IMG_ADDR + 16u + (uint32_t)y * LCD_W * 2u, row, sizeof row);
		disp_window(0, y, LCD_W, 1);
		disp_push(row, LCD_W);
	}
	backlight(1);
	return 1;			// (the jingle's time keeps it up)
}
