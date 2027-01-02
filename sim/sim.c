// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32 simulator: the firmware's screens on a PC. Usage: sim "key key ..." out.rgb565
// Keys: 0-9 * # ok back up down p1 p2 sk1 sk2. Writes the 240 x 320 panel as RGB565, little endian.
#include "../src/fmpre.h"
#include "../src/pcread.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "../src/gfx.h"
#include "../src/ui.h"
#include "../src/gps.h"
#include "../src/tonefind.h"
#include "../src/tetra/monitor.h"
#include "../src/fmath.h"
#include "../src/analog.h"
#include "../src/dvmem.h"
#include "../src/phy.h"
#include "../src/same.h"
#include "../src/radio.h"
#include "../src/dvmem.h"
#include "../src/phy.h"
#include "../src/aisrx.h"
#include "../src/widetap.h"
#include "../src/t3.h"
#include "../src/rf.h"
#include "../src/chans.h"
#include "../src/chmode.h"
#include "../src/contacts.h"
#include "../src/settings.h"
#include "../src/p25.h"
#include "../src/nxdn.h"
#include "../src/dpmr.h"
#include "../src/ysf.h"
#include "../src/m17.h"
#include "../src/dmr.h"
#include "../src/aprs.h"
#include "../src/version.h"
#include "../src/ax25.h"
#include "../src/phy.h"
#include "../src/wxtext.h"
extern const uint16_t aprs_txd_ms[];
void gps_power(int on) { (void)on; }
void gps_poll(void) {}

static color_t fb[LCD_H][LCD_W];
static int wx, wy, ww, wh, cx, cy;

void disp_init(void) { memset(fb, 0, sizeof fb); }
void disp_window(int x, int y, int w, int h) { wx = x; wy = y; ww = w; wh = h; cx = x; cy = y; }
// Tests (SIM_FLICKER, issue #74): a pixel that a redraw sets to a colour it had neither before nor after (a clear
// before the text) is one the real panel shows blinking
static color_t fl_before[LCD_H][LCD_W], fl_first[LCD_H][LCD_W];
static uint8_t fl_n[LCD_H][LCD_W];
static int fl_on, fl_keys; static long fl_px, fl_ticks;
static void fl_begin(void) { if (fl_on) { memcpy(fl_before, fb, sizeof fb); memset(fl_n, 0, sizeof fl_n); } }
static void fl_end(void)
{
	if (!fl_on) return;
	long n = 0; int x0 = LCD_W, y0 = LCD_H, x1 = -1, y1 = -1;
	for (int y = 0; y < LCD_H; y++) for (int x = 0; x < LCD_W; x++)
		if (fl_n[y][x] > 1 && fl_first[y][x] != fl_before[y][x] && fl_first[y][x] != fb[y][x]) {
			n++; if (x < x0) x0 = x; if (x > x1) x1 = x; if (y < y0) y0 = y; if (y > y1) y1 = y;
		}
	if (n) { fl_px += n; fl_ticks++; if (fl_on > 1) printf("flicker at x %d-%d y %d-%d: %ld\n", x0 - SAFE_X, x1 - SAFE_X, y0 - SAFE_Y, y1 - SAFE_Y, n); }
}
static void put(color_t c)
{
	if (cx >= 0 && cx < LCD_W && cy >= 0 && cy < LCD_H) {
		if (fl_on) { if (!fl_n[cy][cx]) fl_first[cy][cx] = c; if (fl_n[cy][cx] < 2 && (fl_n[cy][cx] == 0 || c != fl_first[cy][cx])) fl_n[cy][cx]++; }
		fb[cy][cx] = c;
	}
	if (++cx >= wx + ww) { cx = wx; cy++; }
}
void disp_color(color_t c, uint32_t n) { c = gfx_out(c); while (n--) put(c); }
void disp_push(const color_t *px, uint32_t n) { while (n--) put(gfx_out(*px++)); }

static int key_of(const char *s)
{
	static const char *names[K_COUNT] = { "", "0", "1", "2", "3", "4", "5", "6", "7", "8", "9", "*", "#",
		"ok", "back", "up", "down", "p1", "p2", "sk1", "sk2", "ptt" };
	for (int k = 1; k < K_COUNT; k++) if (!strcmp(s, names[k])) return k;
	return 0;
}

int sim_no_roads;

// 1.7 (Eric, PR #157): the RTC stand-in from sim_hw.c
extern uint8_t sim_rtc[7]; extern int sim_rtc_ok;
extern uint16_t sim_rtc_day; extern uint8_t sim_rtc_h, sim_rtc_m, sim_rtc_s; extern int sim_rtc_write_n;
char sim_home_line[80];

// tests: gate:<zone>,<idx>,<digital>,<setcode>,<deccode>,<ctg>,<dtg>,<group>,<selective>,<rxg>,<own>,<canly>,<fmt>
// tune 1 selects the channel first (as a real tune does); 0 changes it behind tune()'s back.
static void gate_apply(const char *t, int tune)
{
	extern p25_state_t p25; extern nxdn_state_t nxdn; extern dpmr_state_t dpmr; extern ysf_state_t ysf; extern m17_state_t m17;
	int z = atoi(t);
	const char *a = strchr(t, ','); int i = a ? atoi(a + 1) : 0;
	const char *b = a ? strchr(a + 1, ',') : 0; int dig = b ? atoi(b + 1) : 0;
	const char *c2 = b ? strchr(b + 1, ',') : 0; int set = c2 ? atoi(c2 + 1) : -1;
	const char *d2 = c2 ? strchr(c2 + 1, ',') : 0; int dec = d2 ? atoi(d2 + 1) : -1;
	const char *e2 = d2 ? strchr(d2 + 1, ',') : 0; int ctg = e2 ? atoi(e2 + 1) : 0;
	const char *f2 = e2 ? strchr(e2 + 1, ',') : 0; int dtg = f2 ? atoi(f2 + 1) : 0;
	const char *g2 = f2 ? strchr(f2 + 1, ',') : 0; int grp = g2 ? atoi(g2 + 1) : 0;
	const char *h2 = g2 ? strchr(g2 + 1, ',') : 0; int sel = h2 ? atoi(h2 + 1) : 0;
	const char *j2 = h2 ? strchr(h2 + 1, ',') : 0; int rxg = j2 ? atoi(j2 + 1) : 0;
	const char *k2 = j2 ? strchr(j2 + 1, ',') : 0; int own = k2 ? atoi(k2 + 1) : 0;
	const char *l2 = k2 ? strchr(k2 + 1, ',') : 0; int canly = l2 ? atoi(l2 + 1) : 0;
	const char *m2 = l2 ? strchr(l2 + 1, ',') : 0; int fmt = m2 ? atoi(m2 + 1) : 1;
	if (tune) radio_select(z, i);
	chan_t c; memset(&c, 0, sizeof c); c.rx = 446000000; c.tx = 446000000; c.wide = 1;
	c.digital = (uint8_t)dig; c.tg = (uint32_t)ctg; c.group = (uint8_t)grp; c.rxg = (uint8_t)rxg;
	if (own) chm_set_own_id(&c, (uint32_t)own);
	if (sel) chm_set_selective(&c, 1);
	if (dig == 7 && set >= 0) chm_set_can_only(&c, canly);
	if (set >= 0) {
		switch (dig) {
		case 3: chm_set_nac_rx(&c, set); break;
		case 2: case 4: chm_set_ran_rx(&c, set); break;
		case 5: chm_set_dpmr_cc(&c, set); break;
		case 6: chm_set_dgid_rx(&c, set); break;
		case 7: chm_set_can(&c, set); break;
		}
	}
	chans_set(z >= 3 ? z - 3 : z, i, &c);	// chans_set takes the user zone (radio.c's zone is 3 + it)
	switch (dig) {
		case 3: p25.nac = dec >= 0 ? dec : 0; p25.group = (uint8_t)grp; p25.tg = (uint16_t)dtg;
			p25.dst = grp ? 3101234 : (dtg ? (uint32_t)dtg : (own ? (uint32_t)own : 3101234)); p25.lc_ok = 1; break;
		case 2: case 4: nxdn.ran = (uint8_t)(dec >= 0 ? dec : 0); nxdn.group = (uint8_t)grp;
			nxdn.dst = (uint16_t)(grp ? dtg : (dtg ? (uint32_t)dtg : (own ? (uint32_t)own : 123456))); nxdn.src = 123456; nxdn.ids = 1; break;
		case 5: dpmr.cc = dec >= 0 ? dec : -1; dpmr.fmt = (uint8_t)fmt;
			dpmr.to = dtg ? dpmr_id_air((uint32_t)dtg) : (own ? dpmr_id_air((uint32_t)own) : 1); dpmr.id = (uint32_t)dtg; break;
		case 6: ysf.dgid = (uint8_t)(dec >= 0 ? dec : 0); break;
		case 7: m17.can = (uint8_t)(dec >= 0 ? dec : 0); break;
	}
	rv.rx = 1; ui_redraw();
	radio_gate_check();	// set gate_why directly, not as a side effect of the redraw
	printf("%d %d|", radio_gate_look(), radio_gate_why());
}

