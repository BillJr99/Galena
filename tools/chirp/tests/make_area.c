// SPDX-License-Identifier: MIT
// Build a Galena DM-32 channel-area image on the host with the radio's own src/chans.c.
//
// usage: make_area OUT.bin
//
// The image is the 196,608-byte area from 0xF80000 to 0xFB0000: a fresh header, three zones
// ("Home", "Repeater", "DX") and six invented channels spread across them. Channels are ordinary
// FM analog channels except one AM and one wide FM, so the driver has a little of everything.
#include <stdio.h>
#include <string.h>
#include <stdint.h>

#include "../../../src/chans.h"
#include "../../../src/flash.h"

static unsigned char fl[FLASH_CH_END - FLASH_CH];
uint8_t port_sect[4096];

int flash_read(uint32_t a, void *b, uint32_t n) {
	if (a < FLASH_CH || a + n > FLASH_CH_END) { memset(b, 0xFF, n); return 1; }
	memcpy(b, fl + a - FLASH_CH, n);
	return 1;
}

int flash_save(uint32_t a, const void *b, uint32_t n) {
	if (a < FLASH_CH || a + n > FLASH_CH_END || (a & 4095) || n > 4096) {
		fprintf(stderr, "bad sector write %lx+%lx\n", (unsigned long)a, (unsigned long)n);
		return 0;
	}
	memcpy(fl + a - FLASH_CH, b, n);
	return 1;
}

static chan_t chan(const char *name, uint32_t rx, uint32_t tx, uint16_t rxtone, uint16_t txtone,
                   uint8_t flags, uint8_t digital, uint8_t cc, uint8_t ts, uint8_t power, uint8_t sq) {
	chan_t c;
	memset(&c, 0, sizeof c);
	strncpy(c.name, name, sizeof c.name - 1);
	c.rx = rx; c.tx = tx; c.rx_tone = rxtone; c.tx_tone = txtone;
	c.wide = flags & 1; c.am = (flags >> 2) & 3; c.skip = (flags >> 6) & 1;
	c.digital = digital; c.cc = cc; c.ts = ts; c.power = power; c.sq = sq;
	return c;
}

int main(int argc, char **argv) {
	if (argc != 2) { fprintf(stderr, "usage: make_area OUT.bin\n"); return 2; }
	memset(fl, 0xFF, sizeof fl);
	chans_load();
	if (chans_zones() != 0) { fprintf(stderr, "fresh area already has zones\n"); return 1; }

	int home = chans_new_zone("Home");
	int rep = chans_new_zone("Repeater");
	int dx = chans_new_zone("DX");
	if (home < 0 || rep < 0 || dx < 0) { fprintf(stderr, "no zone\n"); return 1; }

	chan_t c;
	c = chan("Calling", 146520000, 146520000, 0, 0, 0, 0, 0, 1, 1, 0);
	if (!chans_add(home, -1, &c)) return 1;
	c = chan("Town", 147480000, 147480000, 1000, 1000, 0, 0, 0, 1, 2, 3);
	if (!chans_add(home, -1, &c)) return 1;
	c = chan("AM Net", 145100000, 0, 0, 0, 0x04, 0, 0, 1, 0, 0); // AM, receive only
	if (!chans_add(rep, -1, &c)) return 1;
	c = chan("Wide", 446000000, 446000000, 0, 0, 1, 0, 0, 1, 3, 0); // wide FM
	if (!chans_add(rep, -1, &c)) return 1;
	c = chan("DCS", 445000000, 440000000, 0x809F, 0xC09F, 0, 0, 0, 1, 1, 0); // DCS 237 (0o237), inverted TX
	if (!chans_add(dx, -1, &c)) return 1;
	c = chan("SkipMe", 146940000, 146340000, 885, 885, 0x40, 0, 0, 1, 0, 0); // left out of scans
	if (!chans_add(dx, -1, &c)) return 1;

	FILE *f = fopen(argv[1], "wb");
	if (!f) { perror("open"); return 1; }
	if (fwrite(fl, 1, sizeof fl, f) != sizeof fl) { perror("write"); return 1; }
	fclose(f);
	return 0;
}
