// the cable's receive path on a bench: the real src/port.c (its UART register accesses swapped for a model by
// port_bench_gen.py) driven the way the PC page drives it: a frame, wait for the answer, send again after 1.5 s,
// three tries. The model delivers bytes at 115200 baud into a 16-deep FIFO and runs the firmware's own UART interrupt
// handler when the FIFO reaches its trigger level (or 4 character times after the last byte). The interrupt can land
// right after the main loop reads the time, as it does on the radio about one time in six: 1.1.1 and earlier dropped
// the frame in hand when it did (settings writes answered 13 times in 180 here, 1 KB parts never).
//   python3 tests/port_bench_gen.py src/port.c build/port_host.c
//   gcc -O1 -w -Isrc build/port_host.c tests/port_bench.c -o build/port_bench && build/port_bench 4 1 1 1
// arguments: FIFO trigger (4; 8 for 1.1.1), 16-byte pieces as the page sends (1) or whole frames (0), the interrupt
// after the main loop's read of the time (1) or before it (0), a seed. Exit 0: every frame answered on its first try
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "port.h"
#include "settings.h"
#include "ui.h"
#include "rf.h"
#include "gps.h"
#include "dmr.h"
#include "wxtext.h"
#include "sats.h"

// ---- everything port.c links against that isn't under test ----
saved_t saved; radio_view_t rv; rf_status_t rf; gps_t gps; wxtext_t wxt; dmr_msg_t dmr_msgs[DMR_NMSG]; int dmr_nmsg; uint32_t dmr_msg_seq; int nsats;
uint32_t host_dummy;
static uint8_t flash[0x1000000];
void settings_dirty(void) {} void settings_flush(void) {} int settings_state(uint32_t *c) { *c = 1; return 1; }
int flash_save(uint32_t a, const void *b, uint32_t n) { memcpy(flash + (a & 0xFFFFFF), b, n); return 1; }
int flash_read(uint32_t a, void *b, uint32_t n) { memcpy(b, flash + (a & 0xFFFFFF), n); return 1; }
uint32_t flash_id(void) { return 0xC84018; }
void ui_reapply(void) {} void ui_refresh(void) {} void ui_key(int k) { (void)k; }
int radio_aprs_raw(const uint8_t *f, int n) { (void)f; return n; }
void hotspot_enable(int on) { (void)on; } void hotspot_poll(void) {}
void irq_enable(int s, int on) { (void)s; (void)on; }
uint32_t irq_off(void) { return 0; } void irq_restore(uint32_t p) { (void)p; }
void disp_window(int x, int y, int w, int h) { (void)x; (void)y; (void)w; (void)h; } void disp_push(const uint16_t *p, uint32_t n) { (void)p; (void)n; } void backlight(int on) { (void)on; }
int chans_zones(void) { return 0; } uint32_t iddb_count(void) { return 0; } void chans_cache_clear(void) {}
int iddb_find(uint32_t id, char *c, char *n) { (void)id; (void)c; (void)n; return 0; } void iddb_reset(void) {}
void net_byte(int c) { (void)c; } void net_poll(uint32_t d) { (void)d; } void net_reset(void) {}
void radio_channels_reload(void) {} int radio_monitoring(void) { return 0; } int radio_ptt(int on) { (void)on; return 0; }
void radio_repeaters_reload(void) {} int radio_repeaters_web(void) { return 0; } int radio_text_send(const char *t) { (void)t; return 0; }
void radio_vfo(uint32_t hz) { (void)hz; } uint32_t rf_rx_max(void) { return 740000000u; }
int sats_from_web(void) { return 0; } void sats_init(void) {} void track_clear(void) {} void track_flush(void) {}

// ---- time, the UART and its interrupt ----
#define CHAR_T 7292u			// 84 MHz ticks per character at 115200 baud
static uint32_t tk = 12345;		// the 84 MHz tick, as the radio's timer counts it
static void (*isr)(void);
static int in_isr, trigger = 8, irq_after_read = 1;
void irq_set(int s, void (*f)(void)) { (void)s; isr = f; }
static uint8_t line[70000]; static uint32_t line_t[70000]; static int line_h, line_n;	// bytes on their way: value, arrival tick
static uint8_t fifo[16]; static int fifo_n; static uint32_t fifo_last; static int overruns;
static uint8_t out[70000]; static int out_n;
static uint32_t rnd_s = 1; static uint32_t rnd(void) { rnd_s = rnd_s * 1664525u + 1013904223u; return rnd_s >> 8; }

