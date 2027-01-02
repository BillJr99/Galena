// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: the RDA5807 broadcast FM receiver on two GPIO pins (I2C, open drain, about 100 kHz).
// Random-access address 0x11: write a register number, then 16-bit words; reads the same way.
#include "rf.h"
#include "mini.h"
#include "hw.h"
#include "board.h"
#include "rds.h"

#define PIN_SDA	0x19
#define PIN_SCL	0x1A
#define ADDR	0x11

static uint16_t r02, r03, r05 = 0x88AF;	// int mode, seek threshold 8, LNA port 2, volume 15
static int on;
static uint8_t band;			// 2 = 76-108 MHz, 3 = 65-76 MHz

static void scl(int v) { pin_out(PIN_SCL, v); delay_us(5); }
static void sda(int v) { if (v) pin_input(PIN_SDA); else pin_out(PIN_SDA, 0); delay_us(5); }
static void start(void) { sda(1); scl(1); sda(0); scl(0); }
static void stop(void) { sda(0); scl(1); sda(1); }
static int byte_out(uint8_t b)
{
	for (int i = 7; i >= 0; i--) { sda((b >> i) & 1); scl(1); scl(0); }
	sda(1); scl(1);
	int ack = !pin_get(PIN_SDA);
	scl(0);
	return ack;
}
static uint8_t byte_in(int ack)
{
	uint8_t b = 0;
	sda(1);
	for (int i = 0; i < 8; i++) { scl(1); b = (uint8_t)((b << 1) | (pin_get(PIN_SDA) ? 1 : 0)); scl(0); }
	sda(!ack); scl(1); scl(0); sda(1);
	return b;
}
static int rd(uint8_t reg, uint16_t *v)
{
	start();
	int ok = byte_out(ADDR << 1) && byte_out(reg);
	if (ok) {
		start();
		ok = byte_out((ADDR << 1) | 1);
		if (ok) { uint8_t h = byte_in(1); uint8_t l = byte_in(0); *v = (uint16_t)(h << 8 | l); }
	}
	stop();
	return ok;
}

// Writes go out in the chip's sequential mode (address 0x10: registers 02, 03, ... in order), which every RDA5807
// variant takes; some ignore random-access writes, which left the radio stuck on the first station.
static uint16_t r04, r07;
static int seeking;
static int wr_all(void)
{
	uint16_t w[6] = { r02, r03, r04, r05, 0x0000, r07 };
	start();
	int ok = byte_out(0x10 << 1);
	for (int i = 0; ok && i < 6; i++) ok = byte_out((uint8_t)(w[i] >> 8)) && byte_out((uint8_t)w[i]);
	stop();
	return ok;
}

// RDS: the station's name, its radio text and the PI code (1.5: rds.c, fed one group at a time)
uint16_t bcast_pi(void) { return rds_pi(); }		// 0 until known
const char *bcast_call(void) { return rds_call(); }	// four letters, or "" until known (or not a US code)
void bcast_rds_counts(uint16_t *groups, uint16_t *clean) { rds_counts(groups, clean); }
int bcast_rds(const char **ps, const char **rt)	// 1 if something new came in since the last call
{
	uint16_t a = 0, b = 0, A = 0, B = 0, C = 0, D = 0;
	*ps = rds_name(); *rt = rds_text();
	if (!on || !rd(0x0A, &a) || !(a & 0x8000)) return 0;		// RDSR: a group is ready
	if (!rd(0x0B, &b) || !rd(0x0C, &A) || !rd(0x0D, &B) || !rd(0x0E, &C) || !rd(0x0F, &D)) return 0;
	int news = rds_group(b, A, B, C, D);
	*ps = rds_name(); *rt = rds_text();
	return news;
}

int bcast_probe(void)
{
	pin_out(PIN_SCL, 1);
	pin_input(PIN_SDA);
	uint16_t id = 0;
	if (!rd(0x00, &id)) return 0;
	return (id >> 8) == 0x58 ? id : 0;
}

