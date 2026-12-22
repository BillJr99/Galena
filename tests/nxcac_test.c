#include <stdio.h>
#include <string.h>
#include "../src/nxdnfec.h"
#include "../src/nxdn.h"
int main(void)
{
	uint8_t f[192], in[20] = { 0 }, out[20];
	memset(f, 0, sizeof f);
	nx_begin(f, NX_LICH(0, 0, 0, 0) | 0);
	in[0] = 0x05; in[1] = 0x04; in[3] = 0x20; in[4] = 0x12; in[5] = 0x34; in[6] = 0x00; in[7] = 0x65; in[8] = 0x01; in[9] = 0x2C;
	nx_cac_put(f, in);
	int r = nx_cac_get(f, out);
	printf("clean: %d %s\n", r, memcmp(in, out, 19) ? "DIFF" : "same");
	f[40] ^= 3; f[77] ^= 2; f[120] ^= 1;	// errors
	r = nx_cac_get(f, out);
	printf("3 symbol errors: %d %s\n", r, memcmp(in, out, 19) ? "DIFF" : "same");
	printf("lich %d\n", nx_lich(f));
	return 0;
}
