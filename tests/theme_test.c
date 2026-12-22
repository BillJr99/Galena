// SPDX-License-Identifier: GPL-3.0-or-later
// Host regression for the gfx_theme(6) High contrast and gfx_theme(15) Outdoor palettes: the RGB565 contrast of the
// selected row's text against its bar and of the normal text against the card, theme switching, and restoration.
// gfx.c only, no radio: gcc -O2 -Wall -Wextra -Isrc -o build/theme_test tests/theme_test.c src/gfx.c -lm && ./build/theme_test
#include <math.h>
#include <stdio.h>
#include "../src/gfx.h"

static int checks, fails;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL "); printf(__VA_ARGS__); printf("\n"); } } while (0)

// The panel is not linked here: no-op sinks for the drawing layer, so only the palette is exercised
void disp_window(int x, int y, int w, int h) { (void)x; (void)y; (void)w; (void)h; }
void disp_color(color_t c, uint32_t n) { (void)c; (void)n; }
void disp_push(const color_t *px, uint32_t n) { (void)px; (void)n; }

static double chan(double c)	// one normalized sRGB channel to linear light
{
	return c <= 0.04045 ? c / 12.92 : pow((c + 0.055) / 1.055, 2.4);
}
static double lum(color_t c)	// WCAG relative luminance, 0..1
{
	return 0.2126 * chan((c >> 11) / 31.0) + 0.7152 * chan(((c >> 5) & 63) / 63.0) + 0.0722 * chan((c & 31) / 31.0);
}
static double ratio(color_t a, color_t b)	// (L1 + 0.05) / (L2 + 0.05)
{
	double hi = lum(a), lo = lum(b);
	if (hi < lo) { double t = hi; hi = lo; lo = t; }
	return (hi + 0.05) / (lo + 0.05);
}

static color_t pal[9];
static void grab(void) { for (int i = 0; i < 9; i++) pal[i] = gfx_pal[i]; }
static int same(void) { for (int i = 0; i < 9; i++) if (gfx_pal[i] != pal[i]) return 0; return 1; }

static void check_theme(int t, int sel_min, int norm_min, int dim_min)
{
	gfx_theme(t);
	color_t bg = C_BG, card = C_CARD, selbg = C_SELBG, seltx = C_SELTX, text = C_TEXT, dim = C_DIM;
	CHECK(gfx_pal[8] == (t == 15 ? RGB(255, 255, 0) : text), "theme %d: the ring is the text colour but Outdoor's yellow", t);
	CHECK(gfx_out_mode == 0, "theme %d: no output remap", t);
	CHECK(SEL_ON == (t == 15), "theme %d: only Outdoor has its own selected row colours", t);
	CHECK(ratio(seltx, selbg) >= sel_min, "theme %d: selected text on the bar %.2f:1 < %d:1", t, ratio(seltx, selbg), sel_min);
	CHECK(ratio(text, bg) >= norm_min, "theme %d: text on the background %.2f:1 < %d:1", t, ratio(text, bg), norm_min);
	CHECK(ratio(text, card) >= norm_min, "theme %d: text on the card %.2f:1 < %d:1", t, ratio(text, card), norm_min);
	CHECK(ratio(dim, card) >= dim_min, "theme %d: dim text on the card %.2f:1 < %d:1", t, ratio(dim, card), dim_min);
	// SEL_TX: the black-on-yellow override applies to the selected row only
	CHECK(SEL_TX(text, 1) == (t == 15 ? RGB(0, 0, 0) : text), "theme %d: SEL_TX on a selected row", t);
	CHECK(SEL_TX(text, 0) == text, "theme %d: SEL_TX on an unselected row", t);
}

int main(void)
{
	// The concrete RGB565 pairs, so a palette change is seen even if a threshold moves
	gfx_theme(6);
	CHECK(C_SELBG == RGB(176, 176, 176) && C_SELTX == RGB(0, 0, 0), "high contrast: grey bar, black text");
	gfx_theme(15);
	CHECK(C_SELBG == RGB(255, 255, 0) && C_SELTX == RGB(0, 0, 0), "outdoor: yellow bar, black text");
	CHECK(C_DIM == RGB(208, 208, 208), "outdoor: the dim text is light grey");

	check_theme(6, 9, 15, 11);
	check_theme(15, 18, 17, 10);

	// Switching: each call installs its own palette, and Outdoor's overrides do not leak into the next theme
	gfx_theme(0); CHECK(C_SELBG == C_SEP && C_SELTX == C_TEXT && !SEL_ON, "WaveX: the bar is the separator, no override");
	gfx_theme(15); CHECK(C_SELBG == RGB(255, 255, 0) && C_SELTX == RGB(0, 0, 0) && SEL_ON, "back to Outdoor");
	gfx_theme(6); CHECK(C_SELBG == RGB(176, 176, 176) && C_SELTX == C_TEXT, "high contrast again");

	// Theme 11 (night amber) remaps through gfx_out(): red and blue join the amber
	// scale, while WaveX passes colours through untouched
	gfx_theme(11);
	CHECK(gfx_out(C_RED) == RGB(0xCC, 0x11, 0x00), "amber: red is the danger colour");
	CHECK(gfx_out(C_BLUE) == RGB(0x99, 0x4B, 0x24), "amber: blue joins the amber accent");
	gfx_theme(0);
	CHECK(gfx_out(C_RED) == C_RED, "WaveX: red passes through");

	// Restoration: the palette before a switch comes back exactly
	gfx_theme(3); grab(); color_t before_out = gfx_out_mode;
	gfx_theme(11); CHECK(!same(), "a switch changes the palette");
	gfx_theme(3); CHECK(same() && gfx_out_mode == before_out, "restored to the theme that was");
	// The remap cache is reset by the switch, but 1 is a legal colour (RGB(0,0,8)):
	// the first conversion of colour 1 after restoring theme 11 is remapped by
	// brightness to the background, not returned unmapped from the reset cache
	gfx_theme(11); CHECK(gfx_out(RGB(0, 0, 8)) == C_BG, "amber: colour 1 remaps right after the switch");
	gfx_theme(10); grab(); before_out = gfx_out_mode;
	gfx_theme(15); gfx_theme(10); CHECK(same() && gfx_out_mode == before_out, "restored from Outdoor to the APRS+ dark");

	// A bad theme index falls back to WaveX rather than reading past the table
	gfx_theme(0); grab();
	gfx_theme(-1); CHECK(same(), "a negative theme is WaveX");
	gfx_theme(16); CHECK(same(), "a theme past the table is WaveX");

	printf("theme_test: %d checks, %d failed\n", checks, fails);
	return fails != 0;
}
