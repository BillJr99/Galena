// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32 board start-up: power latch, watchdog, IO mux and pins, a timer for delays, the debug serial port.
#include "hw.h"
#include "board.h"
#include "port.h"

// Timer 1 (DesignWare): free running down from 0xFFFFFFFF at APB 84 MHz
#define T1_LOAD		REG(0x14000000u + 0x00)
#define T1_VALUE	REG(0x14000000u + 0x04)
#define T1_CTRL		REG(0x14000000u + 0x08)
#define TICKS_US	84u

static uint32_t now_ticks(void) { return 0xFFFFFFFFu - T1_VALUE; }

void delay_us(uint32_t us)
{
	uint32_t t0 = now_ticks(), n = us * TICKS_US;
	while (now_ticks() - t0 < n) {}
}

void delay_ms(uint32_t ms) { while (ms--) delay_us(1000); }

uint32_t millis(void)
{
	static uint32_t last, ms, frac;
	uint32_t t = now_ticks(), d = t - last;
	last = t;
	frac += d;
	ms += frac / (TICKS_US * 1000u);
	frac %= TICKS_US * 1000u;
	return ms;
}

// Debug text on the programming cable (UART0, 115200 8N1)
// 1.1.1: the divisor from the clock the loader really left (PLL word at SYS+0x10: 24 MHz / refdiv * fbdiv / postdiv1 /
// postdiv2, APB half of it), 45 when it reads as anything unexpected; and the divisor latch written only while the UART
// is idle (it ignores LCR while busy, and the cable's RX line is also the PTT line: a busy line at start-up left the
// loader's speed in place and the website could not hear the radio)
uint32_t board_sys_mhz, board_uart_div = 45;
void dbg_init(void)
{
	uint32_t pll = REG(SYS + 0x010), ref = (pll >> 18) & 0x3F, fb = (pll >> 6) & 0xFFF, p1 = (pll >> 3) & 7, p2 = pll & 7;
	uint32_t div = 45;
	if (ref && p1 && p2) {
		uint32_t hz = 24000000u / ref * fb / p1 / p2;
		board_sys_mhz = hz / 1000000u;
		if ((REG(SYS + 0x024) & 0x0F) == 2 && hz >= 48000000u && hz <= 240000000u)
			div = hz / 2u / 16u / 115200u;	// truncated, as the 45 for 84 MHz always was
	}
	board_uart_div = div;
	for (int i = 0; i < 200000 && (U_USR(UART0) & 1u); i++) (void)U_THR(UART0);	// idle first (reading drains)
	U_LCR(UART0) = 0x83;
	U_DLL(UART0) = div & 0xFF;
	U_DLH(UART0) = (div >> 8) & 0xFF;
	U_LCR(UART0) = 0x03;
	if (U_LCR(UART0) != 0x03) { for (int i = 0; i < 200000 && (U_USR(UART0) & 1u); i++) (void)U_THR(UART0);
		U_LCR(UART0) = 0x83; U_DLL(UART0) = div & 0xFF; U_DLH(UART0) = (div >> 8) & 0xFF; U_LCR(UART0) = 0x03; }
	U_FCR(UART0) = 0x07;
}

void dbg_putc(char c)
{
	for (int i = 0; i < 100000 && !(U_USR(UART0) & 2u); i++) {}
	U_THR(UART0) = (uint8_t)c;
}

void dbg_puts(const char *s) { while (*s) { if (*s == '\n') dbg_putc('\r'); dbg_putc(*s++); } }
// 1.7 (Eric, PR #157): the radio's battery-backed clock (RTC) on the DM-32, over the RTC I2C at 0x14080000.
// Its 7 registers: seconds, minutes, hours, the day (days from 1 Jan 1970, low and high byte), control
// (bits 1-2: 2 running) and valid (bit 0). Taken from WaveX 1.7 e57b8ac, GPL-3.0-or-later.
#define RTC_I2C(offset) REG(0x14080000u + (offset))
#define RTC_I2C_ENABLE RTC_I2C(0x6C)
#define RTC_I2C_STATUS RTC_I2C(0x70)
#define RTC_I2C_START  RTC_I2C(0xA0)
#define RTC_I2C_DATA   RTC_I2C(0x10)

static int rtc_i2c_wait(volatile uint32_t *reg, uint32_t mask, uint32_t value)
{
	uint32_t start = millis();
	while ((*reg & mask) != value) if (millis() - start >= 5u) return 0;
	return 1;
}

