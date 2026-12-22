// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: HR_C7000 (C-SKY CK803S) register addresses and board pins of the Baofeng DM-32UV.
#pragma once
#include <stdint.h>

#define REG(a)		(*(volatile uint32_t *)(a))

// System block (clocks, reset, IO mux)
#define SYS		0x11000000u
#define SYS_RSTN	REG(SYS + 0x000)
#define CLK_PLL		REG(SYS + 0x004)
#define CLK_GATES	REG(SYS + 0x02C)
#define LCSFC_BAUDR	REG(SYS + 0x030)
#define IO_DIPLEX0	REG(SYS + 0x034)
#define IO_DIPLEX1	REG(SYS + 0x038)
#define IO_DIPLEX2	REG(SYS + 0x03C)
#define QUAD_ENABLE	REG(SYS + 0x05C)

// Cache controller
#define CACHE_CR	REG(0xE000F000u)
#define CACHE_INV	REG(0xE000F004u)
#define CACHE_REGION0	REG(0xE000F008u)

// Watchdog
#define WDT		0x14010000u
#define WDT_LOCK	REG(WDT + 0x00)
#define WDT_EN		REG(WDT + 0x10)
#define WDT_KEY		0x5ADA7200u

// GPIO banks (DesignWare): pin index 0-31 A, 32-63 B, 64-95 C
#define GPIO_A		0x14020000u
#define GPIO_B		0x14100000u
#define GPIO_C		0x14110000u
#define GPIO_DR(b)	REG((b) + 0x00)
#define GPIO_DDR(b)	REG((b) + 0x04)
#define GPIO_IN(b)	REG((b) + 0x50)

// UART0 (programming cable, 16550 style, APB 84 MHz)
#define UART0		0x14030000u
#define U_THR(b)	REG((b) + 0x00)
#define U_DLL(b)	REG((b) + 0x00)
#define U_DLH(b)	REG((b) + 0x04)
#define U_FCR(b)	REG((b) + 0x08)
#define U_LCR(b)	REG((b) + 0x0C)
#define U_LSR(b)	REG((b) + 0x14)
#define U_USR(b)	REG((b) + 0x7C)

// i8080 LCD controller
#define LCD		0x12000000u
#define LCD_CMD		REG(LCD + 0x00)
#define LCD_DATA	REG(LCD + 0x04)
#define LCD_CFG		REG(LCD + 0x10)
#define LCD_EN		REG(LCD + 0x28)

// Board pins (index)
#define PIN_BACKLIGHT	0x0F
#define PIN_PWR_SENSE	0x10	// 1 = knob turned off
#define PIN_PWR_LATCH	0x11	// 1 = stay on
#define PIN_FLASH_CS	0x12
#define PIN_LED_GREEN	0x20
#define PIN_LED_RED	0x21
#define PIN_VHF_LNA	0x22
#define PIN_UHF_PA	0x23
#define PIN_UHF_LNA	0x24
#define PIN_KEY_LIGHT	0x28
#define PIN_PTT		0x2B
#define PIN_ENC_A	0x27	// the channel knob (rotary encoder): A and B
#define PIN_ENC_B	0x26
#define PIN_GPS_PWR	0x2C	// low = on
#define PIN_AUDIO_SEL	0x2E
#define PIN_COL1	0x31	// keypad columns 0x31-0x34, low = closed
#define PIN_AMP		0x35
#define PIN_VHF_PA	0x37
#define PIN_LCD_RST	0x42
#define PIN_LCD_RD	0x46
#define PIN_ROW0	0x47	// keypad rows 0x47-0x4B (LCD DB0-DB4)

static inline uint32_t pin_bank(int p) { return p < 32 ? GPIO_A : p < 64 ? GPIO_B : GPIO_C; }
static inline void pin_out(int p, int v)
{
	uint32_t b = pin_bank(p), m = 1u << (p & 31);
	GPIO_DDR(b) |= m;
	if (v) GPIO_DR(b) |= m; else GPIO_DR(b) &= ~m;
}
static inline void pin_set(int p, int v)
{
	uint32_t b = pin_bank(p), m = 1u << (p & 31);
	if (v) GPIO_DR(b) |= m; else GPIO_DR(b) &= ~m;
}
static inline void pin_input(int p) { GPIO_DDR(pin_bank(p)) &= ~(1u << (p & 31)); }
static inline int pin_get(int p) { return (GPIO_IN(pin_bank(p)) >> (p & 31)) & 1; }

void delay_us(uint32_t us);
void delay_ms(uint32_t ms);
