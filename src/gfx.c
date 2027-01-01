// SPDX-License-Identifier: GPL-3.0-or-later
#include "gfx.h"

color_t gfx_pal[9] = { RGB(0, 0, 0), RGB(28, 28, 30), RGB(44, 44, 46), RGB(58, 58, 60), RGB(255, 255, 255), RGB(142, 142, 147), RGB(58, 58, 60), RGB(255, 255, 255), RGB(255, 255, 255) };
uint8_t gfx_out_mode;
static color_t out_in, out_out;
static int out_ok;		// whether out_in/out_out hold a conversion for this theme: 1 is RGB(0,0,8), a legal colour
void gfx_theme(int t)
{
	static const color_t th[16][6] = {
		{ RGB(0, 0, 0), RGB(28, 28, 30), RGB(44, 44, 46), RGB(58, 58, 60), RGB(255, 255, 255), RGB(142, 142, 147) },	// WaveX
		{ RGB(0, 0, 0), RGB(34, 0, 0), RGB(56, 4, 4), RGB(76, 12, 12), RGB(255, 48, 40), RGB(160, 36, 30) },		// Night red
		{ RGB(0, 0, 0), RGB(24, 16, 6), RGB(44, 30, 10), RGB(64, 42, 14), RGB(255, 152, 24), RGB(176, 104, 24) },	// Black/orange
		{ RGB(242, 242, 247), RGB(255, 255, 255), RGB(229, 229, 234), RGB(205, 205, 212), RGB(0, 0, 0), RGB(108, 108, 114) },	// Light
		{ RGB(2, 10, 28), RGB(10, 28, 58), RGB(18, 44, 84), RGB(30, 62, 110), RGB(230, 244, 255), RGB(120, 160, 200) },	// Deep sea
		{ RGB(18, 18, 18), RGB(40, 40, 42), RGB(58, 58, 60), RGB(80, 80, 84), RGB(255, 170, 60), RGB(150, 150, 154) },	// Graphite
		{ RGB(255, 255, 255), RGB(232, 232, 232), RGB(208, 208, 208), RGB(176, 176, 176), RGB(0, 0, 0), RGB(30, 30, 30) },	// High contrast
		{ RGB(255, 236, 244), RGB(255, 250, 252), RGB(255, 214, 232), RGB(240, 170, 205), RGB(110, 20, 70), RGB(190, 90, 140) },	// Pink
		{ RGB(0, 8, 2), RGB(4, 26, 8), RGB(8, 40, 14), RGB(14, 58, 22), RGB(64, 255, 110), RGB(34, 160, 66) },		// 1.2: Green
		// APRS+ themes (Copyright (C) 2026 Manuel - EA7JRS): bg, panel, panel2, border, text, dim. Light and dark,
		// and four night (tactical) ones, one low-brightness scale each so as not to lose night vision: amber,
		// red, green, night blue
		{ RGB(0xF3, 0xF6, 0xF9), RGB(0xFF, 0xFF, 0xFF), RGB(0xE8, 0xED, 0xF2), RGB(0xD5, 0xDD, 0xE6), RGB(0x14, 0x20, 0x2C), RGB(0x56, 0x67, 0x7A) },	// 9 light
		{ RGB(0x0C, 0x14, 0x1C), RGB(0x14, 0x20, 0x29), RGB(0x1E, 0x2C, 0x38), RGB(0x28, 0x38, 0x46), RGB(0xE6, 0xED, 0xF3), RGB(0x9A, 0xAB, 0xBB) },	// 10 dark
		{ RGB(0x0B, 0x04, 0x02), RGB(0x14, 0x08, 0x04), RGB(0x1C, 0x0B, 0x05), RGB(0x38, 0x16, 0x0A), RGB(0xEF, 0xD2, 0xC8), RGB(0xC8, 0x65, 0x41) },	// 11 night amber
		{ RGB(0x0C, 0x02, 0x02), RGB(0x15, 0x03, 0x03), RGB(0x1D, 0x04, 0x04), RGB(0x3A, 0x08, 0x08), RGB(0xF1, 0xC5, 0xC5), RGB(0xD0, 0x39, 0x39) },	// 12 night red
		{ RGB(0x03, 0x0B, 0x03), RGB(0x05, 0x13, 0x05), RGB(0x07, 0x1A, 0x07), RGB(0x0D, 0x35, 0x0D), RGB(0xCC, 0xEA, 0xCC), RGB(0x51, 0xB8, 0x51) },	// 13 night green
		{ RGB(0x03, 0x06, 0x0A), RGB(0x05, 0x0B, 0x12), RGB(0x07, 0x0F, 0x19), RGB(0x0F, 0x1E, 0x33), RGB(0xCC, 0xD9, 0xEA), RGB(0x51, 0x7C, 0xB8) },	// 14 night blue
		// 1.5: Outdoor (GitHub #75): black, white text, light grey for the dim text, and (below) a bright yellow bar
		// with black text on the selected row, for daylight
		{ RGB(0, 0, 0), RGB(22, 22, 22), RGB(40, 40, 40), RGB(96, 96, 96), RGB(255, 255, 255), RGB(208, 208, 208) },	// 15 outdoor
	};
	if (t < 0 || t > 15) t = 0;
	for (int i = 0; i < 6; i++) gfx_pal[i] = th[t][i];
	gfx_pal[6] = t == 15 ? RGB(255, 255, 0) : gfx_pal[3];	// the selected row
	gfx_pal[7] = t == 15 ? RGB(0, 0, 0) : gfx_pal[4];		// and its text
	gfx_pal[8] = t == 15 ? RGB(255, 255, 0) : gfx_pal[4];		// the ring round the selected app
	gfx_out_mode = (uint8_t)(t == 9 ? 1 : t >= 11 && t <= 14 ? t - 9 : 0);	// dark keeps the WaveX colours
	out_ok = 0;				// the last colour converted is forgotten with the old theme
}
// The APRS+ themes also change what goes to the panel (disp_color, disp_push), so that every colour fits the
// theme's scale: on the light theme the fixed colours become darker ones (white text on them
// stays readable); on the night themes every colour joins the scale: the accent (blue, cyan, green, teal, purple),
// the warning (orange, yellow) and the danger (red, pink) of the scale, the white of the pills in the text
// colour, and anything else (icons, blends, the S-meter) by its brightness from the background to the text
color_t gfx_out_px(color_t c)
{
	static const color_t from[9] = { C_BLUE, C_CYAN, C_TEAL, C_GREEN, C_PURPLE, C_ORANGE, C_YELLOW, C_RED, C_PINK };
	static const uint8_t kind[9] = { 0, 0, 0, 1, 0, 2, 2, 3, 3 };	// accent, ok, warning, danger
	static const color_t to[5][4] = {
		{ RGB(0x0B, 0x6A, 0xA8), RGB(0x0A, 0x7A, 0x4B), RGB(0x8A, 0x5A, 0x00), RGB(0xB3, 0x26, 0x1E) },	// light
		{ RGB(0x99, 0x4B, 0x24), RGB(0x99, 0x4B, 0x24), RGB(0x98, 0x60, 0x0B), RGB(0xCC, 0x11, 0x00) },	// amber
		{ RGB(0x95, 0x23, 0x23), RGB(0x95, 0x23, 0x23), RGB(0xA5, 0x37, 0x09), RGB(0xEB, 0x00, 0x00) },	// red
		{ RGB(0x2D, 0x76, 0x2D), RGB(0x2D, 0x76, 0x2D), RGB(0x67, 0x82, 0x17), RGB(0xA9, 0x6D, 0x04) },	// green
		{ RGB(0x2D, 0x6D, 0x9A), RGB(0x2D, 0x6D, 0x9A), RGB(0x2B, 0x82, 0x82), RGB(0xD9, 0x12, 0x33) },	// night blue
	};
	if (out_ok && c == out_in) return out_out;
	if (!gfx_out_mode) return c;			// no remap: the same guard the gfx_out wrapper makes, for a direct call
	color_t o = c;
	int m = gfx_out_mode - 1, hit = 0;
	for (int i = 0; i < 9; i++) if (c == from[i]) { o = to[m][kind[i]]; hit = 1; break; }
	if (!hit && m > 0) {				// night
		int own = 0;
		for (int i = 0; i < 6; i++) if (c == gfx_pal[i]) own = 1;
		if (c == C_WHITE) o = C_TEXT;
		else if (!own) {
			unsigned r = (c >> 11) << 3, g = ((c >> 5) & 63) << 2, b = (c & 31) << 3, v = (77 * r + 150 * g + 29 * b) >> 8;
			color_t t = C_TEXT, k = C_BG;
			unsigned R = ((k >> 11) * (255 - v) + (t >> 11) * v) / 255, G = (((k >> 5) & 63) * (255 - v) + ((t >> 5) & 63) * v) / 255;
			unsigned B = ((k & 31) * (255 - v) + (t & 31) * v) / 255;
			o = (color_t)((R << 11) | (G << 5) | B);
		}
	}
	out_in = c; out_out = o; out_ok = 1;
	return o;
}