static int rtc_probe_read(uint8_t addr, uint8_t *value)
{
	uint32_t start = millis();
	while (RTC_I2C_STATUS & 8u) {
		(void)RTC_I2C_DATA;
		if (millis() - start >= 5u) return 0;
	}
	(void)RTC_I2C(0x40);
	RTC_I2C(0x04) = 0x70;
	RTC_I2C_ENABLE = 1;
	RTC_I2C_DATA = addr;
	RTC_I2C_DATA = 0x100;
	RTC_I2C_START = 1;
	int ok = rtc_i2c_wait(&RTC_I2C_STATUS, 8u, 8u);
	if (ok) *value = (uint8_t)RTC_I2C_DATA;
	RTC_I2C_START = 0;
	RTC_I2C_ENABLE = 0;
	return rtc_i2c_wait(&RTC_I2C(0x9C), 1u, 0) && ok;
}

static int rtc_i2c_setup(void)
{
	RTC_I2C_ENABLE = 0;
	if (!rtc_i2c_wait(&RTC_I2C(0x9C), 1u, 0)) return 0;
	RTC_I2C_START = 0;
	RTC_I2C(0x00) = 0x65;
	RTC_I2C(0x1C) = 0x61;
	RTC_I2C(0x20) = 0x68;
	RTC_I2C(0x30) = 0;
	RTC_I2C(0x38) = 6;
	RTC_I2C(0x3C) = 6;
	return 1;
}

int board_rtc_read(uint8_t values[7])
{
	static const uint8_t regs[] = { 0x00, 0x01, 0x02, 0x03, 0x04, 0x11, 0x12 };
	if (!rtc_i2c_setup()) return 0;
	for (unsigned attempt = 0; attempt < 3; attempt++) {
		for (unsigned index = 0; index < sizeof regs; index++)
			if (!rtc_probe_read(regs[index], &values[index])) return 0;
		uint8_t seconds;
		if (!rtc_probe_read(regs[0], &seconds)) return 0;
		if (seconds == values[0]) return 1;
	}
	return 0;
}

static int rtc_write_reg(uint8_t addr, uint8_t value)
{
	(void)RTC_I2C(0x40);
	RTC_I2C(0x04) = 0x70;
	RTC_I2C_ENABLE = 1;
	RTC_I2C_DATA = addr;
	RTC_I2C_DATA = value;
	RTC_I2C_START = 1;
	int ok = rtc_i2c_wait(&RTC_I2C_STATUS, 5u, 4u) && !(RTC_I2C(0x34) & (1u << 6));
	RTC_I2C_START = 0;
	RTC_I2C_ENABLE = 0;
	return rtc_i2c_wait(&RTC_I2C(0x9C), 1u, 0) && ok;
}

static int rtc_matches(const uint8_t rtc[7], uint16_t day, uint8_t hour, uint8_t minute, uint8_t second, int earliest, int latest)
{
	if ((rtc[5] & 6u) != 2u || rtc[2] > 23 || rtc[1] > 59 || rtc[0] > 59) return 0;
	int day_delta = (rtc[3] | (rtc[4] << 8)) - day;
	if (day_delta < -1 || day_delta > 1) return 0;
	int elapsed = day_delta * 86400 + (rtc[2] - hour) * 3600 + (rtc[1] - minute) * 60 + rtc[0] - second;
	return elapsed >= earliest && elapsed <= latest;
}

#ifdef WAVEX_RTC_PROBE
static void rtc_dump(const char *label, const uint8_t *values, unsigned count)
{
	static const char hex[] = "0123456789ABCDEF";
	dbg_puts(label);
	for (unsigned index = 0; index < count; index++) {
		dbg_putc(' ');
		dbg_putc(hex[values[index] >> 4]);
		dbg_putc(hex[values[index] & 15]);
	}
	dbg_putc('\r'); dbg_putc('\n');
}
#endif

