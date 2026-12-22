// SPDX-License-Identifier: MIT
// Decode a Galena DM-32 channel-area image with the radio's own src/chans.c and print the fields the
// driver promises to preserve. The Python test compares this output before and after a CHIRP edit.
//
// usage: dump_area AREA.bin
#include <stdio.h>
#include <string.h>
#include <stdint.h>

#include "../../../src/chans.h"
#include "../../../src/flash.h"

static unsigned char fl[FLASH_CH_END - FLASH_CH];
#define AREA_RECS (FLASH_CH + 3u * 4096u)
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

int main(int argc, char **argv) {
	if (argc != 2) { fprintf(stderr, "usage: dump_area AREA.bin\n"); return 2; }
	FILE *f = fopen(argv[1], "rb");
	if (!f) { perror("open"); return 1; }
	if (fread(fl, 1, sizeof fl, f) != sizeof fl) { fprintf(stderr, "short area\n"); return 1; }
	fclose(f);

	chans_load();
	printf("zones %d\n", chans_zones());
	for (int z = 0; z < chans_zones(); z++) {
		printf("zone %d name=%s len=%d\n", z, chans_zone_name(z), chans_zone_len(z));
		for (int i = 0; i < chans_zone_len(z); i++) {
			int rec = chans_rec_of(z, i);
			uint8_t r[CH_REC];
			if (rec >= 0 && flash_read(AREA_RECS + CH_REC * (uint32_t)rec, r, CH_REC)) {
				chan_t c;
				chans_decode(r, &c);
				printf("rec %d rx=%u tx=%u rxtone=%u txtone=%u flags=%u digital=%u cc=%u ts=%u sq=%u power=%u tg=%u rxg=%u\n",
					rec, c.rx, c.tx, c.rx_tone, c.tx_tone, c.wide | c.group << 1 | c.am << 2 | c.power << 4 | c.skip << 6,
					c.digital, c.cc, c.ts, c.sq, c.power, c.tg, c.rxg);
			} else {
				printf("rec %d missing\n", rec);
			}
		}
	}
	return 0;
}