color_t gfx_blend(color_t fg, color_t bg, unsigned a)	// a: 0..15
{
	if (a == 0) return bg;
	if (a >= 15) return fg;
	unsigned r = ((fg >> 11) * a + (bg >> 11) * (15 - a)) / 15;
	unsigned g = (((fg >> 5) & 63) * a + ((bg >> 5) & 63) * (15 - a)) / 15;
	unsigned b = ((fg & 31) * a + (bg & 31) * (15 - a)) / 15;
	return (color_t)((r << 11) | (g << 5) | b);
}

static int clip(int *x, int *y, int *w, int *h)
{
	if (*x < 0) { *w += *x; *x = 0; }
	if (*y < 0) { *h += *y; *y = 0; }
	if (*x + *w > SAFE_W) *w = SAFE_W - *x;
	if (*y + *h > SAFE_H) *h = SAFE_H - *y;
	return *w > 0 && *h > 0;
}

void gfx_fill(int x, int y, int w, int h, color_t c)
{
	if (!clip(&x, &y, &w, &h)) return;
	disp_window(SAFE_X + x, SAFE_Y + y, w, h);
	disp_color(c, (uint32_t)w * h);
}

void gfx_clear(color_t c)
{
	disp_window(0, 0, LCD_W, LCD_H);
	disp_color(c, (uint32_t)LCD_W * LCD_H);
}

