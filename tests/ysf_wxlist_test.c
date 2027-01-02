// YSF WIRES-X room list (EA7JRS): the decoder takes the node's records, dedupes them, keeps a text ID,
// ends a reply on ETX or a bad checksum, and reports a reply cut short (wl_pos over 1100) as done 2.
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "../src/ysf.c"
int voice_room(void) { return 1; }
void voice_out(const int16_t *p) { (void)p; }
void voice_idle_check(void) {}
void imbe_init(void) {}
void imbe_decode(int16_t *v, int16_t *pcm) { (void)v; memset(pcm, 0, 320); }
int p25_codeword_vector(const uint8_t *cw, int16_t *v, int *e0) { (void)cw; (void)v; *e0 = 0; return 0; }
int p25_codeword_vector_soft(const uint8_t *cw, const uint8_t *r, int16_t *v, int *e0) { (void)cw; (void)r; (void)v; *e0 = 0; return 0; }
const uint8_t *fsk4_rel_of(const int8_t *s) { (void)s; return 0; }
void fsk4_start(const fsk4_cfg_t *c) { (void)c; }
void fsk4_samples(const int16_t *x, int n) { (void)x; (void)n; }
int fsk4_locked(void) { return 1; }
static int fails;
#define CHECK(c, m) do { if (!(c)) { printf("FAIL %s\n", m); fails++; } else printf("ok   %s\n", m); } while (0)
static ysf_wx_list_t L;
static uint8_t pay[120];
static void payload(void)	// a header, one 50-byte record, ETX and a checksum
{
	memset(pay, ' ', sizeof pay);
	pay[1] = 0x5D; pay[2] = 0x46; pay[3] = 0x5F; pay[4] = 0x26;
	memcpy(pay + 25, "001", 3); pay[28] = 0x0D;
	pay[29] = '5'; memcpy(pay + 30, "12345", 5); memcpy(pay + 35, "AMERICA LINK", 12);
	memcpy(pay + 51, "12", 2); pay[79] = 3;
	uint8_t s = 0; for (int i = 0; i <= 79; i++) s += pay[i]; pay[80] = s;
}
static void feed(int fn, const uint8_t *d1, const uint8_t *d2) { ysf.fn = (uint8_t)fn; wl_frame(1, 1, d1, d2); }
int main(void)
{
	dvmem_owner = DV_YSFLIST; memset(&L, 0, sizeof L); ysf_wx_list = &L;
	payload(); ysf.fn = 1; ysf.ft = 4; ysf.bn = 0; ysf.bt = 8;
	feed(1, pay, pay);					// frame 1: DCH2 carries bytes 0..19
	for (int f = 2; f <= 4; f++) { int at = (2 * f - 3) * 20; feed(f, pay + at, pay + at + 20); }
	CHECK(L.n == 1 && !strcmp(L.r[0].id, "12345") && !strcmp(L.r[0].name, "AMERICA LINK") && L.r[0].users == 12, "a room is read");
	CHECK(L.done == 1 && L.seq >= 1, "a good reply ends complete");
	L.seq = 0; ysf.fn = 1; ysf.bn = 0; ysf.bt = 8; wl_on = 0;
	feed(1, pay, pay); for (int f = 2; f <= 4; f++) { int at = (2 * f - 3) * 20; feed(f, pay + at, pay + at + 20); }
	CHECK(L.n == 1 && L.seq > 0, "a repeated room is dropped");
	dvmem_owner = DV_YSFLIST; memset(&L, 0, sizeof L); ysf_wx_list = &L;
	pay[30] = '*'; pay[31] = '*'; pay[32] = '*'; pay[33] = 'P'; pay[34] = '0';
	uint8_t s = 0; for (int i = 0; i <= 79; i++) s += pay[i]; pay[80] = s;
	ysf.fn = 1; ysf.bn = 0; ysf.bt = 8; feed(1, pay, pay); for (int f = 2; f <= 4; f++) { int at = (2 * f - 3) * 20; feed(f, pay + at, pay + at + 20); }
	CHECK(L.n == 1 && !strcmp(L.r[0].id, "***P0"), "a non-numeric node code is kept as text");
	dvmem_owner = DV_YSFLIST; memset(&L, 0, sizeof L); ysf_wx_list = &L; L.done = 0; L.seq = 0;
	ysf.fn = 1; ysf.bn = 0; ysf.bt = 8; feed(1, pay, pay);		// start a reply, then miss its next frame
	ysf.fn = 9; ysf.bn = 0; feed(9, pay, pay);
	CHECK(L.done == 2, "a missed frame cuts the reply short");
	dvmem_owner = DV_YSFLIST; memset(&L, 0, sizeof L); ysf_wx_list = &L; L.done = 0; L.seq = 0;
	payload(); ysf.fn = 1; ysf.bn = 0; ysf.bt = 8; feed(1, pay, pay); for (int f = 2; f <= 4; f++) { int at = (2 * f - 3) * 20; feed(f, pay + at, pay + at + 20); }
	L.done = 0; L.seq = 0; pay[80] ^= 0xFF;				// break the checksum on a fresh reply
	ysf.fn = 1; ysf.bn = 0; ysf.bt = 8; feed(1, pay, pay); for (int f = 2; f <= 4; f++) { int at = (2 * f - 3) * 20; feed(f, pay + at, pay + at + 20); }
	CHECK(L.done == 2, "a bad checksum cuts the reply short");
	dvmem_owner = DV_YSFLIST; memset(&L, 0, sizeof L); ysf_wx_list = &L; L.done = 0; uint32_t seq0 = L.seq;
	wl_on = 1; wl_pos = 0; wl_sum = 0; wl_etx = 0;
	static uint8_t big[1300]; memset(big, ' ', sizeof big); big[28] = 0x0D;
	wl_bytes(big, 1300);
	CHECK(L.done == 2 && L.seq != seq0, "a reply over 1100 bytes is cut short with the sequence moved");
	/* owner changes in the middle of a reply: no byte written after it */
	dvmem_owner = DV_YSFLIST; memset(&L, 0, sizeof L); ysf_wx_list = &L; L.done = 0;
	ysf.fn = 1; ysf.bn = 0; ysf.bt = 8; feed(1, pay, pay);		// the reply starts
	ysf_wx_list_t keep = L;
	dvmem_owner = DV_M17;					// another owner takes the shared RAM
	ysf.fn = 2; ysf.bn = 0; feed(2, pay + 20, pay + 40);
	CHECK(wl_on == 0 && !memcmp(&L, &keep, sizeof L), "an owner change stops the reply with the RAM untouched");
	printf(fails ? "%d FAILED\n" : "all passed\n", fails);
	return fails;
}
