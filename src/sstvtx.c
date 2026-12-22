// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: SSTV transmit (1.5), the tones. The timings are the modes' published ones (N7CXI's "Proposal for SSTV
// mode specifications", as MMSSTV and the other programs send them): the leader and VIS code, then each line as
// sync pulses, porches and the colour scans, 1500 Hz black to 2300 Hz white. Martin and Scottie send green, blue, red;
// Robot sends the brightness (Y) and the colour differences (R-Y, B-Y; Robot 36 one of them a line, R-Y on the even
// lines), as the same full range YCbCr the receiver (sstv.c) turns back into colour.
// The frame is 320 pixels wide and 256 lines (240 for Robot); the bottom SSTVTX_BAR lines carry your callsign. A line
// is made when it is needed, from the start-up picture in the data flash (read a line at a time) or the test card;
// the line buffer is all the RAM it takes (and a line of red for Scottie, whose red follows the sync).
#include "sstvtx.h"
#include "flash.h"
#include "port.h"
#include "mini.h"

// ---- the modes: a line as parts (a tone, the sync pulse, a scan of one colour) ----
enum { P_END, P_TONE, P_SYNC, P_SEP, P_SCAN };	// P_SEP: Robot 36's separator, 1500 Hz before R-Y (even lines), 2300 before B-Y
enum { CH_R, CH_G, CH_B, CH_HELD, CH_Y, CH_RY, CH_BY, CH_C };	// CH_HELD: the red kept over the sync (Scottie); CH_C: R-Y or B-Y by the line
typedef struct { uint8_t what, ch; uint16_t v; uint32_t ns; } part_t;	// v: the tone (Hz) or the scan's samples (320, 160)
static const part_t martin[] = {
	{ P_SYNC, 0, 1200, 4862000 }, { P_TONE, 0, 1500, 572000 }, { P_SCAN, CH_G, 320, 0 }, { P_TONE, 0, 1500, 572000 },
	{ P_SCAN, CH_B, 320, 0 }, { P_TONE, 0, 1500, 572000 }, { P_SCAN, CH_R, 320, 0 }, { P_TONE, 0, 1500, 572000 }, { P_END, 0, 0, 0 } };
static const part_t scottie[] = {	// (the first line has a sync pulse before it as well: the "starting sync")
	{ P_TONE, 0, 1500, 1500000 }, { P_SCAN, CH_G, 320, 0 }, { P_TONE, 0, 1500, 1500000 }, { P_SCAN, CH_B, 320, 0 },
	{ P_SYNC, 0, 1200, 9000000 }, { P_TONE, 0, 1500, 1500000 }, { P_SCAN, CH_HELD, 320, 0 }, { P_END, 0, 0, 0 } };
static const part_t robot36[] = {
	{ P_SYNC, 0, 1200, 9000000 }, { P_TONE, 0, 1500, 3000000 }, { P_SCAN, CH_Y, 320, 0 },
	{ P_SEP, 0, 0, 4500000 }, { P_TONE, 0, 1900, 1500000 }, { P_SCAN, CH_C, 160, 0 }, { P_END, 0, 0, 0 } };
static const part_t robot72[] = {
	{ P_SYNC, 0, 1200, 9000000 }, { P_TONE, 0, 1500, 3000000 }, { P_SCAN, CH_Y, 320, 0 },
	{ P_TONE, 0, 1500, 4500000 }, { P_TONE, 0, 1900, 1500000 }, { P_SCAN, CH_RY, 160, 0 },
	{ P_TONE, 0, 2300, 4500000 }, { P_TONE, 0, 1900, 1500000 }, { P_SCAN, CH_BY, 160, 0 }, { P_END, 0, 0, 0 } };