static void hw(void)			// the hardware up to now: bytes that have arrived go into the FIFO
{
	while (line_h < line_n && (int32_t)(tk - line_t[line_h]) >= 0) {
		if (fifo_n < 16) { fifo[fifo_n++] = line[line_h]; fifo_last = line_t[line_h]; } else overruns++;
		line_h++;
	}
}
static int irq_pending(void) { return fifo_n >= trigger || (fifo_n && tk - fifo_last >= 4 * CHAR_T); }
static void maybe_irq(void) { hw(); if (!in_isr && isr && irq_pending()) { in_isr = 1; isr(); in_isr = 0; } }
uint32_t board_ticks(void)
{
	if (in_isr) { tk += 20; return tk; }		// the handler's own read of the timer
	uint32_t t;
	if (irq_after_read) { t = tk; tk += 20; maybe_irq(); }	// an interrupt right after the main loop's read
	else { maybe_irq(); t = tk; tk += 20; }
	return t;
}
uint8_t host_rbr(void) { hw(); uint8_t c = 0; if (fifo_n) { c = fifo[0]; memmove(fifo, fifo + 1, (size_t)--fifo_n); } return c; }
uint32_t host_lsr(void) { hw(); return 0x60u | (fifo_n ? 1u : 0u); }
uint32_t host_usr(void) { return 2; }
uint32_t host_iir(void) { return 0xC1; }
void host_tx(uint8_t c) { if (out_n < (int)sizeof out) out[out_n++] = c; }

// ---- the radio's main loop: port_poll on every pass, the key scan's PTT test every 10 ms ----
static int ptt_hits;
static void run(uint32_t ticks)
{
	static uint32_t scan;
	for (uint32_t t0 = tk; tk - t0 < ticks;) {
		port_poll();
		tk += 60 + rnd() % 80;			// the rest of the idle loop (GPS, knob, millis)
		maybe_irq();
		if (tk - scan >= 10u * 84000u) {		// radio, screen, keys: 0.25 to 1.25 ms of work, interrupts on, but for
			scan = tk;				// three RF-chip reads of 150 us each with them off (fd_rd)
			for (int k = 0; k < 3; k++) { tk += 150u * 84u; maybe_irq(); }
			for (uint32_t w = 84000u / 4 + rnd() % 84000u, d = 0; d < w; d += 50u * 84u) { tk += 50u * 84u; maybe_irq(); }
			if (port_ptt_masked() == 0 && line_h < line_n) ptt_hits++;	// the gate open with bytes still coming
		}
	}
}

// ---- the PC page ----
static int paced;
static void send(const uint8_t *f, int n)	// the bytes go out from "now" at the line's rate; 16-byte pieces 4 ms apart if paced
{
	uint32_t t = tk + 84000u + rnd() % 84000u;	// USB: a millisecond or two before the first byte
	for (int i = 0; i < n; i++) {
		if (paced && n > 64 && i && i % 16 == 0) t += 4u * 84000u;
		line[line_n] = f[i]; line_t[line_n] = t; line_n++; t += CHAR_T;
	}
}
static int answered(uint8_t want, uint8_t *ans)
{
	for (int i = 0; i + 6 <= out_n; i++) {
		if (out[i] != 0xAB || out[i + 1] != 0xCD || out[i + 2] != want) continue;
		int len = out[i + 3] | out[i + 4] << 8;
		if (i + 6 + len > out_n) continue;
		uint8_t s = 0; for (int k = 2; k < 5 + len; k++) s += out[i + k];
		if (s != out[i + 5 + len]) continue;
		if (ans) memcpy(ans, out + i + 5, (size_t)len);
		return len + 1;
	}
	return 0;
}
static int stat_first, stat_again, stat_failed, stat_tries;
static int pc(char cmd, const uint8_t *p, int n, uint8_t *ans)
{
	static uint8_t f[1100];
	f[0] = 0xAB; f[1] = 0xCD; f[2] = (uint8_t)cmd; f[3] = (uint8_t)n; f[4] = (uint8_t)(n >> 8); if (n) memcpy(f + 5, p, (size_t)n);
	uint8_t s = 0; for (int i = 2; i < 5 + n; i++) s += f[i]; f[5 + n] = s;
	for (int a = 0; a < 3; a++) {
		out_n = 0; line_h = line_n = 0; stat_tries++;
		send(f, n + 6);
		uint32_t end = line_t[line_n - 1];
		for (uint32_t t0 = tk; tk - t0 < (end - t0) + 1500u * 84000u;) {
			run(84000u);			// 1 ms at a time
			int r = answered((uint8_t)cmd | 0x80, ans);
			if (r) { if (a) stat_again++; else stat_first++; run(2u * 84000u); return r - 1; }
		}
	}
	stat_failed++;
	return -1;
}

