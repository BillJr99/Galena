// SPDX-License-Identifier: GPL-3.0-or-later
// The exported pixel entry points: gfx_out_px with no output remap (gfx_out_mode 0) and gfx_icon with a size past
// its 64 px row buffer. Build with -fsanitize=address: with theme 0 gfx_out_px indexes to[-1], and an 80 px icon
// makes disp_push read px[64..79] off the end of the stack row.
#include <stdio.h>
#include <stdint.h>
#include "gfx.h"

static int checks, fails;
#define CHECK(c, ...) do { checks++; if (!(c)) { fails++; printf("FAIL "); printf(__VA_ARGS__); printf("\n"); } } while (0)

static uint32_t pushed;
static color_t sink[256];
void disp_window(int x, int y, int w, int h) { (void)x; (void)y; (void)w; (void)h; }
void disp_color(color_t c, uint32_t n) { (void)c; (void)n; }
void disp_push(const color_t *px, uint32_t n) { for (uint32_t i = 0; i < n; i++) sink[pushed++ % 256] = px[i]; }

int main(void)
{
	gfx_theme(0);		// WaveX: no output remap
	CHECK(gfx_out_mode == 0, "theme 0 has no output remap");
	CHECK(gfx_out_px(C_BLUE) == C_BLUE, "gfx_out_px passes a colour through with no remap");
	// an 80 px icon: the row buffer holds 64 entries, so the size must be bounded to it
	static const uint8_t mask[80 * 40] = { 0 };	// 80 rows, 80 px packed two a byte
	pushed = 0;
	gfx_icon(0, 0, mask, 80, C_WHITE, C_BG);
	CHECK(pushed == 64 * 64, "an 80 px icon draws 64 px rows, %u pushed", pushed);
	printf("gfx_px_test: %d checks, %d failed\n", checks, fails);
	return fails != 0;
}