typedef struct { const char *name; uint8_t vis; uint16_t lines; uint32_t px; const part_t *line; } txmode_t;	// px: a sample, ns
static const txmode_t modes[SSTVTX_NMODES] = {
	{ "Robot 36", 8, 240, 275000, robot36 }, { "Martin M1", 44, 256, 457600, martin }, { "Scottie S1", 60, 256, 432000, scottie },
	{ "Martin M2", 40, 256, 228800, martin }, { "Scottie S2", 56, 256, 275200, scottie }, { "Robot 72", 12, 240, 431250, robot72 },
};
static int okm(int m) { return m >= 0 && m < SSTVTX_NMODES ? m : 0; }
const char *sstvtx_name(int m) { return modes[okm(m)].name; }
int sstvtx_lines(int m) { return modes[okm(m)].lines; }
static uint32_t line_us(const txmode_t *m)
{
	uint32_t ns = 0;
	for (const part_t *p = m->line; p->what != P_END; p++) ns += p->what == P_SCAN ? p->v * m->px : p->ns;
	return ns / 1000u;
}
static uint32_t sync_ns(const txmode_t *m)
{
	for (const part_t *p = m->line; p->what != P_END; p++) if (p->what == P_SYNC) return p->ns;
	return 9000000u;
}
uint32_t sstvtx_ms(int m)		// (Scottie: and its starting sync)
{
	const txmode_t *t = &modes[okm(m)];
	return 910u + (t->line[0].what == P_SYNC ? 0 : sync_ns(t) / 1000000u) + (t->lines * line_us(t) + 999u) / 1000u;
}