int main(int argc, char **argv)
{
	trigger = argc > 1 ? atoi(argv[1]) : 8;		// the FIFO trigger the firmware under test sets (8 to 1.1.1, 4 from 1.1.2)
	paced = argc > 2 ? atoi(argv[2]) : 1;
	irq_after_read = argc > 3 ? atoi(argv[3]) : 1;
	rnd_s = argc > 4 ? (uint32_t)atoi(argv[4]) : 1;
	saved.magic = 0x12345678; strcpy(saved.call, "N7WAV"); saved.dmr_id = 3112345;
	port_init();
	uint8_t a[1100]; int bad = 0;
	// connect and read the settings, as the page does
	int r = pc('I', 0, 0, a); if (r < 26 || (a[24] | a[25] << 8) != (int)sizeof(saved_t)) { printf("no answer to I\n"); return 2; }
	pc('O', 0, 0, a);
	int reads = 0, reads_ok = 0;
	for (uint32_t o = 0; o < sizeof(saved_t); o += 256) { uint32_t n = sizeof(saved_t) - o < 256 ? sizeof(saved_t) - o : 256; uint8_t q[4] = { (uint8_t)o, (uint8_t)(o >> 8), (uint8_t)n, (uint8_t)(n >> 8) }; reads++; if (pc('R', q, 4, a) == (int)n) reads_ok++; }
	int f1 = stat_first, ag1 = stat_again, fl1 = stat_failed, tr1 = stat_tries;
	// send the settings back: 256 bytes a frame
	int writes = 0, writes_ok = 0;
	for (int rep = 0; rep < 20; rep++)
		for (uint32_t o = 4; o < sizeof(saved_t) - 4; o += 256) {
			uint32_t n = sizeof(saved_t) - 4 - o < 256 ? sizeof(saved_t) - 4 - o : 256; static uint8_t w[258];
			w[0] = (uint8_t)o; w[1] = (uint8_t)(o >> 8); memcpy(w + 2, (uint8_t *)&saved + o, n);
			writes++; if (pc('W', w, (int)n + 2, a) == 1 && a[0] == 1) writes_ok++;
		}
	int f2 = stat_first - f1, ag2 = stat_again - ag1, fl2 = stat_failed - fl1, tr2 = stat_tries - tr1;
	// 1 KB parts (zones, repeaters, IDs, the boot picture): 40 of them
	int parts = 0, parts_ok = 0; static uint8_t bk[3 + 1024];
	for (int s = 0; s < 10; s++) for (int part = 0; part < 4; part++) { bk[0] = (uint8_t)s; bk[1] = 0; bk[2] = (uint8_t)part; memset(bk + 3, s + part, 1024); parts++; if (pc('B', bk, sizeof bk, a) == 1 && a[0] == 1) parts_ok++; }
	int f3 = stat_first - f1 - f2, ag3 = stat_again - ag1 - ag2, fl3 = stat_failed - fl1 - fl2, tr3 = stat_tries - tr1 - tr2;
	for (int s = 0; s < 10 && !bad; s++) if (flash[BOOT_IMG_ADDR + 4096u * (uint32_t)s + 3 * 1024] != s + 3) bad = 1;
	printf("  connect + read settings: %d of %d reads answered  (first try %d, after a resend %d, never %d; %d frames sent)\n", reads_ok, reads, f1 - 2 < 0 ? 0 : f1 - 2, ag1, fl1, tr1);
	printf("  send settings (264-byte frames): %d of %d answered  (first try %d, after a resend %d, never %d; %d frames sent)\n", writes_ok, writes, f2, ag2, fl2, tr2);
	printf("  1 KB parts (1033-byte frames):   %d of %d answered  (first try %d, after a resend %d, never %d; %d frames sent)%s\n", parts_ok, parts, f3, ag3, fl3, tr3, parts_ok == parts && bad ? "  DATA WRONG" : "");
	printf("  FIFO overruns %d, PTT gate open during traffic: %d\n", overruns, ptt_hits);
	return (reads_ok == reads && writes_ok == writes && parts_ok == parts && !bad && !stat_again && !overruns) ? 0 : 1;
}
