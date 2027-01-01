// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32 drawing: straight to the panel (no frame buffer), RGB565. Text and icons are 4-bit coverage blended
// over a known background colour. The same code draws the simulator's picture on a PC.
#pragma once
#include <stdint.h>

typedef uint16_t color_t;
#define RGB(r, g, b)	((color_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3)))

// WaveX palette (iOS dark mode)
// The theme's six (Settings > Theme): background, card, group, separator, text, dim text. The accents stay
// 1.5: three more for the selected row and the app ring; the same as the separator and the text in every theme but
// Outdoor (GitHub #75: a bright yellow bar with black text)
extern color_t gfx_pal[9];
void gfx_theme(int t);			// 0 WaveX, 1 Night red, 2 Black/orange, 3 Light
#define C_BG		gfx_pal[0]
#define C_CARD		gfx_pal[1]
#define C_GROUP		gfx_pal[2]
#define C_SEP		gfx_pal[3]
#define C_TEXT		gfx_pal[4]
#define C_DIM		gfx_pal[5]
#define C_SELBG		gfx_pal[6]		// the selected row
#define C_SELTX		gfx_pal[7]		// text on it
#define C_RING		gfx_pal[8]		// the ring round the selected app
#define SEL_ON		(gfx_pal[7] != gfx_pal[4])	// the selected row has its own colours (Outdoor)
#define SEL_TX(c, sel)	((sel) && SEL_ON ? C_SELTX : (c))	// text on a row: black on the yellow bar
#define C_WHITE		RGB(255, 255, 255)	// on the coloured tiles, pills and toasts, whatever the theme
#define C_BLUE		RGB(10, 132, 255)
#define C_GREEN		RGB(48, 209, 88)
#define C_ORANGE	RGB(255, 159, 10)
#define C_RED		RGB(255, 69, 58)
#define C_PURPLE	RGB(191, 90, 242)
#define C_YELLOW	RGB(255, 214, 10)
#define C_CYAN		RGB(46, 183, 255)
#define C_TEAL		RGB(64, 200, 224)
#define C_PINK		RGB(255, 55, 95)
#define C_GRAY		RGB(142, 142, 147)
#define C_WALL		RGB(12, 36, 66)

// The panel and the part of it the bezel leaves visible
#define LCD_W		240
#define LCD_H		320
#define SAFE_X		10
#define SAFE_Y		5
#define SAFE_W		220
#define SAFE_H		310

typedef struct { uint8_t ch; uint32_t off; uint8_t w; int8_t x0; uint8_t adv; } glyph_t;
typedef struct { uint8_t h, asc; uint16_t n; const glyph_t *g; const uint8_t *bits; } font_t;

// The display below this layer: a window, then that many pixels in order
void disp_init(void);
void disp_window(int x, int y, int w, int h);
extern uint8_t gfx_out_mode;			// 0 as drawn; 1, 2 the APRS+ dark and light accents; 3 night red
color_t gfx_out_px(color_t c);
static inline color_t gfx_out(color_t c) { return gfx_out_mode ? gfx_out_px(c) : c; }
void disp_color(color_t c, uint32_t n);
void disp_push(const color_t *px, uint32_t n);

// Coordinates are in the visible area: (0, 0) is its top left corner
void gfx_fill(int x, int y, int w, int h, color_t c);
void gfx_clear(color_t c);
void gfx_round(int x, int y, int w, int h, int r, color_t c, color_t bg);
void gfx_round_tb(int x, int y, int w, int h, int r, color_t c, color_t bg, int top, int bottom);
void gfx_round_ring(int x, int y, int w, int h, int r, int t, color_t c, color_t fill, color_t bg);
void gfx_tile(int x, int y, int w, int h, int r, int t, color_t c, color_t fill, color_t bg, const uint8_t *mask, int ix, int iy, int size, color_t fg);	// the same with an icon at ix, iy in it	// Eric (#93): a ring t px wide, fill inside
void gfx_round2(int x, int y, int w, int h, int r, color_t c, color_t bg_top, color_t bg_bottom);
int gfx_text(const font_t *f, int x, int y, const char *s, color_t fg, color_t bg);
int gfx_text_w(const font_t *f, const char *s);
int gfx_text_c(const font_t *f, int cx, int y, const char *s, color_t fg, color_t bg);	// centred on cx
int gfx_text_r(const font_t *f, int rx, int y, const char *s, color_t fg, color_t bg);	// ending at rx
void gfx_icon(int x, int y, const uint8_t *mask, int size, color_t fg, color_t bg);
color_t gfx_blend(color_t fg, color_t bg, unsigned a16);
// Text that changes in place (issue #74): a rectangle painted once, row by row, with its background and the texts in it,
// so the panel never shows it cleared and half drawn. Each text at (x, y), in the visible area's coordinates; the parts
// outside the rectangle are cut. A text over another is blended over it
typedef struct { const font_t *f; int16_t x, y; color_t fg; const char *s; } gfx_item_t;
void gfx_text_row(color_t *row, int x, int y, int w, const gfx_item_t *it, int n);
void gfx_text_panel(int x, int y, int w, int h, color_t bg, const gfx_item_t *it, int n);
void gfx_text_round(int x, int y, int w, int h, int r, color_t c, color_t bg, const gfx_item_t *it, int n);	// the same on a round-cornered c, in bg
void gfx_round_row(color_t *row, int w, int r, int i, color_t c, color_t bg);	// row i from the top (or bottom) of a w-wide gfx_round
void gfx_round_row_over(color_t *row, int w, int r, int i, color_t c);
void gfx_row(int x, int y, const color_t *px, int w);			// a row of pixels made in RAM
void gfx_text_box(const font_t *f, int x, int y, int w, int h, int tx, int ty, const char *s, color_t fg, color_t bg);	// one text, at (x + tx, y + ty)
