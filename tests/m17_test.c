// M17 frames: WaveX against libm17 (the M17 Project's reference library), both ways, and with symbol errors
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "m17.h"
#include "../src/m17.h"
static int fails;
#define CHECK(c, m) do { if (!(c)) { printf("FAIL %s\n", m); fails++; } else printf("ok   %s\n", m); } while (0)
static int8_t symv(uint8_t d) { return d == 1 ? 3 : d == 0 ? 1 : d == 2 ? -1 : -3; }
int main(void)
{
	uint8_t mylsf[30]; m17_lsf(mylsf, "N7WAV", "@ALL", 0);
	lsf_t L; memset(&L, 0, sizeof L);
	set_LSF(&L, "N7WAV", "@ALL", (uint16_t)(mylsf[12] << 8 | mylsf[13]), (uint8_t[14]){0});
	CHECK(!memcmp(L.dst, mylsf, 6) && !memcmp(L.src, mylsf + 6, 6) && !memcmp(L.crc, mylsf + 28, 2), "LSF (callsigns, type, CRC) = libm17's");
	int8_t ref[192]; uint8_t mine[192]; int8_t mys[192];
	gen_frame_i8(ref, NULL, FRAME_LSF, &L, 0, 0);
	m17_frame_lsf(mine, mylsf); for (int i = 0; i < 192; i++) mys[i] = symv(mine[i]);
	CHECK(!memcmp(ref, mys, 192), "LSF frame symbols = libm17's");
	uint8_t data[16]; for (int i = 0; i < 16; i++) data[i] = (uint8_t)(i * 29 + 7);
	int same = 1;
	for (int cnt = 0; cnt < 6; cnt++) {
		gen_frame_i8(ref, data, FRAME_STR, &L, (uint8_t)cnt, (uint16_t)(cnt + 100));
		m17_frame_stream(mine, mylsf, cnt, (uint16_t)(cnt + 100), data);
		for (int i = 0; i < 192; i++) if (symv(mine[i]) != ref[i]) same = 0;
	}
	CHECK(same, "stream frame symbols (6 LICH counts) = libm17's");
	// decode libm17's frames with WaveX's decoder, with 6 symbol errors
	gen_frame_i8(ref, data, FRAME_STR, &L, 3, 4242);
	for (int e = 0; e < 6; e++) { int k = 8 + (e * 37) % 184; ref[k] = (int8_t)(ref[k] == 3 ? -1 : 3); }
	uint8_t lich[6], got[16]; uint16_t fn;
	int r = m17_decode_stream(ref + 8, lich, &fn, got);
	CHECK((r & 1) && fn == 4242 && !memcmp(got, data, 16), "libm17 stream frame decoded (6 symbol errors)");
	CHECK((r & 2) && !memcmp(lich, mylsf + 15, 5) && (lich[5] >> 5) == 3, "its LICH (count 3) decoded");
	gen_frame_i8(ref, NULL, FRAME_LSF, &L, 0, 0); ref[50] = -ref[50]; ref[120] = -ref[120];
	uint8_t lsf2[30];
	CHECK(m17_decode_lsf(ref + 8, lsf2) && !memcmp(lsf2, mylsf, 30), "libm17 LSF decoded (2 symbol errors)");
	// libm17 decodes ours
	m17_frame_stream(mine, mylsf, 2, 77, data); float pf[184]; for (int i = 0; i < 184; i++) pf[i] = symv(mine[8 + i]);
	uint8_t fd[16], li[5], lc; uint16_t fnn;
	decode_str_frame(fd, li, &fnn, &lc, pf);
	CHECK(fnn == 77 && !memcmp(fd, data, 16) && lc == 2, "libm17 decodes WaveX's stream frame");
	char cs[10]; m17_call_decode(mylsf + 6, cs); CHECK(!strcmp(cs, "N7WAV"), "callsign base-40 round trip");
	printf(fails ? "%d FAILED\n" : "all passed\n", fails);
	return fails;
}
