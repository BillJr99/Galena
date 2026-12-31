// SPDX-License-Identifier: GPL-3.0-or-later
#include "../src/track.h"
// WaveX DM-32 in the browser: the firmware's UI and radio logic (the same C as the radio), a 240 x 320 screen.
#include <string.h>
#include "../src/gfx.h"
#include "../src/ui.h"
#include "../src/gps.h"
#include "../src/radio.h"
#include "../src/settings.h"
void gps_power(int on) { (void)on; }
void gps_poll(void) {}
static color_t fb[LCD_H][LCD_W];
static int wx, wy, ww, cx, cy;
void disp_init(void) { memset(fb, 0, sizeof fb); }
void disp_window(int x, int y, int w, int h) { (void)h; wx = x; wy = y; ww = w; cx = x; cy = y; }
static void put(color_t c) { if (cx >= 0 && cx < LCD_W && cy >= 0 && cy < LCD_H) fb[cy][cx] = c; if (++cx >= wx + ww) { cx = wx; cy++; } }
void disp_color(color_t c, uint32_t n) { c = gfx_out(c); while (n--) put(c); }
void disp_push(const color_t *px, uint32_t n) { while (n--) put(gfx_out(*px++)); }
__attribute__((export_name("fb"))) void *web_fb(void) { return fb; }
__attribute__((export_name("start"))) void web_start(void) { disp_init(); settings_load(); ui_init(); { void ui_demo_tz(int); ui_demo_tz(6); } radio_init(); ui_redraw(); }
__attribute__((export_name("key"))) void web_key(int k) { if (k > 0 && k < K_COUNT && k != K_PTT) ui_key(k); }
__attribute__((export_name("keyraw"))) void web_keyraw(int k) { ui_key_raw(k); }
__attribute__((export_name("tick"))) void web_tick(int ms) { for (; ms > 0; ms -= 10) { radio_tick(10); ui_tick(10); track_tick(10); } }
__attribute__((export_name("signal"))) void web_signal(int level) { rv.rx = level > 0; rv.level = (uint8_t)level; ui_redraw(); }
// a GPS fix in New York (the demo's place, as on the UV-32 emulator) at the browser's UTC time: the clock, GPS and satellites work
static char *two(char *p, int v) { *p++ = (char)('0' + v / 10 % 10); *p++ = (char)('0' + v % 10); return p; }
static void nmea(const char *body)
{
	unsigned char x = 0; for (const char *p = body; *p; p++) x ^= (unsigned char)*p;
	const char *h = "0123456789ABCDEF"; gps_byte('$'); for (const char *p = body; *p; p++) gps_byte(*p);
	gps_byte('*'); gps_byte(h[x >> 4]); gps_byte(h[x & 15]); gps_byte('\r'); gps_byte('\n');
}
__attribute__((export_name("gps_at"))) void web_gps_at(int y, int mo, int d, int hh, int mi, int ss)
{
	char t[7], dt[7], b[96], *p;
	p = two(t, hh); p = two(p, mi); p = two(p, ss); *p = 0;
	p = two(dt, d); p = two(p, mo); p = two(p, y % 100); *p = 0;
	p = b; for (const char *q = "GPRMC,"; *q; q++) *p++ = *q; for (int i = 0; t[i]; i++) *p++ = t[i];
	for (const char *q = ".00,A,4042.7680,N,07400.3600,W,0.0,0.0,"; *q; q++) *p++ = *q; for (int i = 0; dt[i]; i++) *p++ = dt[i];
	for (const char *q = ",,,A"; *q; q++) *p++ = *q; *p = 0; nmea(b);
	p = b; for (const char *q = "GPGGA,"; *q; q++) *p++ = *q; for (int i = 0; t[i]; i++) *p++ = t[i];
	for (const char *q = ".00,4042.7680,N,07400.3600,W,1,08,0.9,12.0,M,,,,"; *q; q++) *p++ = *q; *p = 0; nmea(b);
	if (!rv.battery) { rv.battery = 84; rv.battery_mv = 8120; }
}
__attribute__((export_name("gps"))) void web_gps(void) { web_gps_at(2026, 12, 6, 16, 30, 15); ui_redraw(); }
int abs(int v) { return v < 0 ? -v : v; }
void ui_demo_open(int i);
__attribute__((export_name("open"))) void web_open(int i) { ui_demo_open(i); }
// the try page's buttons and status chips: PTT (the emulated radio "transmits": no RF here), frequency, receive, mode
void ui_ptt(int down);
__attribute__((export_name("ptt"))) void web_ptt(int down) { ui_ptt(down); }
__attribute__((export_name("hz"))) unsigned web_hz(void) { return rv.tx ? (rv.tx_hz ? rv.tx_hz : rv.hz) : rv.hz; }
__attribute__((export_name("rx"))) int web_rx(void) { return rv.rx ? (rv.level ? rv.level : 1) : 0; }
__attribute__((export_name("tx"))) int web_tx(void) { return rv.tx; }
__attribute__((export_name("mode"))) int web_mode(void) { return rv.mode; }
void sim_stations(int n); void sim_station(int i, uint32_t hz, int dbm);
__attribute__((export_name("stations"))) void web_stations(int n) { sim_stations(n); }
__attribute__((export_name("station"))) void web_station(int i, unsigned hz, int dbm) { sim_station(i, hz, dbm); }
void ui_demo_setting(int i, int v);
__attribute__((export_name("setting"))) void web_setting(int i, int v) { ui_demo_setting(i, v); }
void ui_demo_reset(void);
__attribute__((export_name("reset"))) void web_reset(void) { ui_demo_reset(); }
void boot_demo(int s);
__attribute__((export_name("boot"))) void web_boot(int s) { boot_demo(s); }
// satellites in view for the GPS sky picture (demo)
__attribute__((export_name("demo_gsv"))) void web_demo_gsv(void)
{
	nmea("GPGSV,3,1,10,02,65,045,42,05,40,120,38,07,22,200,31,09,12,300,18");
	nmea("GPGSV,3,2,10,13,70,250,44,15,30,330,25,18,55,160,40,20,08,080,12");
	nmea("GPGSV,3,3,10,24,35,010,33,29,15,270,0");
	ui_redraw();
}