// A filled rectangle with round corners; the corners' edge pixels blended into bg for a smooth curve
void gfx_round(int x, int y, int w, int h, int r, color_t c, color_t bg)
{
	gfx_round2(x, y, w, h, r, c, bg, bg);
}

static void round_any(int x, int y, int w, int h, int r, color_t c, color_t bg_top, color_t bg_bot, int top, int bot);
// Row i (from the edge) of a w-wide rectangle with corners of radius r: c, the corners' pixels blended into bg by
// 4 x 4 sampling of the circle
static void round_row(color_t *row, int ww, int r, int i, color_t c, color_t bg, int overlay)
{
	int edge = i < r ? r : 0;
	for (int k = edge; k < ww - edge; k++) row[k] = c;
	for (int k = 0; k < edge; k++) {
		int in = 0;
		for (int sy = 0; sy < 4; sy++)
			for (int sx = 0; sx < 4; sx++) {
				int dx = 8 * r - (8 * k + 2 * sx + 1), dy = 8 * r - (8 * i + 2 * sy + 1);	// 1/8 px from centre
				if (dx * dx + dy * dy <= 64 * r * r) in++;
			}
		unsigned alpha = (unsigned)(in * 15 + 8) / 16;
		int right = ww - 1 - k;
		if (overlay) {
			row[k] = gfx_blend(c, row[k], alpha);
			row[right] = gfx_blend(c, row[right], alpha);
		} else {
			row[k] = row[right] = gfx_blend(c, bg, alpha);
		}
	}
}
void gfx_round_row(color_t *row, int ww, int r, int i, color_t c, color_t bg)
{
	round_row(row, ww, r, i, c, bg, 0);
}
void gfx_round_row_over(color_t *row, int ww, int r, int i, color_t c)
{
	round_row(row, ww, r, i, c, 0, 1);
}
void gfx_round2(int x, int y, int w, int h, int r, color_t c, color_t bg_top, color_t bg_bot)
{
	round_any(x, y, w, h, r, c, bg_top, bg_bot, 1, 1);
}
void gfx_round_tb(int x, int y, int w, int h, int r, color_t c, color_t bg, int top, int bottom)
{
	round_any(x, y, w, h, r, c, bg, bg, top, bottom);
}
static void round_any(int x, int y, int w, int h, int r, color_t c, color_t bg_top, color_t bg_bot, int top, int bot)
{
	if (2 * r > h) r = h / 2;
	if (2 * r > w) r = w / 2;
	color_t row[LCD_W];
	for (int pass = 0; pass < 2; pass++)
	for (int i = 0; i < r && (pass ? bot : top); i++) {
		color_t bg = pass ? bg_bot : bg_top;
		// coverage of each pixel of row i in the corner, by 4x4 sampling of the circle
		int ww = w > LCD_W ? LCD_W : w;
		gfx_round_row(row, ww, r, i, c, bg);
		{
			int xx = x, cw = ww, cy = pass ? y + h - 1 - i : y + i, ch = 1, skip = 0;
			if (xx < 0) skip = -xx;
			if (clip(&xx, &cy, &cw, &ch)) {
				disp_window(SAFE_X + xx, SAFE_Y + cy, cw, 1);
				disp_push(row + skip, (uint32_t)cw);
			}
		}
	}
	gfx_fill(x, y + (top ? r : 0), w, h - (top ? r : 0) - (bot ? r : 0), c);
}

