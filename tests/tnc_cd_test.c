// Copyright (C) 2026 Manuel - EA7JRS. SPDX-License-Identifier: GPL-3.0-or-later
// The WA8LMF TNC Test CD (wa8lmf.net/TNCtest, the de facto measure of APRS receivers) through WaveX's 1200 baud
// receiver (afsk.c) on the PC. Not in make test: the CD's audio is WA8LMF's, not part of this repository.
// Make the tracks 8 kHz mono, as the radio hears (the CD's tracks are 44.1 kHz stereo FLAC, version 2):
//   ffmpeg -i 01_40_MI.FLA -af "pan=mono|c0=c0" -ar 8000 -f s16le 01.raw
// then:  make tnccd && ./build/tnc_cd_test 01.raw 02.raw ...
// Frames with a good FCS, each once. At 8 kHz (December 2026): track 1 (40 minutes of Los Angeles traffic, flat)
// 949, track 2 (the same with de-emphasis) 918, track 3 (100 Mic-E bursts) 100, track 4 (a mobile, 25 minutes) 90
// (two slicers: 951, 520, 100, 88; with the tone levels' slicer: 954, 751, 100, 89).
// Dire Wolf 1.8's atest, same 8 kHz files: 978, 927, 100, 99 (at 44.1 kHz: 1005 and 982 on tracks 1 and 2).
#include <stdio.h>
#include <stdlib.h>
#include "afsk.h"
static long n, kinds[3];
static void cb(const uint8_t *f, int len, int kind, int fixed) { (void)f; (void)len; (void)fixed; n++; if (kind >= 0 && kind < 3) kinds[kind]++; }
int main(int argc, char **argv)
{
	if (argc < 2) { fprintf(stderr, "usage: tnc_cd_test track.raw ... (8 kHz mono s16le)\n"); return 2; }
	for (int a = 1; a < argc; a++) {
		FILE *fp = fopen(argv[a], "rb");
		if (!fp) { perror(argv[a]); return 1; }
		n = kinds[0] = kinds[1] = kinds[2] = 0;
		afsk_init(cb);
		int16_t b[256]; size_t r;
		while ((r = fread(b, 2, 256, fp)) > 0) afsk_samples(b, (int)r);
		fclose(fp);
		printf("%s: %ld frames (AX.25 %ld, FX.25 %ld, IL2P %ld)\n", argv[a], n, kinds[0], kinds[1], kinds[2]);
	}
	return 0;
}