__attribute__((export_name("chmem"))) unsigned char *web_chmem(void) { extern unsigned char *sim_ch_mem(void); extern int sim_ch_hit(unsigned, unsigned); sim_ch_hit(0xF80000u, 1); return sim_ch_mem(); }
__attribute__((export_name("chreload"))) void web_chreload(void) { radio_channels_reload(); ui_redraw(); }
__attribute__((export_name("demo_wxa"))) void web_demo_wxa(int hz) { void radio_demo_wx_alert(int); radio_demo_wx_alert(hz); }
// The try page keeps this image in the browser between visits: the settings block plus the
// channel area (48 sectors at 0xF80000), packed as magic "GXF1", version u16 1, settings length
// u16, settings, channels. A damaged or old-format image is refused and the page starts clean.
#define WEB_FLASH_MAGIC "GXF1"
#define WEB_FLASH_VERSION 1u
#define WEB_FLASH_CHLEN 0x30000u
static unsigned char web_flash_stage[8 + sizeof(saved_t) + WEB_FLASH_CHLEN];
__attribute__((export_name("flash_size"))) unsigned web_flash_size(void) { return (unsigned)sizeof web_flash_stage; }
__attribute__((export_name("flash_buf"))) unsigned char *web_flash_buf(void) { return web_flash_stage; }
__attribute__((export_name("flash_save"))) unsigned char *web_flash_save(void)
{
	extern unsigned char *sim_ch_mem(void); extern int sim_ch_hit(unsigned, unsigned); sim_ch_hit(0xF80000u, 1);
	unsigned char *p = web_flash_stage;
	unsigned sl = (unsigned)sizeof(saved_t);
	settings_seal();
	memcpy(p, WEB_FLASH_MAGIC, 4); p[4] = WEB_FLASH_VERSION & 0xFF; p[5] = 0;
	p[6] = (unsigned char)(sl & 0xFF); p[7] = (unsigned char)((sl >> 8) & 0xFF);
	memcpy(p + 8, &saved, sl);
	memcpy(p + 8 + sl, sim_ch_mem(), WEB_FLASH_CHLEN);
	return web_flash_stage;
}
__attribute__((export_name("flash_apply"))) int web_flash_apply(void)
{
	unsigned char *p = web_flash_stage;
	unsigned sl, n = (unsigned)sizeof web_flash_stage;
	if (memcmp(p, WEB_FLASH_MAGIC, 4) != 0) return 0;
	if (p[4] != (WEB_FLASH_VERSION & 0xFF) || p[5] != 0) return 0;
	sl = (unsigned)p[6] | ((unsigned)p[7] << 8);
	if (sl < 1 || 8u + sl + WEB_FLASH_CHLEN != n) return 0;
	saved_t stage;
	memcpy(&stage, p + 8, sizeof stage);
	if (!settings_block_ok(&stage)) return 0;
	extern unsigned char *sim_ch_mem(void); extern int sim_ch_hit(unsigned, unsigned); sim_ch_hit(0xF80000u, 1);
	memcpy(&saved, &stage, sizeof saved);
	memcpy(sim_ch_mem(), p + 8 + sl, WEB_FLASH_CHLEN);
	radio_channels_reload(); ui_redraw();
	return 1;
}
