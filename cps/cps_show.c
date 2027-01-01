// SPDX-License-Identifier: GPL-3.0-or-later
// Prints a stock DM-32UV codeplug file on the host: the radio name and ID, then every channel's name,
// receive and transmit frequency, mode, color code and time slot, then every zone and its members.
// Make target: make cps-show FILE=<file>.data. Refuses a wrong size or another model on stderr with
// exit 1; a missing file or argument exits 2.
#include <stdio.h>
#include "stock_import.h"

static const char *mode_of(const cps_channel_t *c) { return c->digital ? "digital" : "analog"; }

int main(int argc, char **argv)
{
	if (argc != 2) {
		fprintf(stderr, "usage: cps-show <file>.data\n");
		return 2;
	}
	FILE *f = fopen(argv[1], "rb");
	if (!f) {
		fprintf(stderr, "%s: cannot open\n", argv[1]);
		return 2;
	}
	static uint8_t img[CPS_IMAGE_BYTES];
	size_t got = fread(img, 1, sizeof img, f);
	fclose(f);
	if (got != CPS_IMAGE_BYTES) {
		fprintf(stderr, "%s: %lu bytes, want %d (a stock DM-32UV codeplug)\n",
			argv[1], (unsigned long)got, CPS_IMAGE_BYTES);
		return 1;
	}
	static cps_channel_t chs[CPS_MAX_CHANNELS];
	static cps_zone_t zns[CPS_MAX_ZONES];
	cps_stock_t o = { .channels = chs, .zones = zns };
	int rc = cps_stock_import(img, sizeof img, &o);
	if (rc == CPS_ERR_MODEL) {
		fprintf(stderr, "%s: not a DM-32UV codeplug\n", argv[1]);
		return 1;
	}
	if (rc == CPS_ERR_COUNT) {
		fprintf(stderr, "%s: a channel or zone count is past the limits\n", argv[1]);
		return 1;
	}
	if (rc != CPS_OK) {
		fprintf(stderr, "%s: not a stock codeplug (error %d)\n", argv[1], rc);
		return 1;
	}
	printf("radio %s id %u channels %d zones %d\n", o.radio_name, o.radio_id, o.n_channels, o.n_zones);
	for (int i = 0; i < o.n_channels; i++) {
		const cps_channel_t *c = &chs[i];
		printf("ch %d %s rx %u tx %u mode %s cc %u ts %u\n",
			i + 1, c->name, c->rx_hz, c->tx_hz, mode_of(c), (unsigned)c->cc, (unsigned)c->ts);
	}
	for (int i = 0; i < o.n_zones; i++) {
		const cps_zone_t *z = &zns[i];
		printf("zone %d %s members", i + 1, z->name);
		for (int k = 0; k < z->n; k++) printf(" %u", (unsigned)z->ch[k] + 1);
		printf("\n");
	}
	return 0;
}