static int corner_cov(int r, int k, int i)	// 0..16: how much of pixel (k, i) of an r corner is inside the circle
{
	if (k >= r || i >= r) return 16;
	int in = 0;
	for (int sy = 0; sy < 4; sy++)
		for (int sx = 0; sx < 4; sx++) {
			int dx = 8 * r - (8 * k + 2 * sx + 1), dy = 8 * r - (8 * i + 2 * sy + 1);	// 1/8 px from centre
			if (dx * dx + dy * dy <= 64 * r * r) in++;
		}
	return in;
}
// Eric (#93): a rounded rectangle in c with a rounded inset in fill, t px in (the ring round the selected app, and
// with t 1 and c the background, the tile without it). Each pixel is painted once, a row at a time (no flash of the
// ring colour under the tile: issue #74), and the pixels wholly outside the curve are left as they are, so the ring
// keeps the rounded corners of a panel under it (the dock's)
void gfx_round_ring(int x, int y, int w, int h, int r, int t, color_t c, color_t fill, color_t bg)
{
	gfx_tile(x, y, w, h, r, t, c, fill, bg, 0, 0, 0, 0, 0);
}
// a rounded tile with its ring and an icon in it, each row made in RAM and written once (no icon drawn over the tile
// afterwards: drawn again, a tile doesn't blink)
void gfx_tile(int x, int y, int w, int h, int r, int t, color_t c, color_t fill, color_t bg, const uint8_t *mask, int ix, int iy, int size, color_t fg)
{
	color_t lut[16];
	if (mask) for (int a = 0; a < 16; a++) lut[a] = gfx_blend(fg, fill, (unsigned)a);
	if (2 * r > h) r = h / 2;
	if (2 * r > w) r = w / 2;
	int ri = r - t > 0 ? r - t : 0, ww = w > LCD_W ? LCD_W : w;
	color_t row[LCD_W];
	for (int j = 0; j < h; j++) {
		int i = j < h - 1 - j ? j : h - 1 - j, trim = 0;	// the row's distance from the nearer edge
		for (int k = 0; k < ww; k++) {
			int kk = k < ww - 1 - k ? k : ww - 1 - k;
			color_t p = c;
			if (kk >= t && i >= t) p = gfx_blend(fill, c, (unsigned)(corner_cov(ri, kk - t, i - t) * 15 + 8) / 16);
			int oc = corner_cov(r, kk, i);
			if (!oc && k == trim) trim++;		// outside the curve: not painted
			row[k] = gfx_blend(p, bg, (unsigned)(oc * 15 + 8) / 16);
		}
		if (mask && j >= iy && j < iy + size)
			for (int k = 0; k < size && ix + k < ww; k++) {
				uint8_t v = mask[(j - iy) * ((size + 1) / 2) + k / 2], a = (k & 1) ? (v & 15) : (v >> 4);
				if (a) row[ix + k] = lut[a];
			}
		int xx = x + trim, cw = ww - 2 * trim, cy = y + j, ch = 1, skip = trim;
		if (cw <= 0) continue;
		if (xx < 0) skip -= xx;
		if (clip(&xx, &cy, &cw, &ch)) {
			disp_window(SAFE_X + xx, SAFE_Y + cy, cw, 1);
			disp_push(row + skip, (uint32_t)cw);
		}
	}
}