// ---- the frame ----
static uint16_t line[SSTVTX_W];		// the line being sent (or previewed)
static uint8_t held[SSTVTX_W];		// Scottie: the line's red, sent after the sync (when the next line is already made)
static char call[10];
static const font_t *f_label, *f_title;
static uint8_t m_i, pic_i, have_pic;
#define RGB565(r, g, b) ((uint16_t)(((r) & 0xF8) << 8 | ((g) & 0xFC) << 3 | (b) >> 3))
static uint16_t blend(uint16_t fg, uint16_t bg, int a)	// a: 0..15 (the fonts' coverage)
{
	int r = ((fg >> 11) * a + (bg >> 11) * (15 - a) + 7) / 15, g = (((fg >> 5) & 63) * a + ((bg >> 5) & 63) * (15 - a) + 7) / 15;
	int b = ((fg & 31) * a + (bg & 31) * (15 - a) + 7) / 15;
	return (uint16_t)(r << 11 | g << 5 | b);
}
static uint16_t mix(uint16_t a, uint16_t b, int f)	// f / 256 of the way from a to b
{
	if (!f || a == b) return a;
	int r = ((a >> 11) * (256 - f) + (b >> 11) * f + 128) >> 8, g = (((a >> 5) & 63) * (256 - f) + ((b >> 5) & 63) * f + 128) >> 8;
	int c = ((a & 31) * (256 - f) + (b & 31) * f + 128) >> 8;
	return (uint16_t)(r << 11 | g << 5 | c);
}
static const glyph_t *glyph(const font_t *f, char c)
{
	for (int i = 0; i < f->n; i++) if (f->g[i].ch == (uint8_t)c) return &f->g[i];
	return 0;
}
static int text_w(const font_t *f, const char *s, int scale)
{
	int w = 0;
	for (; *s; s++) { const glyph_t *g = glyph(f, *s); if (g) w += g->adv; }
	return w * scale;
}
static void text_row(const font_t *f, const char *s, int scale, int x, int r, uint16_t fg)	// row r of a text (scaled) over the line
{
	if (!f || r < 0 || r / scale >= f->h) return;
	r /= scale;
	for (; *s; s++) {
		const glyph_t *g = glyph(f, *s);
		if (!g) continue;
		const uint8_t *b = f->bits + g->off + r * ((g->w + 1) / 2);
		for (int k = 0; k < g->w; k++) {
			int a = k & 1 ? b[k / 2] & 15 : b[k / 2] >> 4;
			for (int d = 0; a && d < scale; d++) {
				int xx = x + (g->x0 + k) * scale + d;
				if (xx >= 0 && xx < SSTVTX_W) line[xx] = blend(fg, line[xx], a);
			}
		}
		x += g->adv * scale;
	}
}
static void fill(int x0, int x1, uint16_t c) { for (int x = x0; x < x1; x++) line[x] = c; }
static void card(int y, int ph)		// the test card: colour bars, grey steps, the name
{
	static const uint16_t bars[8] = { RGB565(255, 255, 255), RGB565(255, 255, 0), RGB565(0, 255, 255), RGB565(0, 255, 0),
		RGB565(255, 0, 255), RGB565(255, 0, 0), RGB565(0, 0, 255), RGB565(0, 0, 0) };
	int b1 = ph * 11 / 20, b2 = ph * 14 / 20;
	if (y < b1) { for (int i = 0; i < 8; i++) fill(i * 40, i * 40 + 40, bars[i]); return; }
	if (y < b2) { for (int i = 0; i < 16; i++) { int v = i * 17; fill(i * 20, i * 20 + 20, RGB565(v, v, v)); } return; }
	fill(0, SSTVTX_W, RGB565(0, 72, 140));
	if (f_title) {
		const char *t = "WaveX";
		int top = b2 + (ph - b2 - f_title->asc * 2) / 2 - 2;
		text_row(f_title, t, 2, (SSTVTX_W - text_w(f_title, t, 2)) / 2, y - top, RGB565(255, 255, 255));
	}
}
static void picture(int y, int ph)	// the start-up picture (240 x 320, upright): whole with bars at the sides, or filling the frame
{
	uint16_t *src = line + 80;		// its row is read into the line's last 240 pixels and spread from there
	int w, x0, sy;
	if (pic_i == SSTVTX_WHOLE) { w = 240 * ph / 320; x0 = (SSTVTX_W - w) / 2; sy = y * 320 / ph; }
	else { w = SSTVTX_W; x0 = 0; sy = (320 - ph * 3 / 4) / 2 + y * 3 / 4; }
	if (!flash_read(BOOT_IMG_ADDR + 16u + (uint32_t)sy * 480u, src, 480)) { fill(0, SSTVTX_W, 0); return; }
	// (in place, left to right: the source pixels read are always to the right of the ones written)
	for (int x = 0; x < w; x++) {
		uint32_t p = (uint32_t)x * 240u * 256u / (uint32_t)w;
		int i = (int)(p >> 8);
		line[x0 + x] = mix(src[i], src[i < 239 ? i + 1 : i], (int)(p & 255));
	}
	fill(0, x0, 0); fill(x0 + w, SSTVTX_W, 0);
}
static void make(int y)			// line y of the frame into line[]
{
	int ph = modes[m_i].lines - SSTVTX_BAR;
	if (y >= ph) {				// the callsign's bar
		fill(0, SSTVTX_W, RGB565(24, 24, 28));
		if (f_label) text_row(f_label, call, 1, (SSTVTX_W - text_w(f_label, call, 1)) / 2, y - ph, RGB565(255, 255, 255));
		return;
	}
	if (pic_i == SSTVTX_CARD || !have_pic) card(y, ph);
	else picture(y, ph);
}
int sstvtx_have_picture(void)
{
	uint8_t h[8];
	return flash_read(BOOT_IMG_ADDR, h, sizeof h) && !memcmp(h, "WXBI", 4) && (h[4] | h[5] << 8) == 240 && (h[6] | h[7] << 8) == 320;
}
void sstvtx_setup(int mode, int pic, const char *c, const font_t *label, const font_t *title)
{
	m_i = (uint8_t)okm(mode); pic_i = (uint8_t)(pic >= 0 && pic < SSTVTX_NPICS ? pic : SSTVTX_CARD);
	have_pic = (uint8_t)sstvtx_have_picture();
	int n = 0;
	while (c && c[n] && n < (int)sizeof call - 1) { call[n] = c[n]; n++; }
	call[n] = 0;
	f_label = label; f_title = title;
}
const uint16_t *sstvtx_row(int y) { make(y); return line; }
const uint16_t *sstvtx_row_w(int y, int w)
{
	make(y);
	for (int k = 0; k < w && w <= SSTVTX_W; k++) line[k] = line[k * SSTVTX_W / w];	// (in place: k * 320 / w is never behind k)
	return line;
}

