// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32 keys: a 5 x 4 matrix whose rows are the LCD's data lines DB0-DB4, plus SK1/SK2 (a column low with no
// row driven) and PTT.
#include "hw.h"
#include "ui.h"

void lcd_bus_on(void);
void lcd_bus_off(void);

static const uint8_t matrix[5][4] = {
	{ K_OK, K_3, K_2, K_1 },
	{ K_P1, K_6, K_5, K_4 },
	{ K_P2, K_9, K_8, K_7 },
	{ K_BACK, K_HASH, K_0, K_STAR },
	{ K_UP, K_DOWN, K_NONE, K_NONE },
};

static int cols(void)	// bit c set: column c reads low (closed)
{
	int v = 0;
	for (int c = 0; c < 4; c++) if (!pin_get(PIN_COL1 + c)) v |= 1 << c;
	return v;
}

int keys_scan(void)
{
	int key = K_NONE;
	lcd_bus_off();
	for (int r = 0; r < 5; r++) pin_out(PIN_ROW0 + r, 1);
	delay_us(5);
	int idle = cols();		// low with no row driven: SK1 (column 3) or SK2 (column 4)
	if (idle & 4) key = K_SK1;
	else if (idle & 8) key = K_SK2;
	for (int r = 0; r < 5 && key == K_NONE; r++) {
		pin_set(PIN_ROW0 + r, 0);
		delay_us(5);
		int c = cols() & ~idle;
		pin_set(PIN_ROW0 + r, 1);
		for (int k = 0; k < 4; k++) if (c & (1 << k)) { key = matrix[r][k]; break; }
	}
	lcd_bus_on();
	if (key == K_NONE && !pin_get(PIN_PTT)) key = K_PTT;
	return key;
}