int board_rtc_write(uint16_t day, uint8_t hour, uint8_t minute, uint8_t second)
{
	uint8_t before[7], rtc[7];
	if (hour > 23 || minute > 59 || second > 59 || !board_rtc_read(before)) {
		dbg_puts("RTC save: no initial snapshot\n");
		return RTC_WRITE_FAILED;
	}
	if ((before[6] & 1u) && rtc_matches(before, day, hour, minute, second, -1, 1)) return RTC_WRITE_IN_SYNC;
	uint32_t started = millis();
	const char *failure = "RTC save: could not clear validity\n";
	const uint8_t load[] = { second, minute, hour, (uint8_t)day, (uint8_t)(day >> 8) };
	if (!rtc_write_reg(0x12, 0)) goto failed;
	failure = "RTC save: could not write load registers\n";
	for (unsigned index = 0; index < sizeof load; index++)
		if (!rtc_write_reg((uint8_t)(0x0C + index), load[index])) goto failed;
	failure = "RTC save: could not trigger load\n";
	if (!rtc_write_reg(0x11, 0x06)) goto failed;
	failure = "RTC save: could not read back loaded time\n";
	uint32_t start = millis();
	do {
		if (!board_rtc_read(rtc)) goto failed;
	} while ((rtc[5] & 4u) && millis() - start < 100u);
	failure = "RTC save: loaded counters did not match\n";
	if (!rtc_matches(rtc, day, hour, minute, second, 0, 1)) {
#ifdef WAVEX_RTC_PROBE
		rtc_dump("RTC save: before (sec min hour day-lo day-hi control valid):", before, sizeof before);
		rtc_dump("RTC save: requested (sec min hour day-lo day-hi):", load, sizeof load);
		rtc_dump("RTC save: readback (sec min hour day-lo day-hi control valid):", rtc, sizeof rtc);
#endif
		goto failed;
	}
	failure = "RTC save: could not verify validity\n";
	if (rtc_write_reg(0x12, 1) && rtc_probe_read(0x12, &rtc[6]) && (rtc[6] & 1u)) return RTC_WRITE_UPDATED;

failed:
	dbg_puts(failure);
	uint16_t old_day = (uint16_t)(before[3] | (before[4] << 8));
	if ((before[6] & 1u) && rtc_matches(before, old_day, before[2], before[1], before[0], 0, 0) &&
	    board_rtc_read(rtc) && !(rtc[6] & 1u) &&
	    rtc_matches(rtc, old_day, before[2], before[1], before[0], 0, (int)((millis() - started) / 1000u) + 1) &&
	    rtc_write_reg(0x12, 1) && rtc_probe_read(0x12, &rtc[6]) && (rtc[6] & 1u)) {
		dbg_puts("RTC save: previous clock still running, validity restored\n");
	}
	return RTC_WRITE_FAILED;
}

#ifdef WAVEX_RTC_PROBE
void board_rtc_probe(void)
{
	uint8_t values[7];
	if (!board_rtc_read(values)) { dbg_puts("RTC probe: no stable read\n"); return; }
	rtc_dump("RTC raw (sec min hour day-lo day-hi control valid):", values, sizeof values);
}
#endif


// ---- interrupts ----
void irq_entry(void);
irq_fn irq_table[64];
void irq_set(int source, irq_fn fn)
{
	irq_enable(source, 0);
	irq_table[source] = fn;
}
void irq_enable(int source, int on)
{
	uint32_t psr = irq_off();
	volatile uint32_t *mask = (volatile uint32_t *)(source < 32 ? 0x17000008u : 0x17000068u);
	uint32_t bit = 1u << (source & 31);
	*mask = on ? (*mask & ~bit) : (*mask | bit);
	irq_restore(psr);
}
// Copyright (C) 2026 Manuel - EA7JRS: the CPUID register (cr<13, 0>) gives a word each time it is read (its index in
// the top bits), as Linux reads it on every C-SKY V2 core: the family and the model say whether the core has the DSP or
// the FPU extensions the compiler could use (built for plain ck803s now)
void board_cpuid(uint32_t w[4])
{
	for (int i = 0; i < 4; i++) __asm__ volatile ("mfcr %0, cr<13, 0>" : "=r"(w[i]));
}
uint32_t irq_off(void) { uint32_t p; __asm__ volatile ("mfcr %0, psr\n\tpsrclr ie" : "=r"(p) :: "memory"); return p; }
void irq_restore(uint32_t p) { __asm__ volatile ("mtcr %0, psr" :: "r"(p) : "memory"); }
void irq_on(void) { __asm__ volatile ("psrset ee, ie" ::: "memory"); }

