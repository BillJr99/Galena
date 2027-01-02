// host test: MMDVM frames in, bursts out to the chip; bursts heard, MMDVM frames up; round trips through src/rf FEC
#include <stdio.h>
#include <string.h>
#include "../src/hotspot.h"
#include "../src/dmr.h"
dmr_call_t dmr_call;
void (*dmr_raw_rx)(int kind, const volatile uint8_t *d, int crc_ok, int slot);
static uint8_t out[8192]; static int on;
void port_write(const uint8_t *p, int n) { memcpy(out + on, p, n); on += n; }
static uint8_t in[4096]; static int ih, it;
int port_getc(void) { return it < ih ? in[it++] : -1; }
static struct { int t, n; uint8_t d[27]; } pushed[64]; static int np;
int dmr_raw_space(void) { return 32 - np % 32; }
int dmr_raw_push(int t, const uint8_t *d, int n) { pushed[np].t = t; pushed[np].n = n; memcpy(pushed[np].d, d, n); np++; return 1; }
int dmr_raw_begin(uint32_t hz, int p) { return 1; }
void dmr_raw_end(int now) {}
int dmr_transmitting(void) { return 1; }
void dmr_tx_cleanup(void) {}
static int hot_refuse;
int radio_hotspot(int on_, uint32_t hz, int cc) { printf("radio_hotspot %d %u cc %d\n", on_, hz, cc); return hot_refuse ? 0 : 1; }
int tx_policy_ok(uint32_t hz, int digital) { (void)hz; (void)digital; return 1; }	// tests: the hotspot may key
int radio_power(void) { return 1; }
static uint32_t tk; uint32_t board_ticks(void) { return tk += 84000; }
static void host(uint8_t cmd, const uint8_t *p, int n) { in[ih++] = 0xE0; in[ih++] = (uint8_t)(n + 3); in[ih++] = cmd; memcpy(in + ih, p, n); ih += n; }
static int fails;
#define CHECK(c, m) do { if (!(c)) { printf("FAIL %s\n", m); fails++; } else printf("ok   %s\n", m); } while (0)
int main(void)
{
	hotspot_enable(1);
	host(0x00, 0, 0);
	uint8_t cfg[16] = { 0x80, 0x02, 10, 2, 0, 0, 3 }; host(0x02, cfg, 7);
	uint8_t fq[9] = { 0, 0x40, 0x7E, 0x24, 0x1A, 0x40, 0x7E, 0x24, 0x1A }; host(0x04, fq, 9);	// 438.8 MHz
	host(0x01, 0, 0);
	hotspot_poll();
	CHECK(out[0] == 0xE0 && out[2] == 0x00 && out[3] == 1, "GET_VERSION answered, protocol 1");
	int acks = 0; for (int i = 0; i < on - 3; i++) if (out[i] == 0xE0 && out[i + 1] == 4 && out[i + 2] == 0x70) acks++;
	CHECK(acks == 2, "SET_CONFIG and SET_FREQ acked");
	// a receive-only app (Ships AIS or TETRA) owns the receiver: SET_FREQ is refused and told so
	on = 0; ih = it = 0; hot_refuse = 1;
	uint8_t fq2[9] = { 0, 0x40, 0x7E, 0x24, 0x1A, 0x40, 0x7E, 0x24, 0x1A }; host(0x04, fq2, 9);
	hotspot_poll();
	int naks = 0, ack2 = 0;
	for (int i = 0; i + 3 < on;) {
		if (out[i] == 0xE0 && out[i + 1] == 5 && out[i + 2] == 0x7F && out[i + 3] == 0x04) naks++;
		if (out[i] == 0xE0 && out[i + 1] == 4 && out[i + 2] == 0x70 && out[i + 3] == 0x04) ack2++;
		i += out[i + 1];
	}
	CHECK(naks == 1 && ack2 == 0, "a refused SET_FREQ is nak'ed, not acked");
	CHECK(hotspot_view.naks == 1, "the refusal is counted");
	// radio heard: header, 6 voice bursts, terminator -> frames up
	on = 0;
	uint8_t lc[12] = { 0, 0, 0, 0, 0, 91, 0x31, 0x2D, 0x4F, 0, 0, 0 }, v[27];
	for (int i = 0; i < 27; i++) v[i] = (uint8_t)(i * 37 + 5);
	dmr_raw_rx(1, lc, 1, 1);
	for (int b = 1; b <= 6; b++) dmr_raw_rx(0x100 | b, v, 1, 1);
	dmr_raw_rx(2, lc, 1, 1);
	hotspot_poll();
	int nup = 0; uint8_t frames[16][34]; for (int i = 0; i + 3 < on;) { if (out[i] == 0xE0 && out[i + 2] == 0x1A) memcpy(frames[nup++], out + i + 3, 34); i += out[i + 1]; }
	CHECK(nup == 8, "8 frames up (header, A-F, terminator)");
	// feed them back down as the host would: the chip gets the same LC and voice back
	np = 0; ih = it = 0;
	for (int i = 0; i < nup; i++) host(0x1A, frames[i], 34);
	hotspot_poll();
	CHECK(np == 8, "8 bursts to the chip");
	CHECK(pushed[0].t == 1 && !memcmp(pushed[0].d, lc, 9), "header LC through BPTC both ways");
	int vok = 1; for (int b = 0; b < 6; b++) if (pushed[1 + b].t != (0x80 | b) || memcmp(pushed[1 + b].d, v, 27)) vok = 0;
	CHECK(vok, "voice A-F through the frame both ways, indexes kept");
	CHECK(pushed[7].t == 2, "terminator");
	// a CSBK heard goes up and comes back with the same 10 bytes
	on = 0; np = 0; ih = it = 0;
	uint8_t cs[12] = { 0xBD, 0, 0x80, 0, 0, 1, 0x31, 0x2D, 0x4F, 0x22 };
	dmr_raw_rx(3, cs, 1, 1); hotspot_poll();
	host(0x1A, out + 3, 34); hotspot_poll();
	CHECK(np == 1 && pushed[0].t == 3 && !memcmp(pushed[0].d, cs, 10), "CSBK up and back");
	printf(fails ? "%d FAILED\n" : "all passed\n", fails);
	return fails != 0;
}
