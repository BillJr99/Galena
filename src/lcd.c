// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32 display: the 240 x 320 ST7789-class panel on the HR_C7000's i8080 controller, RGB565.
#include "hw.h"
#include "gfx.h"

void knob_sample(void);		// main.c: the knob read during long draws, so its clicks aren't lost (PR #245)

static inline void lcd_wait(void) { for (volatile int i = 0; i < 2; i++) {} }
static void cmd(uint8_t c) { LCD_CMD = c; lcd_wait(); }
static void dat(uint8_t d) { LCD_DATA = d; lcd_wait(); }

static void seq(uint8_t c, const uint8_t *p, int n) { cmd(c); while (n--) dat(*p++); }

void lcd_bus_on(void)	{ IO_DIPLEX2 &= 0xFFF80107u; }	// CS RS WR DB0-DB7 to the controller
void lcd_bus_off(void)	{ IO_DIPLEX2 |= 0x0000FE00u; }	// DB0-DB6 back to GPIO (the keypad rows share them)

void disp_init(void)
{
	pin_out(PIN_LCD_RD, 1);
	pin_out(PIN_LCD_RST, 1); delay_ms(120);
	pin_out(PIN_LCD_RST, 0); delay_ms(120);
	pin_out(PIN_LCD_RST, 1); delay_ms(120);
	lcd_bus_on();
	LCD_CFG = 0x303;
	LCD_EN |= 1;
	for (int i = 0; i < 100000 && !(LCD_EN & 2); i++) {}

	cmd(0x11); delay_ms(120);					// sleep out
	static const uint8_t porch[] = { 0x0C, 0x0C, 0x00, 0x33, 0x33 };
	static const uint8_t gp[] = { 0x70, 0x03, 0x08, 0x07, 0x08, 0x15, 0x30, 0x54, 0x47, 0x3A, 0x15, 0x14, 0x2B, 0x2E };
	static const uint8_t gn[] = { 0x70, 0x06, 0x0A, 0x09, 0x06, 0x03, 0x2F, 0x44, 0x47, 0x38, 0x12, 0x15, 0x29, 0x2F };
	seq(0xB2, porch, 5);
	cmd(0x35); dat(0x00);						// tearing line
	cmd(0x36); dat(0xC0);						// rotated to the case
	cmd(0x3A); dat(0x05);						// 16 bits a pixel
	cmd(0xB7); dat(0x56);
	cmd(0xBB); dat(0x17);
	cmd(0xC0); dat(0x2C);
	cmd(0xC2); dat(0x01);
	cmd(0xC3); dat(0x0B);
	cmd(0xC6); dat(0xEF);
	cmd(0xD0); dat(0xA7);
	cmd(0xD0); dat(0xA4); dat(0xA1);
	cmd(0xD6); dat(0xA1);
	seq(0xE0, gp, 14);
	seq(0xE1, gn, 14);
	cmd(0x21);							// inversion: the panel needs it for true colours
	disp_window(0, 0, LCD_W, LCD_H);
	disp_color(0, (uint32_t)LCD_W * LCD_H);
	cmd(0x29);							// display on
}

// 1.8 (#215: after a PC link session the screen stayed black and the keys seemed dead until a restart):
// the panel is told again that it is awake and on, with the controller's bus set up, before a full redraw.
// Harmless when it already is (sleep out on an awake panel does nothing)
void disp_wake(void)
{
	lcd_bus_on();
	LCD_CFG = 0x303;
	LCD_EN |= 1;
	for (int i = 0; i < 100000 && !(LCD_EN & 2); i++) {}
	cmd(0x11); delay_ms(5);
	cmd(0x29);
}

void disp_window(int x, int y, int w, int h)
{
	int x1 = x + w - 1, y1 = y + h - 1;
	cmd(0x2A); dat((uint8_t)(x >> 8)); dat((uint8_t)x); dat((uint8_t)(x1 >> 8)); dat((uint8_t)x1);
	cmd(0x2B); dat((uint8_t)(y >> 8)); dat((uint8_t)y); dat((uint8_t)(y1 >> 8)); dat((uint8_t)y1);
	cmd(0x2C);
}

void disp_color(color_t c, uint32_t n)
{
	c = gfx_out(c);
	uint8_t hi = (uint8_t)(c >> 8), lo = (uint8_t)c;
	while (n--) { dat(hi); dat(lo); if (!(n & 255)) knob_sample(); }
}

void disp_push(const color_t *px, uint32_t n)
{
	while (n--) { color_t c = gfx_out(*px++); dat((uint8_t)(c >> 8)); dat((uint8_t)c); if (!(n & 255)) knob_sample(); }
}