int main(int argc, char **argv)
{
	disp_init();
	settings_load();
#ifndef WASM
	sim_no_roads = getenv("SIM_NO_ROADS") && atoi(getenv("SIM_NO_ROADS"));
	fl_on = getenv("SIM_FLICKER") ? atoi(getenv("SIM_FLICKER")) : 0;
	if (getenv("SIM_DV_OWNER")) dvmem_owner = (uint8_t)atoi(getenv("SIM_DV_OWNER"));	// tests: another owner has the shared RAM
	if (getenv("SIM_POKE")) {	// tests: saved bytes before the first screen, "v0=0,x254=1,x230=3,f=1"
		char pk[512]; strncpy(pk, getenv("SIM_POKE"), sizeof pk - 1); pk[sizeof pk - 1] = 0;
		for (char *t = strtok(pk, ","); t; t = strtok(0, ",")) {
			int i = atoi(t + 1); char *e = strchr(t, '='); if (!e) continue;
			if (t[0] == 'v' && i >= 0 && i < 24) saved.v[i] = (uint8_t)atoi(e + 1);
			if (t[0] == 'x' && i >= 0 && i < 255) saved.x[i] = (uint8_t)atoi(e + 1);
			if (t[0] == 'f') saved.vfo = (uint8_t)atoi(e + 1);		// f=1: the radio starts on the VFO (with the offset and tone poked)
			if (t[0] == 'd') saved.dmr_id = (uint32_t)atol(e + 1);	// d=3136001: the DMR ID (PTT keys up on DMR)
			if (t[0] == 'm' && i >= 0 && i < NMEM) {	// a memory: m3=146520000
				mem_t *m = &saved.mem[i]; memset(m, 0, sizeof *m); sprintf(m->name, "M%d", i); m->rx = m->tx = (uint32_t)atol(e + 1); m->wide = 1; m->used = 1;
			}
		}
	}
#endif
#ifndef WASM
	if (getenv("SIM_TGN")) {	// tests: talk group names, "1:91=My world,2:100=Dispatch" (kind:number=name)
		extern unsigned char *sim_ch_mem(void); int sim_ch_hit(uint32_t, uint32_t);
		static struct { uint32_t key; char name[13]; } e[64]; int n = 0;
		char tg[1024]; strncpy(tg, getenv("SIM_TGN"), sizeof tg - 1); tg[sizeof tg - 1] = 0;
		for (char *t = strtok(tg, ","); t && n < 64; t = strtok(0, ",")) {
			char *c = strchr(t, ':'), *q = strchr(t, '='); if (!c || !q) continue;
			e[n].key = (uint32_t)atoi(t) << 24 | (uint32_t)atol(c + 1); strncpy(e[n].name, q + 1, 12); n++;
		}
		for (int i = 0; i < n; i++) for (int j = i + 1; j < n; j++) if (e[j].key < e[i].key) { __typeof__(e[0]) x = e[i]; e[i] = e[j]; e[j] = x; }
		sim_ch_hit(0xF80000u, 1);
		unsigned char *m = sim_ch_mem() + 46 * 4096;
		memcpy(m, "WXTN", 4); m[4] = (unsigned char)n; m[5] = 0; m[6] = 16; m[7] = 0; memset(m + 8, 0, 8);
		for (int i = 0; i < n; i++) { unsigned char *r = m + 16 + 16 * i; r[0] = (unsigned char)e[i].key; r[1] = (unsigned char)(e[i].key >> 8); r[2] = (unsigned char)(e[i].key >> 16); r[3] = (unsigned char)(e[i].key >> 24); memset(r + 4, 0, 12); memcpy(r + 4, e[i].name, strlen(e[i].name)); }
	}
#endif
	ui_init();
	radio_init();
	ui_redraw();
	{ const char *radio_boot_note(void); void ui_toast(const char *); const char *n = radio_boot_note(); if (n) ui_toast(n); }
#ifdef WAVEX_NORPT
	{ int n = radio_boot_clean();	// a personal build kept clean: its one-time clean-up ran (radio.c)
	  if (n >= 0) {
		static char t[64] = "Repeaters and offsets removed\n";
		char *q = t + 30, d[6]; int k = 0;
		do { d[k++] = (char)('0' + n % 10); n /= 10; } while (n && k < 5);
		while (k) *q++ = d[--k];
		for (const char *w = " channels taken out"; *w;) *q++ = *w++;
		*q = 0;
		void ui_toast(const char *); ui_clean_start(); ui_redraw(); ui_toast(t);
	  } }
#endif
	if (argc > 1) {
		char *buf = strdup(argv[1]);	// (a script of any length: 1023 characters were all that ran before)
		for (char *t = strtok(buf, " "); t; t = strtok(0, " ")) {
			if (!strncmp(t, "fix:", 4)) {
				int lat, lon;
				if (sscanf(t + 4, "%d,%d", &lat, &lon) != 2 ||
				    lat < -9000000 || lat > 9000000 || lon < -18000000 || lon > 18000000) return 2;
				gps.fix = 1;
				gps.lat_e5 = lat;
				gps.lon_e5 = lon;
				continue;
			}
			if (!strcmp(t, "gps") || !strcmp(t, "gps2d")) {	// a fix in New York, ten satellites
				// APRS+: four constellations, GSA with the satellites of the fix (gps2d: a poor 2D fix)
				int d2 = !strcmp(t, "gps2d");
				const char *n[] = {
					d2 ? "$GNGGA,083015.00,4042.7680,N,07400.3600,W,1,03,6.8,,M,,,,*00" : "$GNGGA,083015.00,4042.7680,N,07400.3600,W,1,11,0.9,184.0,M,,,,*00",
					d2 ? "$GNGSA,A,2,02,13,18,,,,,,,,,,9.9,6.8,1.0,1*00" : "$GNGSA,A,3,02,05,07,13,18,24,,,,,,,1.5,0.9,1.2,1*00",
					d2 ? "$GNGSA,A,2,,,,,,,,,,,,,9.9,6.8,1.0,3*00" : "$GNGSA,A,3,04,11,19,,,,,,,,,,1.5,0.9,1.2,3*00",
					d2 ? "$GNGSA,A,2,,,,,,,,,,,,,9.9,6.8,1.0,4*00" : "$GNGSA,A,3,21,27,,,,,,,,,,,1.5,0.9,1.2,4*00",
					"$GPGSV,2,1,08,02,65,045,42,05,40,120,38,07,22,200,31,09,12,300,18*00",
					"$GPGSV,2,2,08,13,70,250,44,18,55,160,40,24,35,010,33,29,15,270,*00",
					"$GLGSV,1,1,03,68,48,310,29,77,25,085,21,83,09,190,*00",
					"$GAGSV,1,1,04,04,58,205,39,11,33,060,35,19,27,335,30,36,06,140,14*00",
					"$BDGSV,1,1,03,21,44,275,36,27,19,115,27,30,07,020,*00",
					"$GNRMC,083015.00,A,4042.7680,N,07400.3600,W,0.0,0.0,061226,,,A*00" };
				for (unsigned i = 0; i < sizeof n / sizeof n[0]; i++) {	// checksums filled in here
					char line[128]; strcpy(line, n[i]);
					unsigned char x = 0; char *p = line + 1; while (*p != '*') x ^= (unsigned char)*p++;
					sprintf(p, "*%02X\r\n", x);
					for (char *q = line; *q; q++) gps_byte(*q);
				}
				rv.battery = 84; rv.battery_mv = 8120;
				ui_tick(1000); ui_redraw(); continue;
			}
			if (!strcmp(t, "gpsmove")) {	// APRS+: under way, 12.4 knots on 228
				const char *l = "$GNRMC,083016.00,A,4042.7680,N,07400.3600,W,12.4,228.0,061226,,,A*00"; char b[100]; unsigned char x = 0; for (const char *q = l + 1; *q != '*'; q++) x ^= (unsigned char)*q;
				sprintf(b, "%.*s*%02X\r\n", (int)(strchr(l, '*') - l), l, x); for (char *q = b; *q; q++) gps_byte(*q);
				ui_tick(1000); ui_redraw(); continue;
			}
			if (!strncmp(t, "gpslost:", 8)) {	// APRS+: the fix lost so many seconds ago
				const char *l = "$GNRMC,083016.00,V,,,,,,,061226,,,N*6E\r\n"; for (const char *q = l; *q; q++) gps_byte(*q);
				gps_tick((uint32_t)atoi(t + 8) * 1000u); ui_tick(1000); ui_redraw(); continue;
			}
			if (!strncmp(t, "run:", 4)) { gps_tick((uint32_t)atoi(t + 4) * 1000u); ui_tick(1000); ui_redraw(); continue; }	// so many seconds pass (the clock runs by itself)
			if (!strncmp(t, "utc:", 4) && strlen(t) == 16) {	// utc:YYMMDDhhmmss, the clock set (satellites)
				int v[6]; for (int i = 0; i < 6; i++) v[i] = (t[4 + 2 * i] - '0') * 10 + t[5 + 2 * i] - '0';
				gps.year = (uint8_t)v[0]; gps.month = (uint8_t)v[1]; gps.day = (uint8_t)v[2]; gps.hour = (uint8_t)v[3]; gps.minute = (uint8_t)v[4]; gps.second = (uint8_t)v[5];
				gps.have_time = gps.tod_ok = 1; gps.time_src = GPS_TIME_HAND; ui_tick(1000); ui_redraw(); continue;
			}
			if (!strncmp(t, "rtc:", 4)) {	// tests: the RTC's 7 registers, hex (sec min hour day-lo day-hi control valid)
				for (int i = 0; i < 7; i++) { char h[3] = { t[4 + 2 * i], t[5 + 2 * i], 0 }; sim_rtc[i] = (uint8_t)strtol(h, 0, 16); }
				sim_rtc_ok = 1; continue;
			}
			if (!strcmp(t, "rtcok:0")) { sim_rtc_ok = 0; continue; }	// tests: no battery clock
			if (!strcmp(t, "rtcw")) { printf("%u %u %u %u %d|", (unsigned)sim_rtc_day, (unsigned)sim_rtc_h, (unsigned)sim_rtc_m, (unsigned)sim_rtc_s, sim_rtc_write_n); continue; }	// tests: the last board_rtc_write
			if (!strcmp(t, "rtcseed")) { printf("%d|", ui_seed_rtc_local(sim_rtc)); ui_redraw(); continue; }	// tests: the power-on RTC seed
			if (!strcmp(t, "rtcdump")) { printf("%02X%02X%02X%02X%02X%02X%02X %d|", sim_rtc[0], sim_rtc[1], sim_rtc[2], sim_rtc[3], sim_rtc[4], sim_rtc[5], sim_rtc[6], sim_rtc_ok); continue; }
			if (!strcmp(t, "rtcinfo")) { printf("src=%d %02u:%02u:%02u %u-%02u-%02u|", (int)gps.time_src, gps.hour, gps.minute, gps.second, 2000u + gps.year, gps.month, gps.day); continue; }	// tests: the clock source and UTC
			if (!strncmp(t, "ticks:", 6)) { for (int n = atoi(t + 6); n > 0; n--) ui_tick(1); ui_tick(1000); ui_redraw(); continue; }	// so many turns of the main loop (the pass search)
			if (!strncmp(t, "tone:", 5) || !strncmp(t, "dcs:", 4)) {	// what the Tone app would hear: tone:885 (0.1 Hz), dcs:023
				static int16_t b[256]; int c = t[0] == 't'; double hz = atoi(t + 5) / 10.0; uint32_t w = tonefind_dcs_word((uint16_t)strtol(t + 4, 0, 8));
				if (rf.section == 'A') w ^= 0x7FFFFF;	// the classic section's discriminator is the other way up
				for (int i = 0; i < 8000 * 5 / 2; i++) {
					b[i & 255] = (int16_t)(c ? 1200 * m_sin(6.283185307 * hz * i / 8000.0) + rand() % 4000 - 2000 : ((w >> ((int)(i * 134.4 / 8000.0) % 23) & 1) ? 1200 : -1200) + rand() % 800 - 400);
					if ((i & 255) == 255) tonefind_samples(b, 256);
				}
				ui_tick(300); ui_redraw(); continue;
			}
			if (!strncmp(t, "heard:", 6)) { extern an_heard_t an_heard; strncpy(an_heard.cw, t + 6, sizeof an_heard.cw - 1); for (char *q = an_heard.cw; *q; q++) if (*q == '_') *q = ' '; an_heard.seq++; ui_tick(400); ui_redraw(); continue; }	// tests: what the Morse decoder heard (_ for a space)
			if (!strcmp(t, "clearheard")) { an_clear(); ui_redraw(); continue; }	// clear Signals and return to Home
			if (!strncmp(t, "mdc:", 4)) { extern an_heard_t an_heard; an_heard.mdc_unit = (uint16_t)strtol(t + 4, 0, 16); an_heard.mdc_op = 0x01; an_heard.mdc_arg = 0x80; an_heard.mdc_count++; an_heard.seq++; continue; }	// tests: a synthetic MDC-1200 PTT ID heard (Home shows it on FM)
			if (!strncmp(t, "same:", 5)) {	// tests: a SAME header heard three times on NOAA WX1 (_ for a space)
				static char h[260]; static int16_t au[8000 * 6]; strncpy(h, t + 5, sizeof h - 1); for (char *q = h; *q; q++) if (*q == '_') *q = ' ';
				radio_select(0, 4); for (int ms = 0; ms < 300; ms += 10) { radio_tick(10); ui_tick(10); }
				for (int c = 0; c < 3; c++) { int n = same_modulate(h, 8000, au, 8000 * 5); for (int i = n; i < n + 8000; i++) au[i] = 0; same_samples(au, n + 8000); }
				for (int ms = 0; ms < 500; ms += 10) { radio_tick(10); ui_tick(10); }
				ui_redraw(); continue;
			}
			if (!strncmp(t, "samequiet:", 10)) {	// tests: so many seconds of silence on the SAME decoder (its clock runs, nothing is heard)
				static int16_t z[8000]; memset(z, 0, sizeof z); for (int s = atoi(t + 10); s > 0; s--) same_samples(z, 8000);
				ui_redraw(); continue;
			}
			if (!strncmp(t, "ysfch:", 6)) {	// tests: a YSF channel "name,Hz,talk group (DG-ID)" in a zone of your own, selected
				char nm[16] = ""; unsigned hz = 0, tg = 0; sscanf(t + 6, "%15[^,],%u,%u", nm, &hz, &tg);
				int z = chans_zones() ? 0 : chans_new_zone("YSF");
				chan_t c; memset(&c, 0, sizeof c); strncpy(c.name, nm, 14); c.rx = c.tx = hz; c.digital = 6; c.wide = 1; c.tg = tg; c.cc = 1; c.ts = 1; c.group = 1;
				chans_add(z, -1, &c); radio_select(3 + z, chans_zone_len(z) - 1); continue;
			}
			if (!strncmp(t, "bchand:", 7)) {	// tests: side B a DMR channel "name,hz,talk group"
				uint32_t hz = 0, tg = 0; sscanf(t + 7, "%u,%u", &hz, &tg);
				int z = chans_zones() ? 0 : chans_new_zone("BDMR");
				chan_t c; memset(&c, 0, sizeof c); strncpy(c.name, "BDMR", 14); c.rx = c.tx = hz; c.digital = 1; c.wide = 1; c.tg = tg; c.cc = 1; c.ts = 1; c.group = 1;
				chans_add(z, -1, &c); radio_set_b_side(0, 3 + z, chans_zone_len(z) - 1, 0, 0); ui_redraw(); continue;
			}
			if (!strncmp(t, "chadd:", 6)) {	// tests: a channel of your own "name,Hz,digital,am", selected
				char nm[16] = ""; unsigned hz = 0; int dig = 0, am = 0;
				sscanf(t + 6, "%15[^,],%u,%d,%d", nm, &hz, &dig, &am);
				int z = chans_zones() ? 0 : chans_new_zone("T");
				chan_t c; memset(&c, 0, sizeof c); strncpy(c.name, nm, 14); c.rx = c.tx = hz; c.digital = (int16_t)dig; c.am = (uint8_t)am; c.wide = 1;
				chans_add(z, -1, &c); radio_select(3 + z, chans_zone_len(z) - 1); continue;
			}
			if (!strncmp(t, "sel:", 4)) { int z = 0, i = 0; sscanf(t + 4, "%d,%d", &z, &i); radio_select(3 + z, i); continue; }	// tests: channel i of your zone z
			if (!strncmp(t, "xs:", 3)) { int i = 0, v = 0; sscanf(t + 3, "%d,%d", &i, &v); if (i >= 0 && i < (int)sizeof saved.x) saved.x[i] = (uint8_t)v; continue; }	// tests: a byte of saved.x
			if (!strncmp(t, "dgtype:", 7)) { radio_dgid_typed(atoi(t + 7)); continue; }	// tests: a DG-ID typed in Reflectors
			if (!strcmp(t, "dgid")) { int f, d = radio_dgid_sent(&f); printf("%d %d %d|", d, f, radio_dgid_cmd()); continue; }	// tests: the DG-ID sent, from where, a command's
			if (!strncmp(t, "vfo:", 4)) { radio_vfo((uint32_t)atol(t + 4)); ui_redraw(); continue; }	// tests: the VFO on a frequency, Hz
			if (!strcmp(t, "vfodcs")) { radio_vfo(146520000); radio_set_tone(0x8000 | 023); radio_set_rtone(0x8000 | 023); ui_redraw(); continue; }	// the VFO with DCS 023, for ARTS
			if (!strncmp(t, "bchan:", 6)) {	// tests: side B an FM channel on hz with receive tone/code rtone (0 none)
				uint32_t hz = 0; uint16_t rt = 0; sscanf(t + 6, "%u,%hu", &hz, &rt);
				int z = chans_zones() ? 0 : chans_new_zone("TONE");
				chan_t c; memset(&c, 0, sizeof c); strncpy(c.name, "TONEB", 14); c.rx = c.tx = hz; c.wide = 1; c.rx_tone = rt;
				chans_add(z, -1, &c); radio_set_b_side(0, 3 + z, chans_zone_len(z) - 1, 0, 0); ui_redraw(); continue;
			}
			if (!strcmp(t, "logo")) { void boot_logo(void); void boot_jingle(int, int); boot_logo(); boot_jingle(0, 1); continue; }
			if (!strncmp(t, "sig:", 4)) { void sim_sig(char k); sim_sig(t[4]); continue; }
			if (!strncmp(t, "gpswalk:", 8) || !strncmp(t, "gpsstill:", 9)) {	// EA7JRS: so many seconds walking NE at 4.3 km/h (the module's course wandering) or standing still near New York, a fix a second
				static double la = 40.7128, lo = -74.006; static unsigned rs = 7; int walk = t[3] == 'w', n = atoi(strchr(t, ':') + 1);
				for (int i = 0; i < n; i++) {
					if (walk) { la += 0.0000076; lo += 0.0000100; }
					rs = rs * 1103515245u + 12345u; double nla = la + ((int)(rs >> 16) % 5 - 2) * 0.000005; rs = rs * 1103515245u + 12345u; double nlo = lo + ((int)(rs >> 16) % 5 - 2) * 0.000005;
					int crs = walk ? (45 + (int)(rs >> 20) % 121 - 60 + 360) % 360 : 0;
					double ala = nla, alo = -nlo; char g[120], b[130]; unsigned char x = 0;
					sprintf(g, "GNRMC,083016.00,A,%02d%07.4f,N,%03d%07.4f,W,%.1f,%d.0,061226,,,A", (int)ala, (ala - (int)ala) * 60, (int)alo, (alo - (int)alo) * 60, walk ? 2.3 : 0.0, crs);
					for (char *q = g; *q; q++) x ^= (unsigned char)*q;
					sprintf(b, "$%s*%02X\r\n", g, x); for (char *q = b; *q; q++) gps_byte(*q);
					x = 0; sprintf(g, "GNGGA,083016.00,%02d%07.4f,N,%03d%07.4f,W,1,10,1.2,20.0,M,,,,", (int)ala, (ala - (int)ala) * 60, (int)alo, (alo - (int)alo) * 60);
					for (char *q = g; *q; q++) x ^= (unsigned char)*q;
					sprintf(b, "$%s*%02X\r\n", g, x); for (char *q = b; *q; q++) gps_byte(*q);
					gps_tick(1000);
				}
				ui_tick(1000); ui_redraw(); continue;
			}
			if (!strncmp(t, "c4fm:", 5)) {	// EA7JRS: a Yaesu radio's GPS heard in C4FM: c4fm:CALL,lat,lon (degrees)
				char cl[12] = { 0 }; double la = 0, lo = 0; sscanf(t + 5, "%11[^,],%lf,%lf", cl, &la, &lo);
				void aprs_heard_c4fm(const char *, int32_t, int32_t, const char *); aprs_heard_c4fm(cl, (int32_t)(la * 1e5), (int32_t)(lo * 1e5), "FT5D"); ui_tick(400); ui_redraw(); continue;
			}
			if (!strncmp(t, "open:", 5)) { void ui_demo_open(int); ui_demo_open(atoi(t + 5)); continue; }	// an app by its tile
			if (!strcmp(t, "cbmod")) { extern uint8_t sim_cb_bits; printf("cb=%s%s am=%d|", (sim_cb_bits & 1) ? "FM" : "AM", (sim_cb_bits & 2) ? "+UK" : "", rv.am); continue; }	// EA7JRS: tests: CB radio's AM / FM, and the mode the card shows
			if (!strcmp(t, "nap")) { extern int sim_nap; printf("%d|", sim_nap); continue; }	// tests: the battery saver asleep (1) or awake (0)
			if (!strcmp(t, "mycall")) { strcpy(saved.call, "N0CALL"); saved.ssid = 9; continue; }	// APRS+: a callsign for the APRS demo
			if (!strcmp(t, "aprsdemo")) {	// APRS+: APRS stations, a message and an object, as if heard
				void aprs_inject(const char *tnc2, int kind);
				static const char *const demo[] = {
					"EA7URC-3>APMI06,WIDE2-1:!4045.12NS07357.80W#PHG5130 Digipeater W3",
					"K2ABC-9>APDR16,EA7URC-3*,WIDE2-1:=4048.30N/07402.10W>210/045/A=000312 APRSdroid",
					"W2XYZ-7>T2SP0W,WIDE1-1:`c0ol!O[/>Monitoring 145.500=",
					"N2WX>APRS:!4038.50N/07410.20W_220/004g010t068r000p000P000h55b10132WX station",
					"K2ABC-9>APDR16,WIDE1-1::N0CALL-9 :Hello from APRSdroid, are you around?{12",
					"N2OEM>APDW17,WIDE2-1:;EOC      *101830z4041.00N/07359.00Wo Emergency Ops Center",
					"KD2FX-5>APZWVX,WIDE1-1:=4044.00N/07355.00W[FX.25 test",
				};
				for (unsigned i = 0; i < sizeof demo / sizeof demo[0]; i++) { aprs_inject(demo[i], i == 6 ? 1 : i == 3 ? 2 : 0); for (int ms = 0; ms < 200; ms += 10) { radio_tick(10); ui_tick(10); } }
				continue;
			}
			if (!strcmp(t, "aprsenv") && getenv("SIM_APRS")) {	// pictures: your own APRS lines, SIM_APRS="line|line|..."
				void aprs_inject(const char *tnc2, int kind);
				static char ev[2048]; strncpy(ev, getenv("SIM_APRS"), sizeof ev - 1);
				for (char *l = ev, *e; l && *l; l = e) {
					e = strchr(l, '|'); if (e) *e++ = 0;
					aprs_inject(l, 0); for (int ms = 0; ms < 200; ms += 10) { radio_tick(10); ui_tick(10); }
				}
				continue;
			}
			if (!strcmp(t, "aprsemerg")) { void aprs_inject(const char *, int); aprs_inject("EA7SOS-9>APZWVX:=4046.00N/07358.00W>EMERGENCY accident", 0); for (int ms = 0; ms < 300; ms += 10) { radio_tick(10); ui_tick(10); } continue; }
			if (!strcmp(t, "banner")) { void ui_demo_banner(void); ui_demo_banner(); continue; }
			if (!strcmp(t, "holdback")) { ui_key_raw(K_BACK); for (int ms = 0; ms < 1600; ms += 10) ui_tick(10); ui_key_raw(0); continue; }
			if (!strncmp(t, "hold:", 5)) {	// a key held for 0.9 s, then let go: hold:sk1
				int hk = key_of(t + 5);
				ui_key_raw(hk); ui_key(hk);
				for (int ms = 0; ms < 900; ms += 10) { radio_tick(10); ui_tick(10); }
				ui_key_raw(0);
				for (int ms = 0; ms < 100; ms += 10) { radio_tick(10); ui_tick(10); }
				continue;
			}
			if (!strncmp(t, "down:", 5)) { int hk = key_of(t + 5); ui_key_raw(hk); ui_key(hk); continue; }	// tests: press and hold (no release)
			if (!strcmp(t, "rel")) { ui_key_raw(0); continue; }	// tests: let go
			if (!strncmp(t, "tap:", 4)) {	// a short press and release (the keys that act on release): tap:*
				int tk = key_of(t + 4);
				ui_key_raw(tk); ui_key(tk);
				for (int ms = 0; ms < 100; ms += 10) { radio_tick(10); ui_tick(10); }
				ui_key_raw(0);
				for (int ms = 0; ms < 100; ms += 10) { radio_tick(10); ui_tick(10); }
				continue;
			}
			if (!strncmp(t, "vfomode:", 8)) { radio_set_dmr(atoi(t + 8), 1, 1, 0); ui_redraw(); continue; }	// 1.5: tests: the VFO's mode (3 P25)
			if (!strcmp(t, "p25systems")) {
				const uint32_t systems[] = { 146520000, 146700000 };
				radio_trunk_systems(systems, 2);
				continue;
			}
			if (!strcmp(t, "p25grant")) {	// one decoded control block with a voice grant and an alternate channel
				p25t.seen = 1; p25t.tsbks++; p25t.grants++; p25t.alt[0] = 146700000;
				p25t.g[p25t.g_head % 8].hz = 146600000; p25t.g[p25t.g_head % 8].tg = 42; p25t.g_head++;
				continue;
			}
			if (!strcmp(t, "p25state")) {
				uint32_t sim_tuned_hz(void);
				printf("%d %u %u %u %d|", radio_trunking(), (unsigned)sim_tuned_hz(), (unsigned)p25t.tsbks,
				       (unsigned)(p25t.g_head - p25t.g_tail), radio_trunk_cc_lost());
				continue;
			}
			if (!strncmp(t, "p25enc:", 7)) { extern p25_state_t p25; p25.alg = (uint8_t)atoi(t + 7); p25.es_ok++; continue; }	// 1.5: tests: the call's encryption sync heard (128 clear)
			if (!strcmp(t, "p25prot")) {	// tests: a protected call (link control), then p25_rx_reset as on a new frequency
				p25.prot = 1; p25.es_ok = 0; p25_rx_reset(); printf("%d %d|", p25.prot, p25_encrypted()); continue;
			}
			if (!strcmp(t, "why")) { printf("%s|", radio_tx_why()); continue; }	// tests: why the last PTT was refused
			if (!strncmp(t, "dvo:", 4)) { char nm[16]; int at = 0; const char *atp = strchr(t + 4, '@');
			if (atp) { size_t k = (size_t)(atp - (t + 4)); if (k > 15) k = 15; memcpy(nm, t + 4, k); nm[k] = 0; at = atoi(atp + 1); }
			else { strncpy(nm, t + 4, 15); nm[15] = 0; }
			int o = !strcmp(nm, "none") ? DV_NONE : !strcmp(nm, "m17") ? DV_M17 : !strcmp(nm, "dstar") ? DV_DSTAR : !strcmp(nm, "p25") ? DV_P25 : !strcmp(nm, "tetra") ? DV_TETRA : !strcmp(nm, "ysflist") ? DV_YSFLIST : -1;
			if (o >= 0) { while (at-- > 0) ui_tick(1); dvmem_owner = (uint8_t)o; } continue; }
		if (!strncmp(t, "wopen:", 6)) { char nm[16]; strncpy(nm, t + 6, 15); nm[15] = 0;
			int o = !strcmp(nm, "none") ? DV_NONE : !strcmp(nm, "m17") ? DV_M17 : !strcmp(nm, "dstar") ? DV_DSTAR : !strcmp(nm, "p25") ? DV_P25 : !strcmp(nm, "tetra") ? DV_TETRA : !strcmp(nm, "ysflist") ? DV_YSFLIST : -1;
			if (o >= 0) dvmem_owner = (uint8_t)o;
			extern void wiresx_open(void); wiresx_open(); printf("%u|", (unsigned)dvmem_owner); continue; }
		if (!strcmp(t, "wxd")) { extern int wx_list_draws; printf("%d|", wx_list_draws); continue; }
		if (!strcmp(t, "dvr")) { unsigned sum = 0; for (unsigned i = 0; i < sizeof(ysf_wx_list_t); i++) sum += ((volatile uint8_t *)dvmem)[i]; printf("%u %u|", (unsigned)dvmem_owner, sum); continue; }
		if (!strcmp(t, "txst")) { printf("%d|", rv.tx); continue; }	// 1.5: tests: transmitting (1) or not
			if (!strcmp(t, "pttb")) { extern int pttb_hold; printf("%d %d|", pttb_hold, radio_on_b()); continue; }	// tests: the side-B hold flag and the receiver side (B in use)
			if (!strcmp(t, "trunkptt")) { int ok = radio_ptt(1); printf("%d|%s|", ok, radio_tx_why()); radio_ptt(0); continue; }	// tests: a transmit road with trunking on
			if (!strcmp(t, "trunktext")) { int ok = radio_text_send("test"); printf("%d|%s|", ok, radio_tx_why()); continue; } // tests: a text road
			if (!strcmp(t, "trunkcall")) { int ok = radio_call_signal(saved.dmr_id, 'L'); printf("%d|%s|", ok, radio_tx_why()); continue; }	// tests: a call alert road
			if (!strcmp(t, "trunkpos")) { int ok = radio_share_position(); printf("%d|%s|", ok, radio_tx_why()); continue; }	// tests: a Share GPS position road
			if (!strcmp(t, "trunkgw")) { int ok = radio_gw_send("N0CALL", 2321234); printf("%d|%s|", ok, radio_tx_why()); continue; }	// tests: a gateway-command road
			if (!strcmp(t, "trunkbeacon")) { printf("%s|", radio_beacon()); continue; }	// tests: an APRS beacon road
			if (!strncmp(t, "rfreg:", 6)) { printf("%u|", (unsigned)rf_reg((uint8_t)strtol(t + 6, 0, 0))); continue; }	// tests: a chip register the finder may have touched
			if (!strcmp(t, "emerg")) { void aprs_emergency(int); aprs_emergency(1); continue; }	// tests: the emergency beacon armed
			if (!strcmp(t, "tfltok")) { extern uint32_t t3_filter_now(void); printf("%d|", radio_trunk_filter_tg() == t3_filter_now()); continue; }	// tests: the engine's filter equals the row's
			if (!strcmp(t, "learn")) { extern int t3_learned_n(void); printf("%d|", t3_learned_n()); continue; }	// tests: learned[] after a mode change
			if (!strcmp(t, "captune")) { extern int t3_cap_tuned_now(void); printf("%d|", t3_cap_tuned_now()); continue; }	// tests: the CP/XPT repeater the listener is camped on
			if (!strcmp(t, "barriers")) {			// tests: the last barriers in the transmit primitives
				extern uint32_t sim_tx_on_n;
				extern int wxtext_chunk(uint8_t out[36]);
				uint32_t before = sim_tx_on_n; uint32_t hz = 146520000u;
				rf_tx_on(hz, 1, 1, 0, 0, 0);
				phy_tx_begin(hz, 1, 1800, 0x5F, wxtext_chunk, 0);
				dmr_send_text(hz, 1, 9, 1, 1234567, "test");
				dmr_send_position(hz, 1, 310999, 1234567, 40000000, -74000000);
				dmr_send_sig(hz, 1, 2321234, 1234567, 'E');
				printf("%u|", sim_tx_on_n - before);
				continue;
			}
			if (!strcmp(t, "txst")) { printf("%d|", rv.tx); continue; }	// 1.5: tests: transmitting (1) or not
			if (!strcmp(t, "txcount")) { extern uint32_t sim_tx_on_n, sim_tx_off_n; printf("%u/%u|", sim_tx_on_n, sim_tx_off_n); sim_tx_on_n = sim_tx_off_n = 0; continue; }	// 1.8: tests: key-ups since the last read, then reset
			if (!strncmp(t, "vox:", 4)) {	// 1.5: tests: the mic level VOX reads (ADC channel 1), vox:<level>:<ms>, 10 ms ticks
				extern int sim_mic_adc; sim_mic_adc = atoi(t + 4); const char *c = strchr(t + 4, ':');
				for (int ms = c ? atoi(c + 1) : 0; ms > 0; ms -= 10) { radio_tick(10); ui_tick(10); }
				continue;
			}
			if (!strcmp(t, "route")) { extern int sim_route; printf("%d|", sim_route); continue; }	// 1.5: tests: the decoders' route (1) or the mic's (0)
			if (!strcmp(t, "phyoff")) { extern int sim_phy_off_asks; printf("%d|", sim_phy_off_asks); sim_phy_off_asks = 0; continue; }	// 1.5: phy_busy() asked with it off
			if (!strcmp(t, "aprshz")) { printf("%u|", (unsigned)radio_aprs_hz()); continue; }	// 1.5.1: tests: the APRS frequency in use
			if (!strcmp(t, "qset")) { extern void ui_test_quick(void); ui_test_quick(); continue; }	// tests: Quick settings from this screen
			if (!strcmp(t, "qback")) { extern void ui_test_qs_back(void); ui_test_qs_back(); continue; }	// tests: back out of Quick settings
			if (!strncmp(t, "sk2v:", 5)) { extern void ui_test_sk2(int); ui_test_sk2(atoi(t + 5)); continue; }	// tests: SK2 key action v on this screen
			if (!strcmp(t, "scr")) { extern void ui_test_screen(int *, int *); int s, a; ui_test_screen(&s, &a); printf("%d %d|", s, a); continue; }	// tests: screen and app id
			if (!strcmp(t, "rstate")) { extern int radio_test_force_fm(void), radio_test_dec_mask(void), rf_counter_on(void), radio_test_ssdv_baud(void), radio_test_scope_on(void); extern uint32_t radio_test_call_target(void); printf("%u %d %d %d %d %d %u %d|", rv.hz, rv.mode, radio_test_force_fm(), radio_test_dec_mask(), rf_counter_on(), radio_test_ssdv_baud(), radio_test_call_target(), radio_test_scope_on()); continue; }	// tests: receive state an app leave must restore
			if (!strcmp(t, "callin")) { extern void ui_test_call_in(void); ui_test_call_in(); continue; }	// tests: a DMR private call arrives
			if (!strcmp(t, "clrings")) { extern int cl_test_rings; printf("%d|", cl_test_rings); cl_test_rings = 0; continue; }	// tests: ring sounds since the last read
			if (!strncmp(t, "klock:", 6)) { extern void ui_test_key_lock(int); ui_test_key_lock(atoi(t + 6)); continue; }	// tests: lock the keys
			if (!strncmp(t, "vortune:", 8)) { extern void ui_test_vor_tune(int); ui_test_vor_tune(atoi(t + 8)); continue; }	// tests: tune VOR db index i
			if (!strncmp(t, "gwparrot:", 9)) { extern void ui_test_gw_parrot(int); ui_test_gw_parrot(atoi(t + 9)); continue; }	// tests: the gateway parrot target
			if (!strcmp(t, "tonest")) { void ui_demo_tone(int *, int *, int *, unsigned *); int k, i, inv; unsigned v; ui_demo_tone(&k, &i, &inv, &v); printf("%d %d %u %d|", k, i, v, inv); continue; }	// tests: the tone finder's result
			if (!strncmp(t, "rfsec:", 6)) { rf.section = t[6]; continue; }	// tests: which RF section the chip reports
			if (!strcmp(t, "toneswap")) { extern int ui_tone_swap(void); printf("%d|", ui_tone_swap()); continue; }	// tests: the DCS way up in use
			if (!strcmp(t, "toneptt")) { void ui_ptt(int); ui_ptt(1); ui_ptt(0); continue; }	// tests: PTT leaves the Tone app
			if (!strcmp(t, "tonesleep")) { void ui_tone_screen_off(void); ui_tone_screen_off(); continue; }	// tests: screen dark leaves it
			if (!strcmp(t, "tonepc")) { void ui_tone_pc_write(void); ui_tone_pc_write(); continue; }	// tests: a cable write leaves it
			if (!strcmp(t, "tunes")) { extern int sim_tunes; printf("%d|", sim_tunes); continue; }	// tests: receiver retunes
			if (!strncmp(t, "knob:", 5)) { void ui_knob_n(int); ui_knob_n(atoi(t + 5)); printf("%u|", (unsigned)rv.hz); continue; }	// tests: n queued channel-knob clicks
			if (!strcmp(t, "zcard")) { int ui_demo_zcard(void); printf("%d|", ui_demo_zcard()); continue; }	// tests: Zone name row and whether its line shows
			if (!strcmp(t, "peak")) { int ui_demo_peak(void); printf("%d|", ui_demo_peak()); continue; }	// tests: the S-meter's held peak
			if (!strcmp(t, "huntstep")) { uint32_t ui_demo_hunt_step(void); printf("%u|", (unsigned)ui_demo_hunt_step()); continue; }	// tests: Hunt's coarse step
			if (!strncmp(t, "hunthz:", 7)) { uint32_t ui_demo_hunt_center(int); printf("%u|", (unsigned)ui_demo_hunt_center(atoi(t + 7))); continue; }	// tests: a Hunt window's centre
			if (!strcmp(t, "huntst")) { uint32_t ui_demo_hunt_found(void); int ui_demo_hunt_best(void); printf("%u %d|", (unsigned)ui_demo_hunt_found(), ui_demo_hunt_best()); continue; }	// tests: Hunt's result so far
			if (!strcmp(t, "text")) { const char *ui_demo_text(void); printf("%s|", ui_demo_text()); continue; }	// tests: the text being composed
			if (!strncmp(t, "beaconset:", 10)) { void ui_demo_beacon_set(int); ui_demo_beacon_set(atoi(t + 10)); continue; }	// tests: a stored beacon index
			if (!strncmp(t, "beaconstep:", 11)) { int ui_demo_beacon_step(int); printf("%d|", ui_demo_beacon_step(atoi(t + 11))); continue; }	// tests: Setup's walk, both ways
			if (!strcmp(t, "beaconlabel")) { const char *ui_demo_beacon_label(void); printf("%s|", ui_demo_beacon_label()); continue; }	// tests: the beacon label shown
			if (!strncmp(t, "aprsm17:", 8)) { extern void aprs_heard_m17(const char *, int32_t, int32_t, int, int, int, int, const char *); aprs_heard_m17("N7WAV", 40000000, -74000000, 1, 90, 30, 100, "M17 test"); continue; }	// tests: an M17 GNSS position
			if (!strcmp(t, "aprslist")) { extern void ui_aprs_list(void); ui_aprs_list(); continue; }	// tests: the APRS stations heard
			if (!strcmp(t, "txbits")) {	// tests: the frame's bits all go out before aprs_send_raw returns
				uint8_t f[330], g[330], bits[660];
				int n = ax25_from_tnc2("EA7JRS-9>APZWVX:=3638.04N/00609.62W>090/027", f, sizeof f);
				int lead = aprs_txd_ms[aprs_cfg.txd < N_TXD ? aprs_cfg.txd : 1] * 3 / 20;
				memcpy(g, f, (size_t)n);
				int total = ax25_tx_bits(g, n, aprs_cfg.fec, lead, bits, (int)sizeof bits);
				aprs_send_raw(f, n);
				printf("%u/%d|", aprs_tx_bits_sent(), total);
				continue;
			}
			if (!strcmp(t, "aisopen")) { extern void ui_demo_open(int); ui_demo_open(112); continue; }	// tests: Tools > Ships AIS
			if (!strncmp(t, "aisfake:", 8)) { wide_fake_on(atoi(t + 8)); continue; }	// tests: the fake wide tap on/off
			if (!strncmp(t, "aisfeed:", 8)) {	// tests: the samples the fake tap replays (int16 file)
				static int16_t buf[1 << 16]; FILE *f = fopen(t + 8, "rb");
				if (!f) { printf("-1|"); continue; }
				size_t n = fread(buf, sizeof buf[0], sizeof buf / sizeof buf[0], f); fclose(f);
				wide_fake_feed(buf, (int)n); continue;
			}
			if (!strncmp(t, "aisrun:", 7)) { for (int ms = atoi(t + 7); ms > 0; ms -= 10) { radio_tick(10); ui_tick(10); } continue; }	// tests: the AIS app's ticks
			if (!strcmp(t, "aistap")) { extern int ais_running(void); extern unsigned ais_count(void); printf("%s|%d %d %u|", wide_fake_log(), ais_running(), ais_refuse(), ais_count()); continue; }	// tests: the tap order and the receiver
			if (!strcmp(t, "aishz")) { printf("%u|", rv.hz); continue; }	// tests: the frequency in use
			if (!strcmp(t, "aisdirty")) { extern uint8_t dvmem[], dvmem_owner; memset(dvmem, 0xFF, DVMEM_N); dvmem_owner = DV_P25; continue; }	// tests: another receiver's bytes left in the shared RAM
			if (!strncmp(t, "txhz:", 5)) { int h = atoi(t + 5); printf("%s|", tx_policy_ok((uint32_t)h, 0) ? "OK" : rf_tx_why((uint32_t)h, 0)); continue; }
			if (!strcmp(t, "aislist")) { for (unsigned i = 0; i < 16; i++) { const ais_ship_t *k = ais_ship(i); if (!k) break; printf("%u %s %u|", k->m.mmsi, k->m.name[0] ? k->m.name : "-", k->heard); } continue; }	// tests: the list
			if (!strcmp(t, "aisfields")) { const ais_ship_t *k = ais_ship(0); if (!k) { printf("-|\n"); continue; } printf("%u %u %u|\n", k->m.speed_x10, k->m.course_x10, k->m.heading); continue; }	// tests: the first row's motion fields
			if (!strcmp(t, "aisown")) { extern uint8_t dvmem_owner; printf("%u|\n", (unsigned)dvmem_owner); continue; }	// tests: who owns the shared receiver RAM
			if (!strcmp(t, "rfdmr")) { extern int sim_rfdmr_state(int *, uint32_t *); int on; uint32_t hz; sim_rfdmr_state(&on, &hz); printf("%d %u|\n", on, hz); continue; }	// tests: the RF set-up (DMR on/off)
			if (!strncmp(t, "aishot:", 7)) { extern int radio_hotspot(int, uint32_t, int); const char *c = strchr(t + 7, ','); int r = radio_hotspot(atoi(t + 7), c ? (uint32_t)atol(c + 1) : 0, 1); printf("%d|\n", r); continue; }	// tests: the MMDVM hotspot asked for the receiver
			if (!strcmp(t, "aisblock")) {	// tests: every sender refused while the AIS screen is open
				extern uint32_t sim_tx_on_n;
				uint32_t before = sim_tx_on_n;
				int ptt = radio_ptt(1); const char *bc = radio_beacon(); int raw = radio_aprs_raw((const uint8_t *)"x", 1);
				int txt = radio_text_send("x"); int share = radio_share_position(); radio_ptt(0);
				printf("%d|%s|%d|%d|%d|%u\n", ptt, bc, raw, txt, share, sim_tx_on_n - before);
				continue;
			}
			if (!strcmp(t, "tetralock")) {
				extern uint32_t sim_tx_on_n;
				uint32_t before = sim_tx_on_n;
				tetra_view_t *v = tetra_view();
				if (!v) { printf("off|"); continue; }
				int blocked = !radio_ptt(1) && !radio_text_send("test") && !radio_aprs_raw((const uint8_t *)"x", 1)
					&& !strcmp(radio_beacon(), "TETRA receive only") && !tx_policy_ok(146520000, 1);
				radio_tick(1000);
				printf("%d/%d/%d|", v->direct, v->polarity, blocked && !rv.tx && before == sim_tx_on_n);
				continue;
			}
			if (!strcmp(t, "eaikey") || !strncmp(t, "eaikey:", 7)) {	// tests: the emergency beep runs and leaves the radio unkeyed
				int dur = t[6] == ':' ? atoi(t + 7) : 4000;
				rv.hz = 146520000; aprs_cfg.eai_local = 1; aprs_emergency(1);
				extern uint32_t sim_tx_on_n, sim_tx_off_n; sim_tx_on_n = sim_tx_off_n = 0;
				int keyed = 0;
				for (int ms = 0; ms < dur; ms += 100) { radio_tick(100); ui_tick(100); if (rf_transmitting()) keyed++; }
				printf("%u/%u/%d|", sim_tx_on_n, sim_tx_off_n, rf_transmitting());
				aprs_emergency(0);
				for (int ms = 0; ms < 500; ms += 100) { radio_tick(100); ui_tick(100); }
				continue;
			}
			if (!strncmp(t, "myid:", 5)) { saved.dmr_id = (uint32_t)atol(t + 5); continue; }	// 1.6: tests: this radio's DMR ID
			if (!strncmp(t, "dmrtext:", 8)) { extern dmr_msg_t dmr_msgs[]; extern int dmr_nmsg; extern uint32_t dmr_msg_seq; extern uint16_t dmr_clock_min; if (dmr_nmsg < DMR_NMSG) { dmr_msg_t *m = &dmr_msgs[dmr_nmsg++]; memset(m, 0, sizeof *m); m->src = (uint32_t)atol(t + 8); m->dst = saved.dmr_id; m->unread = 1; m->at = dmr_clock_min; strcpy(m->text, "HELLO FROM DMR"); dmr_msg_seq++; } continue; }	// 1.6: tests: a DMR text from that ID (bug 41)
			if (!strncmp(t, "dmrtextg:", 9)) { extern dmr_msg_t dmr_msgs[]; extern int dmr_nmsg; extern uint32_t dmr_msg_seq; extern uint16_t dmr_clock_min; if (dmr_nmsg < DMR_NMSG) { dmr_msg_t *m = &dmr_msgs[dmr_nmsg++]; memset(m, 0, sizeof *m); m->src = 3106789; m->dst = (uint32_t)atol(t + 9); m->group = 1; m->unread = 1; m->at = dmr_clock_min; strcpy(m->text, "HELLO FROM DMR"); dmr_msg_seq++; } continue; }	// tests: a DMR text to a talk group
			if (!strncmp(t, "dmrsending:", 11)) { extern dmr_msg_t dmr_msgs[]; extern int dmr_nmsg; extern uint32_t dmr_msg_seq; extern uint16_t dmr_clock_min; if (dmr_nmsg < DMR_NMSG) { dmr_msg_t *m = &dmr_msgs[dmr_nmsg++]; memset(m, 0, sizeof *m); m->src = saved.dmr_id; m->dst = (uint32_t)atol(t + 11); m->mine = 1; m->st = DMR_ST_SENDING; m->at = dmr_clock_min; strcpy(m->text, "OLD"); dmr_msg_seq++; } continue; }	// tests: a sent text left SENDING (a cut-off one)
			if (!strcmp(t, "dmrcap")) { static const uint8_t h[10] = { 0x43, 0x40, 0x30, 0xA3, 0xC6, 0x2F, 0x4D, 0x61, 0x05, 0x50 }; memcpy(dmr_cap.hdr, h, 10); for (int i = 0; i < 48; i++) dmr_cap.pkt[i] = (uint8_t)(0x45 + i * 7); dmr_cap.n = 60; dmr_cap.shown = 0; for (int j = 0; j < 3; j++) for (int i = 0; i < 10; i++) dmr_cap.csbk[j][i] = (uint8_t)(0xA4 + j * 16 + i); dmr_cap.ncsbk = 3; dmr_cap.seq++; continue; }	// 1.6: tests: Tools > DMR check's raw page, filled (GitHub #75)
			if (!strcmp(t, "callend")) { dmr_call.active = 0; continue; }	// 1.6: tests: the DMR call heard ends
			if (!strcmp(t, "notes")) { int a, b; ui_notes(&a, &b); printf("txt=%d call=%d|", a, b); continue; }	// 1.6: tests: the top bar's TXT and CALL counts
			if (!strcmp(t, "rows")) { int n = ui_ched_n(); for (int i = 0; i < n; i++) { char a[224], b[64]; if (ui_ched_row(i, a, b)) printf("%s=%s|", a, b); } continue; }	// 1.7: tests: the channel editor's rows
			if (!strcmp(t, "ctdump")) { int n = contacts_count(); printf("%d|", n); for (int i = 0; i < n; i++) { contact_t c; if (contacts_get(i, &c)) printf("%s=%u%s|", c.name, c.id, c.priv ? "p" : ""); } continue; }	// 1.7: tests: the DMR contacts
			if (!strcmp(t, "ctstate")) { extern int ui_ct_state(void); printf("%08x|", ui_ct_state()); continue; }	// 1.7: tests: the Contacts page's state
			if (!strcmp(t, "cttoast")) { extern const char *ui_toast_text(void); printf("%s|", ui_toast_text()); continue; }	// tests: the last toast
			if (!strcmp(t, "cwbnote")) { extern const char *ui_cwb_note(void); printf("%s|", ui_cwb_note()); continue; }	// 1.8: tests: the CW beacon page's note
			if (!strcmp(t, "chdump")) { extern void ui_chats_dump(void); ui_chats_dump(); continue; }	// tests: the chats
			if (!strcmp(t, "chstate")) { extern void ui_chats_state(void); ui_chats_state(); continue; }	// tests: the chat open
			if (!strcmp(t, "chrew")) { extern void ui_chats_rew(void); ui_chats_rew(); continue; }	// tests: the drawn seq / the message seq
			if (!strcmp(t, "chvia")) { extern void ui_chats_via(void); ui_chats_via(); continue; }	// tests: the Via line
			if (!strcmp(t, "chmsgs")) { extern void ui_chats_msgs(void); ui_chats_msgs(); continue; }	// tests: the DMR texts kept
			if (!strcmp(t, "chtx")) { extern uint32_t sim_chtx_hz, sim_chtx_dst; extern int sim_chtx_grp, sim_chtx_ts, sim_chtx_cc, sim_chtx_n; printf("%d|%u|%u|%d|%d|%d|", sim_chtx_n, sim_chtx_hz, sim_chtx_dst, sim_chtx_grp, sim_chtx_ts, sim_chtx_cc); continue; }	// tests: the last DMR text sent (hz, dst, group, slot, colour code)
			if (!strncmp(t, "pcw:", 4)) { extern int settings_pc_write; settings_pc_write = atoi(t + 4); continue; }	// tests: a PC session writing the live block
			if (!strcmp(t, "scanon")) { radio_scan(1); continue; }	// tests: start a scan
			if (!strcmp(t, "fmp")) { int n = fmp_count(saved.x + FMP_AT); printf("%d", n); for (int i = 0; i < n; i++) printf(":%d", fmp_get(saved.x + FMP_AT, i)); printf("|"); continue; }	// 1.5.1: the FM presets
			if (!strcmp(t, "hz")) { printf("%u%s|", (unsigned)rv.hz, rv.scan ? "s" : ""); continue; }	// 1.5: tests: the frequency the radio is on (s: scanning)
			if (!strcmp(t, "homehz")) { printf("%s|", ui_home_freq_text()); continue; }	// 1.7: tests: the home frequency line, with the small 10 Hz digits
			if (!strncmp(t, "p25call:", 8)) {	// tests: a P25 group call heard on this talk group
				extern p25_state_t p25; p25.lc_ok = 1; p25.group = 1; p25.tg = (uint16_t)atoi(t + 8); p25.src = 1234567; p25.nac = 0x293; p25.active = 1;
				rv.rx = 1; ui_redraw(); for (int ms = 0; ms < 300; ms += 10) ui_tick(10);
				continue;
			}
			if (!strncmp(t, "gate:", 5)) { gate_apply(t + 5, 1); continue; }
			if (!strncmp(t, "gatedirect:", 11)) { gate_apply(t + 11, 0); continue; }
			if (!strncmp(t, "theme:", 6)) { void ui_demo_theme(int); ui_demo_theme(atoi(t + 6)); continue; }	// pictures: a theme by its number
			if (!strncmp(t, "ssdvair:", 8)) {	// APRS+ (EA7JRS): SSDV packets (a file of 256-byte ones) sent as the APRS LoRa+
				// tracker sends them in FSK (preamble, 2D D4, the packet without its 0x55; 4800 Bd, ramps of about a bit),
				// as the discriminator's 8 kHz audio into the receiver, the app taking them as they come
				void sim_ssdv_air(const char *f); sim_ssdv_air(t + 8); continue;
			}
			if (!strncmp(t, "zone:", 5)) { radio_select(atoi(t + 5), 0); ui_redraw(); continue; }	// EA7JRS: tests: a zone, its first channel
			if (!strncmp(t, "gpsat:", 6)) {	// EA7JRS: a fix at lat,lon (degrees): gpsat:36.53,-6.29
				double la = atof(t + 6), lo = atof(strchr(t, ',') ? strchr(t, ',') + 1 : "0"); char g[120], b[130]; unsigned char x = 0;
				double ala = la < 0 ? -la : la, alo = lo < 0 ? -lo : lo;
				if (la != la || lo != lo || ala > 90.0 || alo > 180.0) { printf("gpsat: latitude -90..90, longitude -180..180\n"); continue; }
				sprintf(g, "GNRMC,083016.00,A,%02d%07.4f,%c,%03d%07.4f,%c,0.0,0.0,061226,,,A", (int)ala, (ala - (int)ala) * 60, la < 0 ? 'S' : 'N', (int)alo, (alo - (int)alo) * 60, lo < 0 ? 'W' : 'E');
				for (char *q = g; *q; q++) x ^= (unsigned char)*q;
				sprintf(b, "$%s*%02X\r\n", g, x); for (char *q = b; *q; q++) gps_byte(*q);
				x = 0; sprintf(g, "GNGGA,083016.00,%02d%07.4f,%c,%03d%07.4f,%c,1,10,0.9,20.0,M,,,,", (int)ala, (ala - (int)ala) * 60, la < 0 ? 'S' : 'N', (int)alo, (alo - (int)alo) * 60, lo < 0 ? 'W' : 'E');
				for (char *q = g; *q; q++) x ^= (unsigned char)*q;
				sprintf(b, "$%s*%02X\r\n", g, x); for (char *q = b; *q; q++) gps_byte(*q);
				ui_tick(1000); radio_tick(10); ui_redraw(); continue;
			}
			if (!strncmp(t, "tz:", 3)) { void ui_demo_tz(int); ui_demo_tz(atoi(t + 3)); continue; }	// pictures: a time zone by its number (6 Eastern)
			if (!strcmp(t, "crash")) { void ui_crash_screen(uint32_t, uint32_t); ui_crash_screen(2, 0x0301ABCDu); continue; }	// what a crash shows
			if (!strcmp(t, "quiet")) { void sim_stations(int n); sim_stations(0); continue; }	// tests: nothing on the air
			if (!strncmp(t, "scankey:", 8)) { extern int sim_scan_from, sim_scan_n; sim_scan_n = 0; sim_scan_from = atoi(t + 8); continue; }	// 1.5 (sim_hw.c)
			if (!strncmp(t, "pcnote:", 7)) {	// pictures: what the PC is doing over the cable (1.3.1), pcnote:w12 r5 s f c
				void ui_pc_note(const char *, uint32_t, uint32_t, int); char k = t[7]; uint32_t v = (uint32_t)atoi(t + 8);
				if (k == 'w') ui_pc_note("writing channels", v, 47, 0); else if (k == 'r') ui_pc_note("reading channels", v, 48, 0);
				else if (k == 'f') ui_pc_note("Channels written", 0, 0, 1); else if (k == 'c') ui_pc_note("Settings saved\nTurn the radio off and on", 0, 0, 1);
				else ui_pc_note("writing settings", 0, 0, 0);
				continue;
			}
			if (!strcmp(t, "dstartx")) { extern char sim_dstar_ur[9], sim_dstar_rpt1[9]; printf("%s|%s|", sim_dstar_rpt1, sim_dstar_ur); continue; }
			if (!strcmp(t, "gwtx")) { extern char sim_m17_dst[10]; extern uint32_t sim_gw_dst; extern int sim_gw_grp; printf("%s|%u%s|", sim_m17_dst, sim_gw_dst, sim_gw_grp ? "" : "p"); continue; }	// tests: the last M17 / TG destination	// tests: the last D-STAR header sent (EA7JRS)
			if (!strcmp(t, "pagedemo")) {	// pictures: made-up FLEX pages in the Pager list (not real traffic)
				void pager_add(uint32_t, uint8_t, uint8_t, uint8_t, const char *);
				pager_add(1234567, 3, 0, 16, "A1 Brandweer Voorbeeldstraat 12 Teststad 12345");
				pager_add(1234568, 3, 0, 16, "Ambulance 17-999 Testlaan 5 Teststad, rit 12345");
				pager_add(1234569, 3, 0, 16, "P 2 Brandmelding Testweg 80 Teststad (voorbeeldbericht, niet echt): rookmelder in kantoorpand, geen slachtoffers bekend, bevestigd door de meldkamer");
				pager_add(1234570, 3, 0, 16, "Test bericht 4");
				for (int ms = 0; ms < 600; ms += 10) { radio_tick(10); ui_tick(10); }
				ui_redraw(); continue;
			}
			if (!strcmp(t, "offs")) { int ui_demo_offs(void); printf("%d|", ui_demo_offs()); continue; }	// tests: the Offset row, as its index
			if (!strcmp(t, "detstate")) { int ui_demo_det(void); printf("%d|", ui_demo_det()); continue; }	// tests: mode detection's index (-1 idle)
			if (!strcmp(t, "trunk")) { int ui_demo_trunk(void); printf("%d|", ui_demo_trunk()); continue; }	// tests: Trunking row, stored row, filter set
			if (!strcmp(t, "conplus")) {							// tests: the Con+ capture (n, mode, follow, raw n, seen, nb, grants, other)
				uint8_t cap[242]; int n = t3_conplus_capture(cap, sizeof cap);
				printf("%d %u %u %u %u %u %u %u|", n, (unsigned)cap[4], (unsigned)cap[5], (unsigned)cap[6],
				       (unsigned)(cap[8] | cap[9] << 8), (unsigned)(cap[10] | cap[11] << 8),
				       (unsigned)(cap[12] | cap[13] << 8), (unsigned)(cap[14] | cap[15] << 8));
				continue;
			}
			if (!strcmp(t, "p25mon")) { printf("%d|", radio_p25_monitoring()); continue; }	// tests: the P25 monitor flag
			if (!strcmp(t, "wxastate")) { int ui_demo_wxa(void); int v = ui_demo_wxa(); printf("%d %d %d|", v & 255, (v >> 8) & 255, (v >> 16) & 1); continue; }	// tests: the screen, the app on it, and whether an alert plays
			if (!strcmp(t, "who")) { printf("%s|", rv.name); continue; }	// tests: the channel the radio is on
#ifdef GALENA_SIM
			if (!strcmp(t, "recentrows")) { void ui_sim_recent(void); ui_sim_recent(); continue; }
			if (!strcmp(t, "nocallers")) { recent_n = 0; continue; }
			if (!strcmp(t, "newcaller")) { recent[0].src = 123; recent[0].hz = 146520000; recent_n = 1; continue; }
			if (!strcmp(t, "dtmfseq")) { an_heard.dtmf_count++; an_heard.seq++; continue; }
#endif
			if (!strcmp(t, "mdchome")) { printf("HOME[%s]|", sim_home_line); continue; }	// tests: the Home info line, MDC included when shown
			if (!strcmp(t, "plannote")) { const char *ui_demo_plan(void); const char *n = ui_demo_plan();
				if (!n) printf("|"); else { for (const char *q = n; *q; q++) putchar(*q == '\n' ? '|' : *q); putchar('|'); }
				continue; }	// tests: the band-plan note, its two lines separated, or none
			if (!strcmp(t, "planfit")) { int ui_demo_plan_w(void); printf("%d|", ui_demo_plan_w()); continue; }	// tests: the widest note line in pixels
			if (!strcmp(t, "lock")) { int ui_key_locked(void); printf("%d|", ui_key_locked()); continue; }	// tests: the keys locked
			if (!strcmp(t, "tg")) { printf("%u/%u|", (unsigned)rv.tg, (unsigned)rv.ts); continue; }	// EA7JRS: tests: the talk group and slot in use
			if (!strcmp(t, "cc")) { printf("%u|", (unsigned)rv.cc); continue; }	// tests: the colour code in use
			if (!strncmp(t, "st:", 3)) {	// EA7JRS: tests: a signal on the air, st:<slot 0-11>,<Hz>,<dBm> (slots past the last are added)
				void sim_station(int, uint32_t, int); void sim_stations(int); static int nst_used;
				int i = atoi(t + 3); const char *c1 = strchr(t, ','); const char *c2 = c1 ? strchr(c1 + 1, ',') : 0;
				if (c1 && c2) { sim_station(i, (uint32_t)atol(c1 + 1), atoi(c2 + 1)); if (i + 1 > nst_used) nst_used = i + 1; sim_stations(nst_used); }
				continue;
			}
			if (!strcmp(t, "PTT")) { ui_ptt(1); continue; }
			if (!strcmp(t, "rvab")) { printf("%d %s %u %d sq%d / %s %u %d t%u|", rv.dual, rv.name, (unsigned)rv.hz, rv.mode, rv.sq, rv.b_name, (unsigned)rv.b_hz, rv.b_mode, (unsigned)rv.b_tone); continue; }	// tests: dual watch and the two sides
			if (!strcmp(t, "hname")) { extern void ui_home_name(void); ui_home_name(); continue; }	// tests: the Home name line
			if (!strcmp(t, "ver")) { printf("%s|", WAVEX_VERSION); continue; }	// tests: the firmware version
			if (!strcmp(t, "rfhz")) { printf("%u %d %d|", (unsigned)rf.hz, rv.mode, rv.tx); continue; }	// tests: the receiver's frequency, the mode, transmitting
			if (!strncmp(t, "set:", 4)) { void ui_demo_setting(int, int); const char *c = strchr(t, ','); ui_demo_setting(atoi(t + 4), c ? atoi(c + 1) : 0); continue; }	// tests: a Settings row (number, value)
			if (!strncmp(t, "inbox:", 6)) {	// EA7JRS: tests: a message into the inbox, inbox:<type>,<from>,<text> (_ for a space)
				char f[16] = { 0 }, x[64] = { 0 }; const char *c1 = strchr(t + 6, ','); const char *c2 = c1 ? strchr(c1 + 1, ',') : 0;
				if (c1 && c2) { int n = (int)(c2 - c1 - 1); if (n > 15) n = 15; memcpy(f, c1 + 1, (size_t)n); strncpy(x, c2 + 1, 63); for (char *q = x; *q; q++) if (*q == '_') *q = ' ';
					void inbox_add(int, const char *, const char *); inbox_add(atoi(t + 6), f, x); }
				continue;
			}
			if (!strcmp(t, "PTTUP")) { ui_ptt(0); continue; }
			if (!strcmp(t, "pttdirect")) { radio_ptt(1); continue; }			// tests: key without ui_ptt (the CAT/net path)
			if (!strcmp(t, "pttupdirect")) { radio_ptt(0); continue; }
			if (!strcmp(t, "pttother")) { radio_ptt_other(1); continue; }			// tests: the other side (PTT-B) key-up
			if (!strcmp(t, "pttotherup")) { radio_ptt_other(0); continue; }
			if (!strcmp(t, "qcount")) { extern uint32_t sim_quick_tune_keyed; printf("%u|", sim_quick_tune_keyed); sim_quick_tune_keyed = 0; continue; }
			if (!strcmp(t, "phykeyed")) { extern uint32_t sim_phy_while_tx; printf("%u|", sim_phy_while_tx); sim_phy_while_tx = 0; continue; }
			if (!strcmp(t, "scopeon")) { scope_start(rv.hz, 25000); continue; }
			if (!strcmp(t, "scopeoff")) { scope_stop(); continue; }
			if (!strcmp(t, "scopelive")) { printf("%d|", radio_scope_on()); continue; }
			if (!strcmp(t, "scopepass")) { printf("%d|", scope_pass()); continue; }
			if (!strcmp(t, "phyfail")) { extern int sim_phy_fail; sim_phy_fail = 1; continue; }
			if (!strncmp(t, "wxt:", 4)) { printf("%d|", wxtext_send(t + 4)); continue; }
			if (!strcmp(t, "beacon")) { printf("%s|", radio_beacon()); continue; }
			if (!strcmp(t, "fmon")) { printf("%d|", ui_fm_on()); continue; }
			if (!strcmp(t, "hoton")) { printf("%d|", radio_hot_on()); continue; }
			if (!strcmp(t, "hotspotoff")) { radio_hotspot(0, 0, 0); continue; }
			if (!strncmp(t, "hotspot:", 8)) { radio_hotspot(1, (uint32_t)strtoul(t + 8, 0, 0), 1); continue; }
			if (!strcmp(t, "txactive")) { printf("%d|", radio_tx_active()); continue; }
			if (!strcmp(t, "rxbussy")) { printf("%d|", radio_rx_busy()); continue; }
			if (!strcmp(t, "trunkon")) { radio_trunk(1); continue; }
			if (!strcmp(t, "trunkoff")) { radio_trunk(0); continue; }
			if (!strncmp(t, "t:", 2)) {	// let time pass: t:500 = half a second
				for (int ms = atoi(t + 2); ms > 0; ms -= 10) { fl_begin(); radio_tick(10); ui_tick(10); fl_end(); }
				continue;
			}
			if (!strncmp(t, "rx:", 3)) { rv.rx = 1; rv.level = (uint8_t)atoi(t + 3); ui_redraw(); continue; }
			int k = key_of(t);
			if (!strcmp(t, "watchkeys")) { fl_keys = 1; continue; }
			if (k) {
				if (fl_keys) fl_begin();
				ui_key(k);
				if (fl_keys) fl_end();
			}
			// a key that can wait to see whether it is held (the side keys, P1 / P2) acts when it is let go: one tick
			// with no key down, so that "sk1 sk1 sk1" is three presses as on the radio and not one held key
			if (k == K_SK1 || k == K_SK2 || k == K_P1 || k == K_P2) { radio_tick(10); ui_tick(10); }
		}
	}
	FILE *f = fopen(argc > 2 ? argv[2] : "out.rgb565", "wb");
	fwrite(fb, sizeof fb, 1, f);
	fclose(f);
#ifndef WASM
	if (getenv("SIM_CRC")) {	// tests (1.4.1): 'h' as the PC gets it, and the channel area it was taken from
		static uint8_t w[4096], o[256]; int len = pcread_crcs(0, w, o);
		printf("crc len=%d n=%d", len, o[1]); for (int s = 0; s < o[1]; s++) printf(" %08x", (unsigned)(o[2 + 4 * s] | o[3 + 4 * s] << 8 | o[4 + 4 * s] << 16 | (unsigned)o[5 + 4 * s] << 24)); printf("\n");
		int flash_read(uint32_t, void *, uint32_t);	// sim/sim_hw.c: the backup image stands in for data flash
		FILE *cf = fopen(getenv("SIM_CRC"), "wb"); if (cf) { for (uint32_t s = 0; s < 48; s++) { flash_read(0xF80000u + 4096u * s, w, 4096); fwrite(w, 1, 4096, cf); } fclose(cf); }
	}
	if (getenv("SIM_PCREAD")) {	// tests (1.4.1): what the PC reads with 'k' and 'c', page by page as it asks (pcread.c)
		static uint8_t o[1100]; int first = 0, total = 0, zn[200], nz = 0;
		do {
			pcread_zones(first, o); total = o[0]; int k = o[2];
			for (int j = 0; j < k && nz < 200; j++) {
				const uint8_t *e = o + 3 + PCR_ZENT * j;
				printf("zone %d kind=%d flags=%d n=%d name=%s\n", first + j, e[0], e[1], e[2] | e[3] << 8, (const char *)e + 4);
				zn[nz++] = e[2] | e[3] << 8;
			}
			if (!k) break;
			first += k;
		} while (first < total);
		for (int z = 0; z < nz; z++) {
			int got = 0, bad = 0;
			for (int i0 = 0; ; ) {
				pcread_chans(z, i0, o); int k = o[3];
				if (o[0] != z || (o[1] | o[2] << 8) != i0) bad++;
				for (int j = 0; j < k; j++) {
					const uint8_t *r = o + 4 + 40 * j; char nm[15]; memcpy(nm, r, 14); nm[14] = 0;
					uint32_t rx = (uint32_t)(r[14] | r[15] << 8 | r[16] << 16 | (uint32_t)r[17] << 24);
					if (atoi(getenv("SIM_PCREAD")) > 1 || got + j < 3 || got + j == zn[z] - 1) printf("  z%d ch%d %s%c%c %u mode=%d skip=%d\n", z, got + j, nm, r[35] ? r[35] : ' ', r[36] ? r[36] : ' ', rx, r[27], r[26] >> 6 & 1);
				}
				got += k; if (!k || got >= zn[z]) break;
				i0 = got;
			}
			printf("zone %d channels read=%d of %d%s\n", z, got, zn[z], bad ? " BAD PAGES" : "");
		}
	}
	if (getenv("SIM_DUMP")) {	// tests: the saved bytes named, "x151,x230,v5", one per line
		char pk[512]; strncpy(pk, getenv("SIM_DUMP"), sizeof pk - 1); pk[sizeof pk - 1] = 0;
		for (char *t = strtok(pk, ","); t; t = strtok(0, ",")) {
			int i = atoi(t + 1);
			if (t[0] == 'v' && i >= 0 && i < 24) printf("v%d=%d\n", i, saved.v[i]);
			if (t[0] == 'x' && i >= 0 && i < 255) printf("x%d=%d\n", i, saved.x[i]);
		}
	}
	if (fl_on) printf("flicker: %ld pixels in %ld redraws\n", fl_px, fl_ticks);
#endif
	return 0;
}