static const glyph_t *find(const font_t *f, char ch)
{
	for (int i = 0; i < f->n; i++)
		if (f->g[i].ch == (uint8_t)ch) return &f->g[i];
	return f->n ? &f->g[0] : 0;
}

int gfx_text_w(const font_t *f, const char *s)
{
	int w = 0;
	for (; *s; s++) { const glyph_t *g = find(f, *s); if (g) w += g->adv; }
	return w;
}

#ifdef SIM_FITCHECK	// 1.6 (simulator only): report text that the screen or its panel cuts off, once per text
#include <stdio.h>
#include <string.h>
static void fit_report(const char *s, int x, int w, int lim)
{
	static char seen[256][40]; static int ns;
	for (int i = 0; i < ns; i++) if (!strncmp(seen[i], s, 39)) return;
	if (ns < 256) { strncpy(seen[ns], s, 39); seen[ns][39] = 0; ns++; }
	fprintf(stderr, "FIT x%d w%d > %d '%s'\n", x, w, lim, s);
}
#endif
int gfx_text(const font_t *f, int x, int y, const char *s, color_t fg, color_t bg)
{
#ifdef SIM_FITCHECK
	{ int w = gfx_text_w(f, s); if (*s && (x < 0 || x + w > SAFE_W)) fit_report(s, x, w, SAFE_W); }
#endif
	color_t px[64];
	color_t lut[16];
	for (int a = 0; a < 16; a++) lut[a] = gfx_blend(fg, bg, (unsigned)a);
	for (; *s; s++) {
		const glyph_t *g = find(f, *s);
		if (!g) continue;
		int gx = x + g->x0, stride = (g->w + 1) / 2;
		const uint8_t *b = f->bits + g->off;
		for (int row = 0; row < f->h; row++) {
			int yy = y + row;
			if (yy < 0 || yy >= SAFE_H) continue;
			int x0 = gx, n = g->w, skip = 0;
			if (x0 < 0) { skip = -x0; n -= skip; x0 = 0; }
			if (x0 + n > SAFE_W) n = SAFE_W - x0;
			if (n <= 0 || n > 64) continue;
			for (int k = 0; k < n; k++) {
				int c = k + skip;
				uint8_t v = b[row * stride + c / 2];
				px[k] = lut[(c & 1) ? (v & 15) : (v >> 4)];
			}
			disp_window(SAFE_X + x0, SAFE_Y + yy, n, 1);
			disp_push(px, (uint32_t)n);
		}
		x += g->adv;
	}
	return x;
}

