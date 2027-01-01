// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <stdint.h>

void board_init(void);
// EA7JRS: stack_low: the least stack ever left over (bytes; 0xFFFF none under STACK_WARN), kept over a restart like the crash
typedef struct { uint32_t magic, pc; uint8_t vec, quick, wd_quick, fresh; uint16_t count, stack_low; } crash_t;
#define STACK_WARN 256			// EA7JRS: less stack than this ever left over: noted (main.c stack_watch)
#define CRASH_MAGIC 0xC4A5410Bu
extern crash_t crash_log;		// 1.1: the last crash (kept over the restart)
void board_cpuid(uint32_t w[4]);	// EA7JRS: the CPU's ID words (cr<13, 0>, read four times), to see which C-SKY core this is
uint32_t board_stack_free(void);	// 1.3: bytes of RAM the stack has not reached since power-on (0: not known)
void wd_start(void);			// 1.1: the watchdog (about 4 s)
void wd_feed(void);
void wd_stop(void);
int wd_active(void);			// 1.7: is the watchdog running (a caller that arms it can put it back)
void wd_arm_tmp(void);			// 1.7: arm it around a call this code does not own (the codec module)
void wd_up_10s(void);
void backlight(int on);			// on: the set brightness; off: dimmed, or dark (Settings)
void backlight_set(int level, int dim, int dark);
void backlight_full(void);
void backlight_hard_off(void);
void power_off(void);
uint32_t millis(void);
void delay_us(uint32_t us);
void delay_ms(uint32_t ms);
uint32_t board_ticks(void);	// 84 MHz free-running count (84 per microsecond)
extern uint32_t board_sys_mhz, board_uart_div;	// 1.1.1: the clock found at start-up and the cable's divisor
int board_rtc_read(uint8_t values[7]);		// 1.7 (Eric, PR #157): the RTC's 7 registers, 0 if it cannot be read
enum { RTC_WRITE_FAILED, RTC_WRITE_UPDATED, RTC_WRITE_IN_SYNC };
int board_rtc_write(uint16_t day, uint8_t hour, uint8_t minute, uint8_t second);
#ifdef WAVEX_RTC_PROBE
void board_rtc_probe(void);
#endif
#define TICK_MS 84000u		// board_ticks per millisecond
void dbg_puts(const char *s);
int keys_scan(void);		// the key held now (K_*), K_NONE if none
int battery_mv(void);		// pack voltage from the ADC
int adc_poll(int ch);		// 1.5: a channel of the ADC without waiting (VOX: channel 1, the mic level), -1 not ready
extern int battery_raw, battery_flag;

// Interrupts: PIC source s (0-63) is CPU vector 32 + s. Handlers run with interrupts off
typedef void (*irq_fn)(void);
void irq_set(int source, irq_fn fn);	// install (left masked)
void irq_enable(int source, int on);
uint32_t irq_off(void);			// returns the PSR to give back to irq_restore
void irq_restore(uint32_t psr);
void irq_on(void);			// once, after set-up
#define IRQ_PCM_RD	27		// speaker PCM consumed (10 ms)
#define IRQ_PCM_WR	28		// mic PCM full (10 ms)
#define IRQ_MODEM_SYS	29
#define IRQ_MODEM_TSTX	30
#define IRQ_MODEM_TSRX	31
#define IRQ_MODEM_RFTX	32