// APRS+ (EA7JRS): the FSK of the ssdvair: token. 96 kHz NRZ, three one-bit moving averages (close to the Gaussian
// BT 0.5 shaping), every 12th sample (8 kHz) into the receiver; the UI runs every 10 ms of audio
#include "../src/ssdv.h"
void sim_ssdv_air(const char *fn)
{
	FILE *f = fopen(fn, "rb"); if (!f) return;
	static uint8_t pk[112 * 256]; int np = (int)(fread(pk, 256, 112, f)); fclose(f);
	static uint8_t bits[112 * 300 * 8]; int nb = 0;
	for (int i = 0; i < 200; i++) bits[nb++] = (uint8_t)(i & 1);
	for (int k = 0; k < np; k++) {
		uint8_t fr[5 + 2 + 255]; memset(fr, 0xAA, 5); fr[5] = 0x2D; fr[6] = 0xD4; memcpy(fr + 7, pk + 256 * k + 1, 255);
		for (int i = 0; i < (int)sizeof fr; i++) for (int b = 7; b >= 0; b--) bits[nb++] = (fr[i] >> b) & 1;
		for (int i = 0; i < 40; i++) bits[nb++] = (uint8_t)(i & 1);
	}
	int up = 20, n96 = nb * up;
	static float a[112 * 300 * 8 * 20], c[112 * 300 * 8 * 20];
	for (int i = 0; i < n96; i++) a[i] = bits[i / up] ? 4000.0f : -4000.0f;
	for (int pass = 0; pass < 3; pass++) {
		float acc = 0;
		for (int i = 0; i < n96; i++) { acc += a[i]; if (i >= up) acc -= a[i - up]; c[i] = acc / up; }
		memcpy(a, c, sizeof(float) * (size_t)n96);
	}
	int16_t blk[80]; int nblk = 0;
	for (int i = 0; i < n96; i += 12) {
		blk[nblk++] = (int16_t)a[i];
		if (nblk == 80) { ssdvrx_samples(blk, nblk); nblk = 0; ui_tick(10); }
	}
	if (nblk) ssdvrx_samples(blk, nblk);
	ui_tick(10); ui_redraw();
}
