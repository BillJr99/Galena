// SPDX-License-Identifier: GPL-3.0-or-later
// Builds the AIS capture the glue test feeds the fake wide tap: one made-up ship (a type 5 with its name)
// modulated as GMSK at 9600 bit/s over the modeled radio, at 32 kHz like the real tap.
//   gcc -O1 -w -Isrc -o build/ais_gen tests/ais_gen.c src/hdlc.c -lm && build/ais_gen build/ais_capture.bin
#define main ais_test_main
#include "ais_test.c"
#undef main

int main(int argc, char **argv)
{
	if (argc < 2) { fprintf(stderr, "usage: ais_gen OUT [WIDE_OUT]\n"); return 2; }
	hdr(5, 366444444u);
	text_put(112, 20, "TEST SHIP");
	put(232, 8, 60);
	text_put(302, 20, "PHILADELPHIA");
	uint8_t bits[4096];
	size_t nb = air_line(msg, 53, bits);
	int16_t *s = NULL;
	size_t m = air_radio(bits, nb, 25, 0, 0, 2.0, &s);
	FILE *f = fopen(argv[1], "wb");
	if (!f) { perror(argv[1]); return 2; }
	size_t w = fwrite(s, sizeof s[0], m, f);
	fclose(f);
	free(s);
	if (argc > 2) {
		// The widest fields the screen must fit: a 20-character name, call sign and destination, a
		// 179.99999 W / 89.99999 N position, 102.2 kn, 359.9 deg and heading 200 (which the
		// receiver keeps; the detail page does not draw it yet). Two transmissions with a gap.
		uint8_t b1[1024], b2[1024];
		int16_t *s1 = NULL, *s2 = NULL;
		hdr(5, 999999999u);
		text_put(70, 7, "WWWWWWW");
		text_put(112, 20, "WWWWWWWWWWWWWWWWWWWW");
		put(232, 8, 255);
		text_put(302, 20, "WWWWWWWWWWWWWWWWWWWW");
		size_t n1 = air_line(msg, 53, b1);
		size_t m1 = air_radio(b1, n1, 25, 0, 0, 2.0, &s1);
		hdr(1, 999999999u);
		put(38, 4, 0); put(50, 10, 1022); put(61, 28, 179 * 600000); put(89, 27, 89 * 600000);
		put(116, 12, 3599); put(128, 9, 200);
		size_t n2 = air_line(msg, 21, b2);
		size_t m2 = air_radio(b2, n2, 25, 0, 0, 2.0, &s2);
		static const int16_t gap[2000];
		f = fopen(argv[2], "wb");
		if (!f) { perror(argv[2]); return 2; }
		size_t w1 = fwrite(s1, sizeof s1[0], m1, f);
		size_t wg = fwrite(gap, sizeof gap[0], sizeof gap / sizeof gap[0], f);
		size_t w2 = fwrite(s2, sizeof s2[0], m2, f);
		fclose(f);
		free(s1); free(s2);
		if (w1 != m1 || wg != sizeof gap / sizeof gap[0] || w2 != m2) return 1;
	}
	printf("%zu\n", m);
	return w == m ? 0 : 1;
}
