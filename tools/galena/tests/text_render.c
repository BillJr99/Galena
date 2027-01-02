// SPDX-License-Identifier: GPL-3.0-or-later
// Test helper: draw one string on an empty screen of one background colour and write the 240x320
// RGB565 framebuffer, so tests/text_pixels_test.sh can compare its text pixels with the simulator's.
// usage: text_render <tiny|small|med> <x> <y> <fg C_*> <bg C_*> <string|++width> <out.raw|++ ->
#include "fonts.h"
#include "gfx.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define BW LCD_W
#define BH LCD_H
static color_t fb[BH * BW];
static int wx, wy, ww, wh, px, py;

static void put_pixel(color_t c)
{
	if (px >= wx + ww) { px = wx; py++; }
	if (py >= wy + wh) return;
	fb[py * BW + px] = c;
	px++;
}

void disp_window(int x, int y, int w, int h) { wx = x; wy = y; ww = w; wh = h; px = x; py = y; }
void disp_color(color_t c, uint32_t n) { while (n--) put_pixel(c); }
void disp_push(const color_t *p, uint32_t n) { while (n--) put_pixel(*p++); }

static color_t named(const char *s)
{
	if (!strcmp(s, "C_BG")) return C_BG;
	if (!strcmp(s, "C_CARD")) return C_CARD;
	if (!strcmp(s, "C_GROUP")) return C_GROUP;
	if (!strcmp(s, "C_SEP")) return C_SEP;
	if (!strcmp(s, "C_TEXT")) return C_TEXT;
	if (!strcmp(s, "C_DIM")) return C_DIM;
	return C_TEXT;
}

int main(int argc, char **argv)
{
	const font_t *f;
	color_t fg, bg;
	const char *out;

	if (argc != 8) {
		fprintf(stderr, "usage: text_render FONT X Y FG BG STRING OUT\n");
		return 2;
	}
	if (!strcmp(argv[1], "tiny")) f = &f_tiny;
	else if (!strcmp(argv[1], "small")) f = &f_small;
	else if (!strcmp(argv[1], "med")) f = &f_med;
	else { fprintf(stderr, "font %s?\n", argv[1]); return 2; }
	fg = named(argv[4]);
	bg = named(argv[5]);
	out = argv[7];

	if (!strcmp(argv[6], "++width")) {
		const char *s = getenv("TP_TEXT") ? getenv("TP_TEXT") : "";
		printf("%d\n", gfx_text_w(f, s));
		return 0;
	}
	gfx_theme(0);
	for (int i = 0; i < (int)(sizeof fb / sizeof fb[0]); i++) fb[i] = bg;
	gfx_text(f, atoi(argv[2]), atoi(argv[3]), argv[6], fg, bg);
	FILE *fh = fopen(out, "wb");
	if (!fh) { perror(out); return 1; }
	fwrite(fb, sizeof fb[0], sizeof fb / sizeof fb[0], fh);
	fclose(fh);
	return 0;
}