// Traps: every exception lands here; the red LED says something went wrong
static uint32_t vectors[256] __attribute__((aligned(1024)));
// 1.1: the crash log and the watchdog. A trap writes what happened (the exception and where) to RAM that a reset
// keeps, then restarts the radio; the next start shows it (Tools > Radio check). Three crashes within a few seconds
// of starting: the radio stops with the red LED on, as before, instead of restarting over and over.
crash_t crash_log __attribute__((section(".noinit")));
static void wd_go(uint32_t ticks)
{
	REG(WDT + 0x00) = WDT_KEY; REG(WDT + 0x10) = 0;
	REG(WDT + 0x04) = (uint32_t)(((1ull << 35) - ticks) >> 32) & 7u;
	REG(WDT + 0x08) = (uint32_t)((1ull << 35) - ticks);
	REG(WDT + 0x0C) = 0x03F80000u;
	REG(WDT + 0x14) = 0x55AADD22u;
	REG(WDT + 0x10) = 1;
	REG(WDT + 0x00) = 0;
}
static int wd_on;
void wd_start(void)		// about 4 s with no wd_feed: a restart
{
	if (crash_log.magic != CRASH_MAGIC) { crash_log.magic = CRASH_MAGIC; crash_log.vec = 0; crash_log.pc = 0; crash_log.quick = 0; crash_log.wd_quick = 0; crash_log.count = 0; crash_log.stack_low = 0xFFFF; }
	if (crash_log.wd_quick >= 2) return;	// restarted twice right after starting: the watchdog stays off this time
	crash_log.wd_quick++;
	wd_go(336000000u);
	wd_on = 1;
}
void wd_stop(void) { REG(WDT + 0x00) = WDT_KEY; REG(WDT + 0x10) = 0; REG(WDT + 0x00) = 0; wd_on = 0; }
int wd_active(void) { return wd_on; }
void wd_arm_tmp(void)			// a short guard around a call this code does not own (the codec module): no wd_quick, so a
{						// module that hangs restarts once, the .noinit mark then skips it
	wd_go(336000000u); wd_on = 1;
}
void wd_feed(void) { if (wd_on) { REG(WDT + 0x00) = WDT_KEY; REG(WDT + 0x14) = 0x55AADD22u; REG(WDT + 0x00) = 0; } }
void wd_up_10s(void) { crash_log.quick = 0; crash_log.wd_quick = 0; }	// 10 s up: not a crash loop
// 1.3: a crash restarted the radio, and on this radio a restart lets go of the power latch: it simply went dark,
// with nothing to report. Now the crash is shown on the screen (which exception and where) and the radio waits for
// the knob to be turned off, a minute at most. A second crash while that is on the screen restarts as before.
void trap_entry(void);
void lcd_bus_on(void);
void ui_crash_screen(uint32_t vec, uint32_t pc);
void power_off(void);
void backlight_full(void);
void trap_c(void)
{
	static uint8_t depth;
	uint32_t psr, epc;
	__asm__ volatile ("mfcr %0, psr" : "=r"(psr));
	__asm__ volatile ("mfcr %0, epc" : "=r"(epc));
	REG(0x140F000Cu) = 0;		// PA drive (DAC B) off
	pin_out(PIN_UHF_PA, 0);
	pin_out(PIN_VHF_PA, 0);
	pin_out(PIN_AMP, 0);		// and the speaker
	pin_out(PIN_LED_RED, 1);
	dbg_puts("\nWaveX: trap\n");
	if (crash_log.magic != CRASH_MAGIC) { crash_log.magic = CRASH_MAGIC; crash_log.quick = 0; crash_log.wd_quick = 0; crash_log.count = 0; crash_log.stack_low = 0xFFFF; }
	crash_log.vec = (uint8_t)(psr >> 16); crash_log.pc = epc; crash_log.count++; crash_log.fresh = 1;
	if (depth++) { wd_go(24000u); for (;;) {} }	// a crash while showing a crash: restart now
	wd_stop();			// (a running watchdog would restart in the middle of the message)
	lcd_bus_on();			// (the keypad scan may have had the bus)
	backlight_full();
	ui_crash_screen((uint8_t)(psr >> 16), epc);
	// then the knob turned off (for a moment, as in the main loop), or a minute or so; timed by counting, so that it
	// works whatever state the timers are in
	int off = 0;
	for (uint32_t t = 0; t < 20000 && off <= 60; t++) {
		off = pin_get(PIN_PWR_SENSE) ? off + 1 : 0;
		for (volatile uint32_t i = 0; i < 40000u; i++) {}
	}
	power_off();
}