// ---- the colours as tones ----
static void rgb(uint16_t c, int *r, int *g, int *b) { *r = (c >> 11) << 3 | c >> 13; *g = ((c >> 5) & 63) << 2 | ((c >> 9) & 3); *b = (c & 31) << 3 | ((c >> 2) & 7); }
static int clamp8(int v) { return v < 0 ? 0 : v > 255 ? 255 : v; }
static int value(int ch, int x, int n, int y)		// sample x of a scan of n samples: 0 (black) .. 255 (white)
{
	int r, g, b;
	if (ch == CH_HELD) return held[x];
	if (n == 160) {				// a colour difference at half the width: two pixels' average
		int r2, g2, b2;
		rgb(line[2 * x], &r, &g, &b); rgb(line[2 * x + 1], &r2, &g2, &b2);
		r = (r + r2 + 1) / 2; g = (g + g2 + 1) / 2; b = (b + b2 + 1) / 2;
	} else rgb(line[x], &r, &g, &b);
	if (ch == CH_C) ch = y & 1 ? CH_BY : CH_RY;
	switch (ch) {
	case CH_R: return r;
	case CH_G: return g;
	case CH_B: return b;
	case CH_Y: return (77 * r + 150 * g + 29 * b + 128) >> 8;
	case CH_RY: return clamp8(128 + ((128 * r - 107 * g - 21 * b + 128) >> 8));
	default: return clamp8(128 + ((-43 * r - 85 * g + 128 * b + 128) >> 8));	// B-Y
	}
}
static uint16_t hz_of(int v) { return (uint16_t)(1500 + ((2 * v + 1) * 25 + 8) / 16); }	// the middle of the receiver's step

// ---- sending ----
uint32_t sstvtx_ticks(uint32_t ns, uint32_t *rem)
{
	*rem += ns % 1000u * 84u;		// (ticks x 1000 not yet whole ticks)
	uint32_t t = ns / 1000u * 84u + *rem / 1000u;
	*rem %= 1000u;
	return t;
}
static uint8_t st, pre, part, need, keep;	// st: 0 the leader and VIS code, 1 the lines, 2 done
static int16_t y_now, y_load;
static uint16_t x_now;
void sstvtx_start(void) { st = 0; pre = 0; part = 0; need = 0; keep = 0; y_now = -1; x_now = 0; }
static void load(void)			// at a sync pulse: the line (or for Scottie the next one) made
{
	if (keep) for (int x = 0; x < SSTVTX_W; x++) { int r, g, b; rgb(line[x], &r, &g, &b); held[x] = (uint8_t)r; }
	if (y_load < modes[m_i].lines) make(y_load);
}
int sstvtx_next(sstvtx_tone_t *t)
{
	const txmode_t *m = &modes[m_i];
	if (need) { need = 0; load(); }
	t->sync = 0;
	if (st == 0) {
		t->line = -1;
		if (pre < 13) {			// leader 300 ms, break 10 ms, leader 300 ms, start bit, 7 bits (the lowest first) and even
			int code = m->vis, ones = 0;	// parity (1100 Hz a 1, 1300 Hz a 0), stop bit
			for (int i = 0; i < 7; i++) ones += code >> i & 1;
			code |= (ones & 1) << 7;
			if (pre == 0 || pre == 2) { t->hz = 1900; t->ns = 300000000u; }
			else if (pre == 1) { t->hz = 1200; t->ns = 10000000u; }
			else if (pre == 3 || pre == 12) { t->hz = 1200; t->ns = 30000000u; }
			else { t->hz = (code >> (pre - 4) & 1) ? 1100 : 1300; t->ns = 30000000u; }
			pre++;
			return 1;
		}
		st = 1; y_now = 0; part = 0; x_now = 0;
		if (m->line[0].what != P_SYNC) {	// Scottie: the starting sync, the first line made meanwhile
			t->hz = 1200; t->ns = sync_ns(m); t->sync = 1; t->line = 0;
			need = 1; keep = 0; y_load = 0;
			return 1;
		}
	}
	if (st != 1) return 0;
	for (;;) {
		const part_t *p = &m->line[part];
		t->line = y_now;
		if (p->what == P_END) {
			part = 0; x_now = 0;
			if (++y_now >= m->lines) { st = 2; return 0; }
			continue;
		}
		if (p->what == P_SCAN) {
			if (x_now >= p->v) { part++; x_now = 0; continue; }
			t->hz = hz_of(value(p->ch, x_now, p->v, y_now)); t->ns = m->px;
			x_now++;
			return 1;
		}
		t->hz = p->what == P_SEP ? (y_now & 1 ? 2300 : 1500) : p->v;
		t->ns = p->ns;
		if (p->what == P_SYNC) {		// the next line is made in the next call (inside this pulse)
			t->sync = 1; need = 1;
			keep = part > 0;		// Scottie: the sync is mid-line, the red after it still to send
			y_load = (int16_t)(part > 0 ? y_now + 1 : y_now);
		}
		part++;
		return 1;
	}
}
