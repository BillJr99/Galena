// the PC link: frames as the PC page builds them (same framing), read / write / commit / boot sectors
#include <stdio.h>
#include <string.h>
#include "../src/port.h"
#include "../src/settings.h"
uint32_t regs[0x10000];
saved_t saved; static int flushed, saves; static uint8_t flash[0x30000];
void settings_dirty(void) {} void settings_flush(void) { flushed++; } int settings_state(uint32_t *c) { *c = 1; return 1; }
int flash_save(uint32_t a, const void *b, uint32_t n) { memcpy(flash + (a - BOOT_IMG_ADDR), b, n); saves++; return 1; }
int flash_read(uint32_t a, void *b, uint32_t n) { memcpy(b, flash + (a - BOOT_IMG_ADDR), n); return 1; }
uint32_t flash_id(void) { return 0xC84018; }
void ui_reapply(void) {} int radio_aprs_raw(const uint8_t *f, int n) { (void)f; return n; }
void hotspot_enable(int on) { (void)on; } void hotspot_poll(void) {}
static uint32_t tk; uint32_t board_ticks(void) { return tk += 84000 * 5; }
void irq_set(int s, void (*f)(void)) { (void)s; (void)f; } void irq_enable(int s, int on) { (void)s; (void)on; }
void disp_window(int x, int y, int w, int h) {} void disp_push(const uint16_t *p, uint32_t n) {} void backlight(int on) {} void delay_ms(uint32_t m) {}
// the UART: what the radio writes collects here; what the PC sends is fed through port_getc (the ring, by the ISR)
static uint8_t out[70000]; static int on;
void port_tx_byte(uint8_t c) { out[on++] = c; }
extern void port_test_rx(const uint8_t *p, int n);
static int fails;
static int want = 6;	// sweep app: the reply length the next pc() must reach
static void pc(char cmd, const uint8_t *p, int n)
{
	uint8_t f[1100]; f[0] = 0xAB; f[1] = 0xCD; f[2] = (uint8_t)cmd; f[3] = (uint8_t)n; f[4] = (uint8_t)(n >> 8); memcpy(f + 5, p, n);
	uint8_t s = 0; for (int i = 2; i < 5 + n; i++) s += f[i]; f[5 + n] = s;
	on = 0; port_test_rx(f, n + 6); for (int k = 0; k < 10; k++) port_poll();
	if (on < want) { printf("FAIL short reply: %d < %d\n", on, want); fails++; }	// sweep app: out is stale when no reply came
}
#define CHECK(c, m) do { if (!(c)) { printf("FAIL %s\n", m); fails++; } else printf("ok   %s\n", m); } while (0)
int main(void)
{
	saved.magic = 0x12345678; strcpy(saved.call, "N7WAV"); saved.dmr_id = 3112345;
	want = 31;	// the info reply carries the name and the settings size
	pc('I', 0, 0);
	want = 6;	// the other replies may be short
	CHECK(on > 6 && out[2] == ('I' | 0x80) && !memcmp(out + 5, "WAVEX DM-32", 11) && (out[5 + 24] | out[5 + 25] << 8) == sizeof(saved_t), "info: name and settings size");
	pc('O', 0, 0);
	uint8_t rq[4] = { 0x28, 0x07, 16, 0 }; pc('R', rq, 4);	// offset 1832 = call
	CHECK(!memcmp(out + 5, "N7WAV", 5), "read the callsign at its offset");
	uint8_t w[2 + 6] = { 0x28, 0x07, 'K', '7', 'A', 'B', 'C', 0 }; pc('W', w, 8);
	CHECK(out[5] == 1 && !strcmp(saved.call, "N7WAV"), "write goes to the copy only");
	uint8_t bad[3] = { 0, 0, 1 }; pc('W', bad, 3); CHECK(out[5] == 0, "the magic can't be written");
	uint8_t c1 = 0; pc('C', &c1, 1);
	CHECK(out[5] == 1 && !strcmp(saved.call, "K7ABC") && saved.magic == 0x12345678 && flushed, "commit: saved, magic kept");
	uint8_t bk[3 + 1024]; int ok = 1;
	for (int s = 0; s < 38; s++) for (int part = 0; part < 4; part++) { bk[0] = (uint8_t)s; bk[1] = 0; bk[2] = (uint8_t)part; memset(bk + 3, (uint8_t)(s + part), 1024); pc('B', bk, sizeof bk); if (out[5] != 1) ok = 0; }
	CHECK(ok && saves == 38 && flash[4096 * 37 + 3 * 1024] == 37 + 3, "boot screen: 38 sectors written");
	pc('Q', 0, 0); CHECK(out[2] == ('Q' | 0x80) && out[5] == 0, "unknown command refused");
	printf(fails ? "%d FAILED\n" : "all passed\n", fails);
	return fails;
}