void board_init(void)
{
	// Stay on: the knob only wakes the radio, the latch keeps it powered
	pin_out(PIN_PWR_LATCH, 1);
	// Transmitter safe before anything else
	pin_out(PIN_UHF_PA, 0);
	pin_out(PIN_VHF_PA, 0);

	// Watchdog off (the loader may leave it running)
	WDT_LOCK = WDT_KEY;
	WDT_EN = 0;
	WDT_LOCK = 0;

	// Exceptions to the trap handler, interrupts (vectors 32-95) to irq_entry; the PIC masked and cleared
	REG(0x17000008u) = 0xFFFFFFFFu; REG(0x17000068u) = 0xFFFFFFFFu;	// masks: all off
	REG(0x17000000u) = 0; REG(0x17000060u) = 0;			// mode
	REG(0x17000004u) = 0xFFFFFFFFu; REG(0x17000064u) = 0xFFFFFFFFu;	// polarity
	REG(0x17000044u) = 0xFFFFFFFFu; REG(0x17000048u) = 0xFFFFFFFFu;	// pending: cleared
	for (int i = 0; i < 256; i++) vectors[i] = i >= 32 && i < 96 ? (uint32_t)irq_entry : (uint32_t)trap_entry;
	__asm__ volatile ("mtcr %0, vbr" :: "r"((uint32_t)vectors));

	// Every peripheral clock on
	CLK_GATES = 0xFFFFFFFFu;

	// IO mux and pins as the radio needs them at start
	IO_DIPLEX0 = 0xFFFDFD80u;
	IO_DIPLEX1 = 0xFFFFFE07u | 0x38000000u;
	IO_DIPLEX2 = 0x0FC80100u;
	GPIO_DDR(GPIO_A) = 0x070604E0u;
	GPIO_DDR(GPIO_B) = 0x00A0D01Fu;
	GPIO_DDR(GPIO_C) = 0x00007FC4u;
	GPIO_DR(GPIO_A) |= 0x0060u;
	GPIO_DR(GPIO_B) = 0x0000C005u;
	GPIO_DR(GPIO_C) |= 0x7044u;
	pin_out(PIN_PWR_LATCH, 1);
	pin_out(PIN_FLASH_CS, 1);
	pin_input(PIN_PWR_SENSE);
	pin_input(PIN_PTT);
	pin_input(PIN_ENC_A); pin_input(PIN_ENC_B);
	for (int c = 0; c < 4; c++) pin_input(PIN_COL1 + c);
	for (int r = 0; r < 5; r++) pin_out(PIN_ROW0 + r, 1);
	pin_out(PIN_VHF_LNA, 0);
	pin_out(PIN_UHF_LNA, 0);
	pin_out(PIN_UHF_PA, 0);
	pin_out(PIN_VHF_PA, 0);
	pin_out(PIN_AMP, 0);
	pin_out(PIN_LED_GREEN, 0);
	pin_out(PIN_LED_RED, 0);

	// Timer 1 for delays: user mode off (free running), interrupt masked
	T1_CTRL = 0;
	T1_LOAD = 0xFFFFFFFFu;
	T1_CTRL = 0x5u;

	dbg_init();
}

// The LCD backlight: full on / off as a plain output, or a level by PWM0 (0x140C0000) on the same pin
// (IO_DIPLEX0 bit 17 cleared; CFG 0x328, period 200, compare = the duty in 0.5 %, then CFG 0x32C, 0x32D)
#define PWM0(o) (*(volatile uint32_t *)(0x140C0000u + (o)))
static int bl_level = 100, bl_dim = 8, bl_dark;	// Settings: brightness %, the dimmed level, "Dark" (off when idle)
void backlight_set(int level, int dim, int dark) { bl_level = level; bl_dim = dim; bl_dark = dark; }
static void bl_out(int pct)
{
	if (pct >= 100 || pct <= 0) { IO_DIPLEX0 |= 1u << 17; pin_out(PIN_BACKLIGHT, pct > 0); return; }
	pin_out(PIN_BACKLIGHT, 0);
	IO_DIPLEX0 &= ~(1u << 17);
	PWM0(0x00) = 0x328; PWM0(0x08) = 200; PWM0(0x0C) = (uint32_t)(pct * 2); PWM0(0x00) = 0x32C; PWM0(0x00) = 0x32D;
}
void backlight(int on)		// on: the Settings brightness; off: dimmed (or dark)
{
	bl_out(on ? bl_level : bl_dark ? 0 : bl_dim);
	pin_out(PIN_KEY_LIGHT, on);
}
void backlight_full(void) { bl_out(100); pin_out(PIN_KEY_LIGHT, 1); }	// the flashlight
void backlight_hard_off(void) { bl_out(0); pin_out(PIN_KEY_LIGHT, 0); }

