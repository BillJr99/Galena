// WIRES-X loop test: our request frames decode as Data FR; a node-style reply parses into ysf.wx_*
#include <stdio.h>
#include <string.h>
#include "../src/ysf.c"
#include "../src/ysftx.h"
void ysftx_test_frame(int fi, int fn, int ft, const uint8_t *a, const uint8_t *b);
static const int8_t sym[4] = { 1, 3, -1, -3 };
static void drain(void)
{
	uint8_t o[36]; static int8_t s[480]; int n = 0, r;
	do { r = ysftx_chunk(o); if (!r) break;
		for (int i = 0; i < 144; i++) { s[n++] = sym[(o[i >> 2] >> (6 - 2 * (i & 3))) & 3]; if (n == 480) { frame(s, 480); n = 0; } }
	} while (r == 1);
}
int main(void)
{
	uint8_t u[20]; ysftx_cfg_t c; memset(&c, 0, sizeof c); strcpy(c.call, "N0CALL");
	ysftx_wx_unit(2, 12345, 7, u);
	printf("unit:"); for (int i = 0; i < 12; i++) printf(" %02X", u[i]); printf("\n");
	ysftx_wx(&c, u, 20); drain();
	printf("request: frames %u bad %u ids %u src '%s' dst '%s' dt %d\n", ysf.frames, ysf.bad, ysf.ids, ysf.src, ysf.dst, ysf.dt);
	// a linked reply: 5D 41 5F 26, node 54321 "WAVEXNODE ", status '3' at 35, room 12345 "AMERICA LINK" at 41
	uint8_t d[100]; memset(d, ' ', sizeof d);
	d[0] = 1; d[1] = 0x5D; d[2] = 0x41; d[3] = 0x5F; d[4] = 0x26; memcpy(d + 5, "54321WAVEXNODE", 14); d[35] = '3';
	memcpy(d + 36, "12345AMERICA LINK", 17);
	int end = 60; d[end] = 3; uint8_t s = 0; for (int i = 0; i <= end; i++) s += d[i]; d[end + 1] = s;
	// frames: FN 1 DCH2 = d[0..19]; FN 2: d[20..59]; FN 3: d[60..99]; FT 3
	uint8_t blank[20]; memset(blank, ' ', 20);
	ysftx_test_frame(1, 0, 3, blank, blank); ysftx_test_frame(1, 1, 3, blank, d); ysftx_test_frame(1, 2, 3, d + 20, d + 40); ysftx_test_frame(1, 3, 3, d + 60, d + 80); ysftx_test_frame(2, 0, 3, blank, blank);
	drain();
	printf("reply: seq %u cmd %d node %05u '%s' status %d room %05u '%s'\n", ysf.wx_seq, ysf.wx_cmd, ysf.wx_node_id, ysf.wx_node, ysf.wx_status, ysf.wx_room, ysf.wx_name);
	// EA7JRS: the rooms request (cmd 4) and a search by name (cmd 5), and connect by a text ID
	uint8_t q[60];
	if (!ysftx_wx_req(4, 1, 0, 8, q) || q[2] != 0x66 || q[5] != '0' || q[6] != '1' || q[7] != '0' || q[8] != '0' || q[9] != '1') { printf("FAIL rooms request\n"); return 1; }
	if (!ysftx_wx_req(5, 1, "america", 8, q) || q[2] != 0x66 || q[5] != '1' || q[6] != '1' || strncmp((char *)q + 10, "AMERICA", 7)) { printf("FAIL name search\n"); return 1; }
	if (ysftx_wx_req(5, 1, 0, 8, q) != 60) { printf("FAIL search length\n"); return 1; }
	uint8_t cid[20]; ysftx_wx_connect_id("***P0", 9, cid);
	if (cid[2] != 0x23 || strncmp((char *)cid + 5, "***P0", 5)) { printf("FAIL connect id\n"); return 1; }
	printf("rooms request, name search and text-ID connect: ok\n");
	return 0;
}