static uint16_t chan(uint32_t khz)
{
	uint32_t base;
	if (khz < 76000) { band = 3; base = 65000; } else { band = 2; base = 76000; }
	return (uint16_t)((khz - base) / 50);
}
void bcast_tune(uint32_t khz)
{
	if (!on) return;
	r02 &= ~(0x0100 | 0x0200);			// a tune ends a seek
	seeking = 0;
	r03 = (uint16_t)(chan(khz) << 6 | band << 2 | 0x2);	// 50 kHz spacing
	r07 = (uint16_t)((r07 & ~0x0200) | (band == 3 ? 0x0200 : 0));
	uint16_t t = r03; r03 |= 0x10; wr_all(); r03 = t;	// the tune bit only in this write
	rds_reset();					// a new station: its own name
}
// EA7JRS (Copyright (C) 2026 Manuel - EA7JRS): an alternative frequency of the same station tried (RDS AF): tuned
// without forgetting its name, text and lists
void bcast_af_tune(uint32_t khz)
{
	if (!on) return;
	r02 &= ~(0x0100 | 0x0200); seeking = 0;
	r03 = (uint16_t)(chan(khz) << 6 | band << 2 | 0x2);
	r07 = (uint16_t)((r07 & ~0x0200) | (band == 3 ? 0x0200 : 0));
	uint16_t t = r03; r03 |= 0x10; wr_all(); r03 = t;
	rds_retuned();
}
int bcast_rssi(void) { uint16_t b = 0; return on && rd(0x0B, &b) ? b >> 9 : -1; }

int bcast_on(uint32_t khz)
{
	if (!bcast_probe()) return 0;
	r02 = 0xC000 | 0x0008 | 0x0004 | 0x0001;	// audio driven, unmuted, RDS on, new method, enabled; 32.768 kHz crystal
	r03 = 0; r04 = 0x0000;		// 75 us de-emphasis (the Americas)
	r07 = (0x10 << 10) | 0x0002;	// soft blend
	r02 |= 0x0002;
	if (!wr_all()) { r02 &= ~0x0002; return 0; }	// soft reset
	delay_ms(5);
	r02 &= ~0x0002;
	if (!wr_all()) { r02 |= 0x0002; wr_all(); return 0; }	// review item 2: put the disable value back before failing
	delay_ms(60);
	on = 1;
	bcast_tune(khz);
	pin_out(PIN_AMP, 1);
	rf_speaker_dirty();		// the broadcast path owns the amplifier: speaker() must not think it is on
	return 1;
}

void bcast_off(void)
{
	if (on) { r02 &= ~(0x0001 | 0x0100 | 0x4000); wr_all(); }
	on = 0; seeking = 0;
	pin_out(PIN_AMP, 0);
	rf_speaker_dirty();
}

void bcast_seek(int up)
{
	if (!on) return;
	r02 &= ~(0x0200 | 0x0080);		// wrap at the band edge
	r02 |= 0x0100 | (up ? 0x0200 : 0);
	wr_all();
	seeking = 1;
}

int bcast_seeking(void) { return seeking && on; }
void bcast_volume(int v)
{
	r05 = (uint16_t)((r05 & ~0xF) | (v < 0 ? 0 : v > 15 ? 15 : v));
	if (on) wr_all();
}

// done is set only when a seek has just finished: then khz is the station it found
int bcast_status(uint32_t *khz, int *rssi, int *stereo, int *done)
{
	uint16_t a = 0, b = 0;
	if (!on || !rd(0x0A, &a) || !rd(0x0B, &b)) return 0;
	uint32_t base = band == 3 ? 65000 : 76000;
	*khz = base + (uint32_t)(a & 0x3FF) * 50;
	*stereo = (a & 0x0400) != 0;
	*rssi = b >> 9;
	*done = 0;
	if (seeking && (a & 0x4000)) {
		seeking = 0; *done = 1;
		rds_reset();				// 1.5: a station found by a seek starts with no name too (the last one's stayed)
		r02 &= ~(0x0100 | 0x0200);
		r03 = (uint16_t)((r03 & 0x3F) | (a & 0x3FF) << 6);
		wr_all();
	}
	return 1;
}