void power_off(void)
{
	backlight_hard_off();
	pin_set(PIN_PWR_LATCH, 0);
	for (;;) {}
}

// ---- GPS: UART1 at 9600 baud, receive only; power on pin 0x2C (low = on) ----
#include "gps.h"
#define UART1 0x14040000u
void gps_power(int on)
{
	pin_out(PIN_GPS_PWR, on ? 0 : 1);
	if (on) {
		U_LCR(UART1) = 0x83;
		U_DLL(UART1) = 546 & 0xFF;	// 84 MHz / 16 / 9600
		U_DLH(UART1) = 546 >> 8;
		U_LCR(UART1) = 0x03;
		U_FCR(UART1) = 0x07;
	}
}
void gps_poll(void)
{
	for (int n = 0; n < 64 && (U_LSR(UART1) & 1u); n++) { char c = (char)U_THR(UART1); gps_byte(c); port_nmea(c); }
}

// ---- Battery: ADC channel C, single scan; volts x 10 = raw / 8.32 ----
#define ADC		0x140D0000u
#define ADC_CTRL	REG(ADC + 0x00)
#define ADC_INTR	REG(ADC + 0x08)
#define ADC_INTR_STA	REG(ADC + 0x0C)
#define ADC_START	REG(ADC + 0x14)
#define ADC_CH_VLD	REG(ADC + 0x24)
#define ADC_SEOC	REG(ADC + 0x28)
#define ADC_DATA_CD	REG(ADC + 0x34)
int battery_raw = -1;		// last ADC reading (-1 none yet)
int battery_flag;		// 1 when the ADC said the reading was done, 0 when we timed out
static int adc_ready, adc_ch = -1;	// adc_ch: the channel adc_poll() started a conversion for (-1 none)
static uint32_t adc_at;
int battery_mv(void)
{
	if (!adc_ready) { ADC_CTRL = 0; adc_ready = 1; }	// single scan, no filter, not low power
	adc_ch = -1;			// (a conversion adc_poll() had running is lost: it starts another)
	ADC_CH_VLD = 0x04;
	ADC_INTR = 0x10004;
	ADC_SEOC = 0xA20;
	ADC_INTR_STA = 4u;
	ADC_START = 1;
	battery_flag = 0;
	for (uint32_t i = 0; i < 400000u; i++)		// the conversion can take a few ms
		if (ADC_INTR_STA & 4u) { battery_flag = 1; break; }
	uint32_t raw = ADC_DATA_CD & 0x3FFu;
	ADC_INTR_STA = 4u;
	battery_raw = (int)raw;
	return (int)(raw * 10000u / 832u);	// raw / 8.32 = volts x 10 -> millivolts
}
// 1.5: a channel read without waiting, for VOX every 10 ms: a new reading (0..1023), or -1
// when the conversion started last time isn't done yet (or battery_mv() took the converter meanwhile); the next one is
// started here. Channel 1 is the microphone's level: the factory program's VOX reads it (DM32 NRF 049, 0x030624C0:
// two readings in a row above its level's threshold key it; thresholds 114, 134, 152, 159, 162 .. 174 for its nine levels).
// Channel n's reading: bits 0-9 (even n) or 16-25 (odd n) of the word at 0x30 + 4 * (n / 2)
int adc_poll(int ch)
{
	uint32_t m = 1u << ch, now = now_ticks();
	int v = -1;
	if (adc_ch == ch && (ADC_INTR_STA & m)) {
		uint32_t w = REG(ADC + 0x30 + 4u * (uint32_t)(ch >> 1));
		v = (int)((ch & 1 ? w >> 16 : w) & 0x3FFu);
		ADC_INTR_STA = m;
		adc_ch = -1;
	}
	if (adc_ch != ch || now - adc_at > 50u * TICK_MS) {	// none running for this channel (or stuck): start one
		if (!adc_ready) { ADC_CTRL = 0; adc_ready = 1; }
		ADC_CH_VLD = m;
		ADC_INTR = 0x10000u | m;
		ADC_SEOC = 0xA20;
		ADC_INTR_STA = m;
		ADC_START = 1;
		adc_ch = ch; adc_at = now;
	}
	return v;
}
uint32_t board_ticks(void) { return now_ticks(); }	// 84 MHz, counting up
