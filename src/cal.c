// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: the factory calibration. Working image: page +0x000 (0x108 bytes), +0x200 (0x15), +0x300 (0x50): 0x16D bytes.
#include "cal.h"
#include "flash.h"

static uint8_t im[0x16D];		// 1.2: the three parts exactly (0x175 before: 8 bytes never read)
static int ok;
static uint32_t page;
uint32_t cal_page(void) { return ok ? page : 0; }
static uint32_t k_vhf, k_uhf;
static uint32_t tbl[4][5];		// frequency tables, 10 Hz units: 0 UHF TX, 1, 2 VHF TX, 3

static uint32_t rd32(const uint8_t *p) { return p[0] | p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static uint32_t bcd8(uint32_t v) { uint32_t r = 0; for (int i = 0; i < 8; i++) { r = r * 10 + (v >> 28); v <<= 4; } return r; }

int cal_load(void)
{
	ok = 0;
	for (uint32_t a = 0x1000; a < 0xC9000; a += 0x1000) {
		uint8_t id = 0;
		if (!flash_read(a + 0xFFF, &id, 1)) return 0;
		if (id != 2) continue;
		if (!flash_read(a, im, 0x108) || !flash_read(a + 0x200, im + 0x108, 0x15) || !flash_read(a + 0x300, im + 0x11D, 0x50)) return 0;
		// 1.1.2: no header check, as RadioFoundry (bf_cal_load): the page marker (last byte 2) is the stock firmware's own test
		for (int t = 0; t < 4; t++) for (int i = 0; i < 5; i++) tbl[t][i] = bcd8(rd32(im + 0x11D + 20 * t + 4 * i));
		k_vhf = k_uhf = 0;
		for (int i = 0; i < 5; i++) { k_vhf += tbl[2][i] / 100000 * im[0xA6 + i]; k_uhf += tbl[0][i] / 100000 * im[0x17 + i]; }
		k_vhf /= 5; k_uhf /= 5;
		ok = 1; page = a;
		break;
	}
	return ok;
}
int cal_valid(void) { return ok; }
// 1.2: this radio's ID: the CRC-32 of its factory calibration (the working image above), so a backup file can be matched to
// the radio it came from (GitHub #27: the serial number is under the battery). The backup page works out the same number
// from a backup's calibration page. 0: no calibration found
uint32_t cal_radio_id(void)
{
	if (!ok) return 0;
	uint32_t c = 0xFFFFFFFFu;
	for (unsigned i = 0; i < sizeof im; i++) { c ^= im[i]; for (int k = 0; k < 8; k++) c = c >> 1 ^ (0xEDB88320u & (0u - (c & 1u))); }
	return ~c;
}
uint8_t cal_tx_center(void) { return ok ? im[0x16] : 0x80; }
// 1.2.1: the FD6818's CTCSS / DCS level (0x51 bits 6:0), as the stock firmware reads it (0x301B6A4): page +0x201 for a
// tone, +0x202 for a code. Without a calibration, or with a byte no level can be: 0x45 / 0x3D, the open firmwares' values
uint8_t cal_sub_level(int dcs)
{
	uint8_t v = ok ? im[0x108 + (dcs ? 2 : 1)] : 0;
	return v >= 0x10 && v <= 0x7F ? v : (uint8_t)(dcs ? 0x3D : 0x45);
}
// 1.1.2: the receive frequency adjust (RF_MOD_BIAS high half) as the radio stores it at +0x27, as OpenDMR reads it;
// until 1.1.1 always tx_center + 384, which is what the older radios store, but not every radio: DMR receive on a
// 01.050 radio caught a burst and lost it again. Unset (0 / FFFF) or far from that: tx_center + 384
uint16_t cal_rx_adjust(void)
{
	uint16_t def = (uint16_t)(cal_tx_center() + 384u);
	if (!ok) return def;
	uint16_t v = (uint16_t)(im[0x27] | im[0x28] << 8);
	if (v == 0 || v == 0xFFFF || v + 256u < def || v > def + 256u) return def;
	return v;
}

uint16_t cal_modcal(uint32_t hz)
{
	uint32_t f = hz / 1000000, k = hz > 299999990u ? k_uhf : k_vhf;
	if (!ok || !f || !k) return 0x4D4D;
	uint32_t b = (2 * k + f) / (2 * f);
	if (b > 255) b = 255;
	return (uint16_t)(b << 8 | b);
}

// A PA row (5 points, value x 16) at a frequency: linear between points, held past the last
static int32_t row(uint32_t hz, int r)
{
	int uhf = hz > 280000000u;
	const uint8_t *t = im + (uhf ? 0x40 : 0xD0) + 5 * r;
	uint32_t f = hz / 10, base = uhf ? 40000000u : 13600000u, step = uhf ? 1750000u : 950000u;
	uint32_t d = f > base ? f - base : 0, i = d / step, rem = d % step;
	if (i >= 4) return t[4] << 4;
	return (t[i] << 4) + (((int32_t)t[i + 1] - t[i]) << 4) * (int32_t)rem / (int32_t)step;
}

// 1.5 (PR #86, EA7JRS): Settings > Channel > High power. Full (to start, as the stock firmware): High drives the PA to
// its top; 5 W: High gives what the radio's FCC grant and EU type examination rate it at (the Mid drive)
static uint8_t high_full = 1;
void cal_set_high_full(int on) { high_full = (uint8_t)(on != 0); }
int cal_high_full(void) { return high_full; }
uint16_t cal_drive(uint32_t hz, int level)
{
	int32_t v;
	if (level >= 2 && !high_full) level = 1;
	if (!ok) return level == 0 ? 1100 : 1408;	// no calibration: about 1-2 W at most
	int32_t L = row(hz, 0), M = row(hz, 1), H = row(hz, 2);
	if (hz > 280000000u) v = level == 0 ? H * 418 / 1000 : level == 1 ? H * 754 / 1000 : H;	// 1 W, 5 W, top (8 W)
	else v = level == 0 ? L * 782 / 1000 : level == 1 ? L + (M - L) * 985 / 1000 : H;	// 1 W, 5 W, top (9 W)
	return (uint16_t)(v < 0 ? 0 : v > 4095 ? 4095 : v);
}

static uint8_t lerp8(uint32_t f, uint32_t f0, uint8_t b0, uint32_t f1, uint8_t b1)
{
	if (f1 <= f0) return b0;
	int32_t v = b0 + ((int32_t)b1 - b0) * (int32_t)(f - f0) / (int32_t)(f1 - f0);
	return (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v);
}
uint8_t cal_reg40(uint32_t hz)
{
	if (!ok) return 0;
	int uhf = hz > 200000000u;
	const uint32_t *p = tbl[uhf ? 1 : 3];
	const uint8_t *b = im + (uhf ? 0x1C : 0xAB);
	uint32_t f = hz / 10;
	if (f < p[0]) f = p[0];
	if (f > p[4]) f = p[4];
	return f <= p[2] ? lerp8(f, p[0], b[0], p[2], b[1]) : lerp8(f, p[2], b[1], p[4], b[2]);
}