// Copyright (C) 2026 Manuel - EA7JRS: text drawn without clearing first (issue #74). The panel has no frame buffer and
// is written while it refreshes, so a clear followed by the text shows as a blink: each row here is made in RAM with its
// background and the glyphs over it, and the rectangle goes to the panel in one window
void gfx_text_round(int x, int y, int w, int h, int r, color_t c, color_t bg, const gfx_item_t *it, int n)
{
	if (2 * r > h) r = h / 2;
	if (2 * r > w) r = w / 2;
	if (w > SAFE_W) w = SAFE_W;
	int x0 = x, y0 = y, cw = w, ch = h;
	if (!clip(&x0, &y0, &cw, &ch)) return;
	color_t row[SAFE_W];
	disp_window(SAFE_X + x0, SAFE_Y + y0, cw, ch);
	for (int yy = y0; yy < y0 + ch; yy++) {
		int i = yy - y, j = y + h - 1 - yy;		// rows from the top and from the bottom
		if (i < r) gfx_round_row(row, w, r, i, c, bg);
		else if (j < r) gfx_round_row(row, w, r, j, c, bg);
		else for (int k = 0; k < w; k++) row[k] = c;
		gfx_text_row(row, x, yy, w, it, n);
		disp_push(row + (x0 - x), (uint32_t)cw);
	}
}
void gfx_text_row(color_t *row, int x, int y, int w, const gfx_item_t *it, int n)
{
	for (int m = 0; m < n; m++) {
		const font_t *f = it[m].f;
		int fr = y - it[m].y;
		if (!f || !it[m].s || fr < 0 || fr >= f->h) continue;
#ifdef SIM_FITCHECK
		if (fr == 0 && *it[m].s) { int tw = gfx_text_w(f, it[m].s); if (it[m].x < x || it[m].x + tw > x + w) fit_report(it[m].s, it[m].x - x, tw, w); }
#endif
		int gx0 = it[m].x;
		for (const char *s = it[m].s; *s && gx0 < x + w; s++) {
			const glyph_t *g = find(f, *s);
			if (!g) continue;
			int gx = gx0 + g->x0, stride = (g->w + 1) / 2;
			const uint8_t *b = f->bits + g->off + fr * stride;
			for (int k = 0; k < g->w; k++) {
				int px = gx + k - x;
				if (px < 0 || px >= w) continue;
				uint8_t v = b[k / 2], a = (k & 1) ? (v & 15) : (v >> 4);
				if (a) row[px] = gfx_blend(it[m].fg, row[px], a);
			}
			gx0 += g->adv;
		}
	}
}
void gfx_row(int x, int y, const color_t *px, int w)	// one row of pixels made by the caller
{
	int x0 = x, y0 = y, h = 1;
	if (!clip(&x0, &y0, &w, &h)) return;
	disp_window(SAFE_X + x0, SAFE_Y + y0, w, 1);
	disp_push(px + (x0 - x), (uint32_t)w);
}
void gfx_text_panel(int x, int y, int w, int h, color_t bg, const gfx_item_t *it, int n)
{
	gfx_text_round(x, y, w, h, 0, bg, bg, it, n);
}
void gfx_text_box(const font_t *f, int x, int y, int w, int h, int tx, int ty, const char *s, color_t fg, color_t bg)
{
	gfx_item_t it = { f, (int16_t)(x + tx), (int16_t)(y + ty), fg, s };
	gfx_text_panel(x, y, w, h, bg, &it, 1);
}

int gfx_text_c(const font_t *f, int cx, int y, const char *s, color_t fg, color_t bg)
{
	return gfx_text(f, cx - gfx_text_w(f, s) / 2, y, s, fg, bg);
}

int gfx_text_r(const font_t *f, int rx, int y, const char *s, color_t fg, color_t bg)
{
	return gfx_text(f, rx - gfx_text_w(f, s), y, s, fg, bg);
}

// A size x size icon, 4-bit coverage, rows packed two pixels a byte
void gfx_icon(int x, int y, const uint8_t *mask, int size, color_t fg, color_t bg)
{
	color_t lut[16], px[64];
	if (size > 64) size = 64;			// the row buffer holds 64 pixels, so a bigger icon is drawn at that width
	for (int a = 0; a < 16; a++) lut[a] = gfx_blend(fg, bg, (unsigned)a);
	int stride = (size + 1) / 2;
	for (int row = 0; row < size; row++) {
		for (int k = 0; k < size && k < 64; k++) {
			uint8_t v = mask[row * stride + k / 2];
			px[k] = lut[(k & 1) ? (v & 15) : (v >> 4)];
		}
		int xx = x, yy = y + row, w = size, h = 1;
		if (!clip(&xx, &yy, &w, &h)) continue;
		disp_window(SAFE_X + xx, SAFE_Y + yy, w, 1);
		disp_push(px + (xx - x), (uint32_t)w);
	}
}
