// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: reads the 16 MB data flash on SPI0 (the codeplug and the factory calibration). Read only: WaveX never
// writes or erases anything but the two settings sectors (flash.h).
#include "flash.h"
#include "board.h"
#include "hw.h"

#define SSI		0x140A0000u
#define SSI_CTRLR0	REG(SSI + 0x00)
#define SSI_CTRLR1	REG(SSI + 0x04)
#define SSI_EN		REG(SSI + 0x08)
#define SSI_SER		REG(SSI + 0x10)
#define SSI_BAUDR	REG(SSI + 0x14)
#define SSI_TXFTLR	REG(SSI + 0x18)
#define SSI_RXFTLR	REG(SSI + 0x1C)
#define SSI_SR		REG(SSI + 0x28)
#define SSI_IMR		REG(SSI + 0x2C)
#define SSI_DMACR	REG(SSI + 0x4C)
#define SSI_DR		REG(SSI + 0x60)

static int ready;

static int wait(uint32_t mask, uint32_t want)
{
	for (uint32_t n = 100000; n; n--) if ((SSI_SR & mask) == want) return 1;
	return 0;
}
static int xfer(uint8_t out, uint8_t *in)
{
	if (!wait(0x02, 0x02)) return 0;	// room in the FIFO
	SSI_DR = out;
	if (!wait(0x04, 0x04) || !wait(0x01, 0)) return 0;	// sent, not busy
	uint8_t b = (uint8_t)SSI_DR;
	if (in) *in = b;
	return 1;
}
static void select(int on) { SSI_SER = on ? 1 : 0; pin_out(PIN_FLASH_CS, !on); }

static void init(void)
{
	pin_out(PIN_FLASH_CS, 1);
	SSI_EN = 0;
	SSI_CTRLR0 = 0x07;	// 8-bit frames, mode 0
	SSI_CTRLR1 = 0;
	SSI_BAUDR = 4;		// 84 MHz / 4 = 21 MHz
	SSI_TXFTLR = 0; SSI_RXFTLR = 0; SSI_IMR = 0; SSI_DMACR = 0; SSI_SER = 0;
	SSI_EN = 1;
	ready = 1;
}

int flash_read(uint32_t addr, void *buf, uint32_t len)
{
	if (!ready) init();
	uint8_t *p = buf;
	int ok = 1;
	select(1);
	ok = xfer(0x03, 0) && xfer((uint8_t)(addr >> 16), 0) && xfer((uint8_t)(addr >> 8), 0) && xfer((uint8_t)addr, 0);
	for (uint32_t i = 0; ok && i < len; i++) ok = xfer(0xFF, &p[i]);
	select(0);
	return ok;
}

uint32_t flash_id(void)
{
	if (!ready) init();
	uint8_t a = 0, b = 0, c = 0;
	select(1);
	int ok = xfer(0x9F, 0) && xfer(0xFF, &a) && xfer(0xFF, &b) && xfer(0xFF, &c);
	select(0);
	return ok ? (uint32_t)a << 16 | b << 8 | c : 0;
}

// ---- writing: only the WaveX settings sector (flash.h FLASH_SETTINGS) ----
static int busy_wait(void)
{
	for (uint32_t n = 0; n < 400000; n++) {	// a sector erase takes up to ~400 ms
		uint8_t st = 1;
		select(1);
		int ok = xfer(0x05, 0) && xfer(0xFF, &st);
		select(0);
		if (!ok) return 0;
		if (!(st & 1)) return 1;
	}
	return 0;
}
static int wren(void) { select(1); int ok = xfer(0x06, 0); select(0); return ok; }

static int ok_area(uint32_t addr)
{
	// only WaveX's own areas: the settings, the boot picture (40 sectors at 0x720000), the DMR ID database
	// (0x800000-0xFEFFFF); never the stock codeplug, calibration or contacts below 0x700000
	return addr == FLASH_SETTINGS || addr == FLASH_SETTINGS2 || (addr >= 0x720000u && addr < 0x748000u) ||
	       (addr >= FLASH_IDDB && addr < FLASH_RPT_END);	// the ID database, track, channels, satellites, repeaters
}
int flash_erase(uint32_t addr)		// one 4 KB sector to FF
{
	wd_feed();
	if (!ok_area(addr) || (addr & 0xFFF)) return 0;
	if (!ready) init();
	if (!busy_wait() || !wren()) return 0;
	select(1);
	int ok = xfer(0x20, 0) && xfer((uint8_t)(addr >> 16), 0) && xfer((uint8_t)(addr >> 8), 0) && xfer((uint8_t)addr, 0);
	select(0);
	return ok && busy_wait();
}
static int program(uint32_t addr, const void *buf, uint32_t len);
int flash_program(uint32_t addr, const void *buf, uint32_t len)	// into erased bytes, no erase (the GPS track)
{
	if (!ok_area(addr) || !ok_area(addr + len - 1) || ((addr ^ (addr + len - 1)) & ~0xFFFu)) return 0;
	if (!ready) init();
	if (!busy_wait()) return 0;
	return program(addr, buf, len);
}
int flash_save(uint32_t addr, const void *buf, uint32_t len)
{
	if (!ok_area(addr) || (addr & 0xFFF) || len > 4096) return 0;
	if (!flash_erase(addr)) return 0;
	return program(addr, buf, len);
}
static int program(uint32_t addr, const void *buf, uint32_t len)
{
	int ok;
	const uint8_t *p = buf;
	for (uint32_t done = 0; done < len;) {
		uint32_t a = addr + done, n = 256 - (a & 255);
		if (n > len - done) n = len - done;
		if (!wren()) return 0;
		select(1);
		ok = xfer(0x02, 0) && xfer((uint8_t)(a >> 16), 0) && xfer((uint8_t)(a >> 8), 0) && xfer((uint8_t)a, 0);
		for (uint32_t i = 0; ok && i < n; i++) ok = xfer(p[done + i], 0);
		select(0);
		if (!ok || !busy_wait()) return 0;
		done += n;
	}
	return 1;
}
