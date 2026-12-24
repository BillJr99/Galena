// SPDX-License-Identifier: GPL-3.0-or-later
// The SSDV picture scaler (src/ssdv.inc sv_px, included by ui.c) against a small image: a 16x16 picture scales
// its one MCU up to 165 px wide, so the row buffer must hold SV_W entries. Build with -fsanitize=address: the
// 1222 sweep's row[32] wrote 133 entries past the buffer and disp_push read them.
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "gfx.h"
#include "ui.h"
#include "radio.h"
#include "rf.h"
#include "flash.h"
#include "ssdv.h"
#include "fonts.h"

// the ui.c state sv_px reads; ui.c is not linked into this test
enum { S_HOME_T, S_APP, S_APPS_T };
enum { A_SSDV = 100 };
static int screen = S_APP, app_id = A_SSDV;

// the ui.c private helpers and externs ssdv.inc references, stubbed here
static char *put_s(char *p, const char *s) { while (*s) *p++ = *s++; *p = 0; return p; }
static char *put_u(char *p, uint32_t v, int digits, char pad)
{
	char t[12]; int n = 0;
	do { t[n++] = (char)('0' + v % 10); v /= 10; } while (v && n < 11);
	while (n < digits) t[n++] = pad;
	while (n) *p++ = t[--n];
	*p = 0; return p;
}
static char *put_freq(char *p, uint32_t hz, int decimals) { p = put_u(p, hz / 1000000, 1, ' '); *p++ = '.'; return put_u(p, hz % 1000000, decimals, '0'); }
static void app_title(const char *t) { (void)t; }
static const font_t f_small, f_tiny;
color_t gfx_pal[9];
radio_view_t rv;
rf_status_t rf;
static int win_x, win_y, win_w, win_h;
void disp_window(int x, int y, int w, int h) { win_x = x; win_y = y; win_w = w; win_h = h; }
static uint32_t pushed_n;
void disp_push(const color_t *px, uint32_t n);
void gfx_fill(int x, int y, int w, int h, color_t c) { (void)x; (void)y; (void)w; (void)h; (void)c; }
int gfx_text_c(const font_t *f, int cx, int y, const char *s, color_t fg, color_t bg) { (void)f; (void)cx; (void)y; (void)s; (void)fg; (void)bg; return 0; }
int flash_read(uint32_t a, void *b, uint32_t n) { (void)a; (void)b; (void)n; return 0; }
int flash_erase(uint32_t a) { (void)a; return 0; }
int flash_program(uint32_t a, const void *b, uint32_t n) { (void)a; (void)b; (void)n; return 0; }
int radio_is_vfo(void) { return 1; }
int radio_zone(void) { return 0; }
int radio_index(void) { return 0; }
void radio_vfo(uint32_t hz) { (void)hz; }
void radio_ssdv(int b) { (void)b; }
void radio_select(int z, int i) { (void)z; (void)i; }
int ssdv_check(uint8_t pkt[SSDV_PKT]) { (void)pkt; return -1; }
void ssdv_header(const uint8_t *pkt, ssdv_info_t *i) { (void)pkt; (void)i; }
void ssdv_dec_reset(void) { }
int ssdv_dec_packet(const uint8_t pkt[SSDV_PKT], ssdv_px_fn out) { (void)pkt; (void)out; return 0; }
int ssdv_dec_done(void) { return 0; }
int ssdvrx_take(uint8_t pkt[SSDV_PKT]) { (void)pkt; return 0; }
uint32_t ssdvrx_frames, ssdvrx_good, ssdvrx_fixed, ssdvrx_bad;

#include "../src/ssdv.inc"

static color_t pushed[SV_W * SV_H];
void disp_push(const color_t *px, uint32_t n) { memcpy(pushed + pushed_n, px, (size_t)n * sizeof *px); pushed_n += n; }

// one MCU of a w x h image at (x, y) scales to the window (x1-x0) x (y1-y0); the scaled pixel (dx, dy) is the
// source (dx * den / num - x, dy * den / num - y), clamped to the MCU. disp_push is called once per row.
static int run(const color_t *px, int iw, int ih, int want_w, int want_h)
{
	sv_img.width = (uint16_t)iw; sv_img.height = (uint16_t)ih; sv_on = 1;
	pushed_n = 0;
	sv_px(0, 0, 16, 16, px);
	printf("%dx%d: window %dx%d, %u px\n", iw, ih, win_w, win_h, pushed_n);
	if (win_w != want_w || win_h != want_h) { printf("FAIL %dx%d: window is %dx%d, want %dx%d\n", iw, ih, win_w, win_h, want_w, want_h); return 1; }
	if (pushed_n != (uint32_t)(want_w * want_h)) { printf("FAIL %dx%d: %u px, want %d\n", iw, ih, pushed_n, want_w * want_h); return 1; }
	int num, den, ox, oy; sv_scale(&num, &den, &ox, &oy);
	for (uint32_t i = 0; i < pushed_n; i++) {
		int dx = (int)(i % (uint32_t)want_w), dy = (int)(i / (uint32_t)want_w);
		int sx = dx * den / num, sy = dy * den / num;
		if (sx >= 16) sx = 15; if (sx < 0) sx = 0;
		if (sy >= 16) sy = 15; if (sy < 0) sy = 0;
		color_t e = px[sy * 16 + sx];
		if (pushed[i] != e) { printf("FAIL %dx%d: px[%u] is %u, want %u\n", iw, ih, i, pushed[i], e); return 1; }
	}
	return 0;
}

int main(void)
{
	static color_t px[16 * 16];
	for (int i = 0; i < 16 * 16; i++) px[i] = (color_t)(i * 3 + 1);
	int bad = 0;
	bad |= run(px, 16, 16, 165, 165);	// a small picture: one MCU scales up to 165 x 165
	bad |= run(px, 32, 16, 110, 110);	// the finding's other example
	bad |= run(px, 320, 240, 11, 11);	// a normal 320x240 picture: the MCU is 11 x 11
	printf(bad ? "ssdv_px_test: FAILED\n" : "ssdv_px_test: all passed\n");
	return bad;
}
