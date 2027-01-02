// SPDX-License-Identifier: GPL-3.0-or-later
// Builds the AIS capture the glue test feeds the fake wide tap: one made-up ship (a type 5 with its name)
// modulated as GMSK at 9600 bit/s over the modeled radio, at 32 kHz like the real tap.
//   gcc -O1 -w -Isrc -o build/ais_gen tests/ais_gen.c src/hdlc.c -lm && build/ais_gen build/ais_capture.bin
#define main ais_test_main
#include "ais_test.c"
#undef main

int main(int argc, char **argv)
{
	if (argc < 2) { fprintf(stderr, "usage: ais_gen OUT\n"); return 2; }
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
	printf("%zu\n", w);
	return w == m ? 0 : 1;
}
