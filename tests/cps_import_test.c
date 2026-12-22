// SPDX-License-Identifier: GPL-3.0-or-later
// The stock DM-32UV codeplug importer (cps/stock_import.c) on a synthetic image built here in the stock layout: no real
// radio data. gcc -Icps -o t tests/cps_import_test.c cps/stock_import.c && ./t
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../cps/stock_import.h"
static int fails, checks;
#define CK(c) do { checks++; if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)
static uint8_t img[CPS_IMAGE_BYTES];
static cps_channel_t chs[CPS_MAX_CHANNELS];
static cps_zone_t zns[CPS_MAX_ZONES];

static size_t ch_at(int i) { return i < 84 ? 0x21010u + 48u * (unsigned)i : 0x22000u + 0x1000u * (unsigned)((i - 84) / 85) + 48u * (unsigned)((i - 84) % 85); }
static size_t zn_at(int i) { return i < 28 ? 0x11010u + 145u * (unsigned)i : 0x12000u + 0x1000u * (unsigned)((i - 28) / 28) + 145u * (unsigned)((i - 28) % 28); }
static void bcd(uint8_t *p, uint32_t hz)	// 8 digits of 10 Hz, little endian
{
	uint32_t v = hz / 10, w = 0;
	for (int i = 0; i < 8; i++) { w |= (v % 10) << (4 * i); v /= 10; }
	p[0] = (uint8_t)w; p[1] = (uint8_t)(w >> 8); p[2] = (uint8_t)(w >> 16); p[3] = (uint8_t)(w >> 24);
}
static void put_ch(int i, const char *name, uint32_t rx, uint32_t tx, int digital, int cc, int ts)
{
	uint8_t *r = img + ch_at(i);
	memset(r, 0xFF, 48); memset(r, 0, 16); strcpy((char *)r, name);
	bcd(r + 16, rx); bcd(r + 20, tx);
	r[24] = (uint8_t)(digital ? 0x10 : 0x00); r[29] = (uint8_t)((ts == 2 ? 0x10 : 0) | (cc & 15));
}
static void put_zone(int i, const char *name, int n, const int *m)
{
	uint8_t *r = img + zn_at(i);
	memset(r, 0xFF, 145); memset(r, 0, 16); strcpy((char *)r, name);
	r[16] = (uint8_t)n;
	for (int k = 0; k < n; k++) { r[17 + 2 * k] = (uint8_t)(m[k] + 1); r[18 + 2 * k] = (uint8_t)((m[k] + 1) >> 8); }
}
static void base(void)
{
	memset(img, 0xFF, sizeof img);
	memcpy(img + 0x500F, "DM-32UV", 8); memcpy(img + 0x30, "DM32.NRF.01.049", 16);
	memcpy(img + 0x6013, "TESTRADIO", 10); img[0x6010] = 0x40; img[0x6011] = 0x42; img[0x6012] = 0x0F;	// 1000000
}
int main(void)
{
	cps_stock_t o = { .channels = chs, .zones = zns };
	base();
	// 171 channels (the first page holds 84, the next ones 85) and 30 zones (28 to a page)
	img[0x21000] = 171; img[0x21001] = 0;
	put_ch(0, "SIMPLEX 2M", 146520000, 146520000, 0, 0, 0);
	put_ch(83, "LAST OF PAGE 1", 147000000, 147600000, 0, 0, 0);
	put_ch(84, "FIRST OF PAGE 2", 441000000, 446000000, 1, 5, 2);
	put_ch(168, "LAST OF PAGE 2", 144390000, 144390000, 0, 0, 0);
	put_ch(169, "FIRST OF PAGE 3", 442500000, 447500000, 1, 1, 1);
	put_ch(170, "THE END", 223500000, 225100000, 0, 0, 0);
	img[0x11000] = 30;
	const int m1[] = { 0, 84, 170 };
	put_zone(0, "LOCAL", 3, m1);
	const int m2[] = { 83, 169 };
	put_zone(29, "SECOND PAGE", 2, m2);	// zone 30 sits on the second zone page
	int rc = cps_stock_import(img, sizeof img, &o);
	CK(rc == CPS_OK);
	CK(o.n_channels == 171 && o.n_zones == 30);
	CK(!strcmp(o.radio_name, "TESTRADIO") && o.radio_id == 1000000);
	CK(!strcmp(chs[0].name, "SIMPLEX 2M") && chs[0].rx_hz == 146520000 && chs[0].tx_hz == 146520000 && !chs[0].digital);
	CK(!strcmp(chs[83].name, "LAST OF PAGE 1") && chs[83].rx_hz == 147000000 && chs[83].tx_hz == 147600000);
	CK(!strcmp(chs[84].name, "FIRST OF PAGE 2") && chs[84].rx_hz == 441000000 && chs[84].tx_hz == 446000000);
	CK(chs[84].digital && chs[84].cc == 5 && chs[84].ts == 2);
	CK(!strcmp(chs[168].name, "LAST OF PAGE 2") && chs[168].rx_hz == 144390000);
	CK(!strcmp(chs[169].name, "FIRST OF PAGE 3") && chs[169].digital && chs[169].cc == 1 && chs[169].ts == 1);
	CK(!strcmp(chs[170].name, "THE END") && chs[170].rx_hz == 223500000 && chs[170].tx_hz == 225100000);
	CK(!strcmp(zns[0].name, "LOCAL") && zns[0].n == 3 && zns[0].ch[0] == 0 && zns[0].ch[1] == 84 && zns[0].ch[2] == 170);
	CK(!strcmp(zns[29].name, "SECOND PAGE") && zns[29].n == 2 && zns[29].ch[0] == 83 && zns[29].ch[1] == 169);

	// files that are not a stock DM-32UV codeplug are refused without a crash
	CK(cps_stock_import(img, sizeof img - 1, &o) == CPS_ERR_SIZE);
	CK(cps_stock_import(img, 0, &o) == CPS_ERR_SIZE);
	CK(cps_stock_import(img, sizeof img + 16, &o) == CPS_ERR_SIZE);
	img[0x500F] = 'X';
	CK(cps_stock_import(img, sizeof img, &o) == CPS_ERR_MODEL);
	base(); img[0x21000] = 0xA1; img[0x21001] = 0x0F;	// 4001 channels
	CK(cps_stock_import(img, sizeof img, &o) == CPS_ERR_COUNT);
	base(); img[0x21000] = 1; img[0x21001] = 0; img[0x11000] = 251;
	CK(cps_stock_import(img, sizeof img, &o) == CPS_ERR_COUNT);
	base(); img[0x21000] = 1; img[0x21001] = 0; img[0x11000] = 1; put_ch(0, "A", 146520000, 146520000, 0, 0, 0);
	img[zn_at(0) + 16] = 65;	// a zone claiming 65 members
	CK(cps_stock_import(img, sizeof img, &o) == CPS_ERR_COUNT);
	// erased space (0xFF) in a record is no frequency and no name
	base(); img[0x21000] = 1; img[0x21001] = 0; memset(img + ch_at(0), 0xFF, 48); img[0x11000] = 0;
	CK(cps_stock_import(img, sizeof img, &o) == CPS_OK && o.n_channels == 1 && chs[0].name[0] == 0 && chs[0].rx_hz == 0);
	printf(fails ? "cps_import: %d of %d FAILED\n" : "cps_import: %d checks ok\n", fails ? fails : checks, checks);
	return fails != 0;
}
