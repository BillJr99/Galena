// host test (1.7): the receive half of each digital mode's own channel fields through the
// 40-byte record (chans.h, chmode.h). Ported from WaveX 0641959 tests/chfields_test.c and
// trimmed to the accessors this tree actually has in src/chmode.c (receive only). No radio, no
// flash: encode and decode never touch either.
#include <stdint.h>
#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include "../src/chans.h"
#include "../src/chmode.h"
#include "../src/flash.h"

static unsigned char fl[0x30000];
uint8_t port_sect[4096];
int flash_read(uint32_t a, void *b, uint32_t n) { if (a < FLASH_CH || a + n > FLASH_CH_END) { memset(b, 0xFF, n); return 1; } memcpy(b, fl + a - FLASH_CH, n); return 1; }
int flash_save(uint32_t a, const void *b, uint32_t n) { memcpy(fl + a - FLASH_CH, b, n); return 1; }

_Static_assert(sizeof(chan_t) == 60, "chan_t is 60 bytes on the host");
_Static_assert(offsetof(chan_t, settings_mode) == 59, "settings_mode sits at offset 59");

static int fails;
#define CHECK(c, ...) do { if (!(c)) { printf("FAIL %s:%d ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); fails++; } } while (0)

static chan_t round_trip(const chan_t *c, uint8_t r[CH_REC]) { chan_t d; chans_encode(c, r); chans_decode(r, &d); return d; }
static chan_t mk(int mode) { chan_t c; memset(&c, 0, sizeof c); strcpy(c.name, "T"); c.rx = c.tx = 441000000; c.digital = (uint8_t)mode; c.cc = 1; c.ts = 1; c.group = 1; return c; }

int main(void)
{
	uint8_t r[CH_REC];

	// a pre-1.7 record: no fields. Galena keeps the tones on an unmarked digital channel.
	chan_t c = mk(CHM_P25); c.rx_tone = 1000; c.tx_tone = 1000;
	chans_encode(&c, r); r[35] = 0x12; r[38] = 1;
	chan_t d; chans_decode(r, &d);
	CHECK(d.rx_tone == 1000 && d.tx_tone == 1000, "unmarked digital record keeps its tones: %u %u", d.rx_tone, d.tx_tone);
	CHECK(chm_nac_rx(&d) == -1 && chm_own_id(&d) == 0 && !chm_selective(&d) && !chm_any(&d), "old record has no fields");
	// FM keeps its tones
	c = mk(CHM_FM); c.rx_tone = 885; c.tx_tone = 0x8000 | 023; d = round_trip(&c, r);
	CHECK(d.rx_tone == 885 && d.tx_tone == (0x8000 | 023), "FM tones %u %u", d.rx_tone, d.tx_tone);
	// 1.7 (N2UGS): the FM CTCSS tail (record byte 37), an old record's FF reads as Off
	c = mk(CHM_FM); c.ctcss_tail = 2; d = round_trip(&c, r);
	CHECK(r[37] == 2 && d.ctcss_tail == 2, "the CTCSS tail is byte 37: %02x %u", r[37], d.ctcss_tail);
	c.ctcss_tail = 1; chans_encode(&c, r); CHECK(r[37] == 1, "the 180 tail: %02x", r[37]);
	c.ctcss_tail = 3; chans_encode(&c, r); CHECK(r[37] == 3, "the 55 Hz tail: %02x", r[37]);
	c.ctcss_tail = 0; chans_encode(&c, r); r[37] = 0xFF; chans_decode(r, &d);
	CHECK(d.ctcss_tail == 0, "an erased byte 37 reads as Off: %u", d.ctcss_tail);
	c = mk(CHM_DMR); c.ctcss_tail = 2; d = round_trip(&c, r);
	CHECK(d.ctcss_tail == 0, "a digital channel has no CTCSS tail: %u", d.ctcss_tail);

	// P25: NAC, own ID, selective, receive list
	c = mk(CHM_P25); c.tg = 10200; chm_set_nac_rx(&c, 0x293); chm_set_own_id(&c, 3101234); chm_set_selective(&c, 1); c.rxg = 3;
	d = round_trip(&c, r);
	CHECK(r[22] == 0x93 && r[23] == 0x82, "P25 NAC bytes %02x %02x", r[22], r[23]);
	CHECK(r[28] & 0x80, "P25: byte 28 bit 7");
	CHECK(chm_nac_rx(&d) == 0x293 && chm_own_id(&d) == 3101234 && chm_selective(&d) && d.tg == 10200 && d.rxg == 3, "P25 fields");
	CHECK(d.settings_mode == CHM_P25, "decode records the owning mode");
	chm_set_nac_rx(&c, 0xF7E); d = round_trip(&c, r);
	CHECK(chm_nac_rx(&d) == 0xF7E, "P25 any NAC");
	CHECK(d.cc == 1 && d.ts == 1, "P25 keeps cc/ts bits %d %d", d.cc, d.ts);

	// save/load: a marked receive-settings record written to the flash area and read back
	c = mk(CHM_P25); c.tg = 10200; chm_set_nac_rx(&c, 0x293); chm_set_own_id(&c, 3101234);
	chm_set_selective(&c, 1); c.rxg = 3;
	chans_encode(&c, r);
	flash_save(FLASH_CH + 3 * 4096u, r, CH_REC);
	uint8_t saved[CH_REC];
	flash_read(FLASH_CH + 3 * 4096u, saved, CH_REC);
	chan_t loaded; chans_decode(saved, &loaded);
	CHECK(loaded.digital == CHM_P25 && loaded.settings_mode == CHM_P25 &&
	      chm_nac_rx(&loaded) == 0x293 && chm_own_id(&loaded) == 3101234 &&
	      chm_selective(&loaded) && loaded.rxg == 3, "save/load keeps the P25 receive settings");

	// the P25 id must not leak to NXDN after a mode change and a RAN setter (s4-mode change.c)
	c = mk(CHM_P25); chm_set_own_id(&c, 123); chm_set_nac_rx(&c, 0x321);
	c.digital = CHM_NXDN;
	CHECK(chm_own_id(&c) == 0, "P25 id does not leak to NXDN: %u", chm_own_id(&c));
	chm_set_ran_rx(&c, 5);
	CHECK(chm_own_id(&c) == 0 && chm_ran_rx(&c) == 5, "NXDN id 0 and RAN 5 after the change: %u %d", chm_own_id(&c), chm_ran_rx(&c));
	// same-mode retention: the settings survive while the mode is unchanged
	c = mk(CHM_P25); chm_set_own_id(&c, 123);
	c.digital = CHM_P25;
	CHECK(chm_own_id(&c) == 123, "same-mode P25 id retained");
	c = mk(CHM_NXDN); chm_set_ran_rx(&c, 5); chm_set_own_id(&c, 4321);
	c.digital = CHM_NXDN;
	CHECK(chm_ran_rx(&c) == 5 && chm_own_id(&c) == 4321, "same-mode NXDN settings retained");

	// NXDN: RAN and the unit id
	c = mk(CHM_NXDN96); c.tg = 65000; chm_set_ran_rx(&c, 0); chm_set_own_id(&c, 70000); d = round_trip(&c, r);
	CHECK(chm_ran_rx(&d) == 0 && chm_own_id(&d) == 0, "NXDN RAN / id over 65519 dropped: %d %u", chm_ran_rx(&d), chm_own_id(&d));
	chm_set_own_id(&c, 4321); d = round_trip(&c, r);
	CHECK(chm_own_id(&d) == 4321 && r[35] == (4321 & 255) && r[36] == (4321 >> 8), "NXDN unit id");

	// dPMR: colour code, own id, and the common-ID set
	c = mk(CHM_DPMR); c.tg = 16777215; chm_set_dpmr_cc(&c, 63); chm_set_own_id(&c, 1234567); d = round_trip(&c, r);
	CHECK(chm_dpmr_cc(&d) == 63 && chm_own_id(&d) == 1234567 && d.tg == 16777215, "dPMR");
	CHECK(dpmr_id_air(1234567) == 0x1B91FD, "1234567 -> %06X", dpmr_id_air(1234567));
	CHECK(dpmr_id_air(123460) == 0x02C00B, "0123460 -> %06X", dpmr_id_air(123460));
	CHECK(dpmr_id_parse("012345*") == 10012345 && dpmr_id_air(10012345) == 0x02C00A, "012345* -> %06X", dpmr_id_air(10012345));
	CHECK(dpmr_id_parse("468956*") == 10468956 && dpmr_id_air(10468956) == 0x68BF08, "468956* -> %06X", dpmr_id_air(10468956));
	CHECK(dpmr_id_parse("999****") == 11110999 && dpmr_id_air(11110999) == 0xDF6767, "999**** -> %06X", dpmr_id_air(11110999));
	CHECK(dpmr_id_parse("*") == DPMR_ALL && dpmr_id_air(DPMR_ALL) == 0xF833A6, "******* -> %06X", dpmr_id_air(DPMR_ALL));
	CHECK(dpmr_id_parse("0*") == 11111000 && dpmr_id_air(11111000) == 0xF8339C && dpmr_id_air(dpmr_id_parse("9******")) == 0xF833A5, "n****** -> F8339C + n");
	CHECK(dpmr_id_of_air(0x1B91FD) == 1234567 && dpmr_id_of_air(0x02C00A) == 10012345 && dpmr_id_of_air(0xF833A6) == DPMR_ALL &&
	      dpmr_id_of_air(0xF833A1) == 11111005 && dpmr_id_of_air(0xDF6767) == 11110999, "the 24 bits back to the IDs");
	CHECK(dpmr_id_of_air(0xFFFDC0) == (DPMR_RAW | 0xFFFDC0) && dpmr_id_air(DPMR_RAW | 0xFFFDC0) == 0xFFFDC0, "a gateway's address kept as received");
	CHECK(dpmr_id_of_air(0x1B91FD + 4 * 11) == (DPMR_RAW | (0x1B91FD + 4 * 11)), "'*' between digits (12345*7): outside the plan");
	{	// every common ID there is, to the air and back
		int bad = 0; uint32_t last = 0;
		for (uint32_t a = 0; a <= 0xDF6767u; a++) { uint32_t id = dpmr_id_of_air(a); if (!(id & DPMR_RAW) && dpmr_id_air(id) != a) bad++; if (id < 10000000u && id < last) bad++; if (id < 10000000u) last = id; }
		for (uint32_t id = 0; id < 10000000u; id += 7) if (dpmr_id_of_air(dpmr_id_air(id)) != id) bad++;
		for (uint32_t n = 0; n < 10; n++) if (dpmr_id_of_air(dpmr_id_air(11111000u + n)) != 11111000u + n) bad++;
		CHECK(!bad, "each common ID to the air and back: %d wrong", bad);
	}
	{
		char s[24];
		dpmr_id_put(s, 123); CHECK(!strcmp(s, "0000123"), "shown %s", s);
		dpmr_id_put(s, 10123456); CHECK(!strcmp(s, "123456*"), "shown %s", s);
		dpmr_id_put(s, 11111003); CHECK(!strcmp(s, "3******"), "shown %s", s);
		dpmr_id_put(s, DPMR_ALL); CHECK(!strcmp(s, "All call"), "shown %s", s);
		dpmr_id_put(s, DPMR_RAW | 0xFFFDC0); CHECK(!strcmp(s, "ID FFFDC0"), "shown %s", s);
		CHECK(dpmr_id_parse("12*") == 0xFFFFFFFFu && dpmr_id_parse("1234567*") == 0xFFFFFFFFu && dpmr_id_parse("12345678") == 0xFFFFFFFFu &&
		      dpmr_id_parse("1*2") == 0xFFFFFFFFu && dpmr_id_parse("0123456") == 123456 && dpmr_id_parse("123*") == 11110123, "typing: what is a common ID");
	}
	CHECK(dpmr_id_hits(DPMR_ALL, 1234567) && dpmr_id_hits(11111001, 1234567) && !dpmr_id_hits(11111002, 1234567), "all calls");
	CHECK(dpmr_id_hits(10123456, 1234567) && dpmr_id_hits(11012345, 1234567) && dpmr_id_hits(11110123, 1234567) && !dpmr_id_hits(10123457, 1234567), "talk groups by digits");
	CHECK(dpmr_id_hits(1234567, 1234567) && !dpmr_id_hits(1234568, 1234567) && dpmr_id_hits(DPMR_RAW | 0xFFFDF0, 1234567) && !dpmr_id_hits(DPMR_RAW | 0xFFFDC0, 1234567), "to it; ALLI; not a gateway's");

	// YSF: the RX DG-ID
	c = mk(CHM_YSF); chm_set_dgid_rx(&c, 42); d = round_trip(&c, r);
	CHECK(chm_dgid_rx(&d) == 42, "YSF RX DG-ID");
	c = mk(CHM_YSF); d = round_trip(&c, r);
	CHECK(chm_dgid_rx(&d) == 0, "YSF 1.6 DG-ID open");

	// M17: CAN and only-that-CAN
	c = mk(CHM_M17); chm_set_can(&c, 7); chm_set_can_only(&c, 1); d = round_trip(&c, r);
	CHECK(chm_can(&d) == 7 && chm_can_only(&d), "M17 CAN");
	chm_set_can_only(&c, 0); d = round_trip(&c, r);
	CHECK(chm_can(&d) == 7 && !chm_can_only(&d), "M17 CAN only cleared");

	// The preference can be stored before the CAN. Only a valid CAN activates the filter.
	c = mk(CHM_M17); chm_set_can_only(&c, 1); d = round_trip(&c, r);
	CHECK(chm_any(&d) && chm_can(&d) == -1 && !chm_can_only(&d), "stored preference alone does not filter");
	chm_set_can(&d, 12);
	CHECK(chm_can_only(&d) && chm_can(&d) == 12, "setting a CAN activates the stored preference");
	chm_set_can(&d, -1);
	CHECK(!chm_can_only(&d) && chm_can(&d) == -1, "removing the CAN stops filtering");
	chm_reset(&d); chm_set_can(&d, 12);
	CHECK(!chm_can_only(&d), "reset forgets the preference");
	chm_set_can_only(&d, 1); d.digital = CHM_NXDN;
	CHECK(chm_ran_rx(&d) == -1 && !chm_can_only(&d), "M17 settings cannot enable an NXDN filter");
	chm_set_ran_rx(&d, 5); d.digital = CHM_M17;
	CHECK(chm_can(&d) == -1, "NXDN RAN does not become a CAN");

	// DMR: the own ID, cc/ts untouched by the high bits
	c = mk(CHM_DMR); c.cc = 15; c.ts = 2; c.tg = 3100; chm_set_own_id(&c, 3109999); d = round_trip(&c, r);
	CHECK(d.cc == 15 && d.ts == 2 && d.tg == 3100 && chm_own_id(&d) == 3109999, "DMR");
	CHECK(chm_nac_rx(&d) == -1 && chm_ran_rx(&d) == -1 && chm_can(&d) == -1, "DMR has no other mode's fields");

	// fields of one mode never read as another's
	c = mk(CHM_P25); chm_set_nac_rx(&c, 0x293); c.digital = CHM_NXDN;
	CHECK(chm_ran_rx(&c) == -1, "P25 bytes as NXDN RAN: %d", chm_ran_rx(&c));
	chm_reset(&c); CHECK(!chm_any(&c) && chm_ran_rx(&c) == -1, "reset");

	// damaged bytes: out of range reads as the radio's
	c = mk(CHM_NXDN); chm_set_ran_rx(&c, 5); c.xt[0] = 200; CHECK(chm_ran_rx(&c) == -1, "RAN 199 out of range");
	c = mk(CHM_P25); chm_set_nac_rx(&c, 1); c.xt[1] = 0x90; CHECK(chm_nac_rx(&c) == -1, "NAC with stray bits");

	// ---- the transmit half (S5c). Nothing outside chmode.[ch] reads these bytes yet, so what the
	// encoder sends is unchanged; what these check is that each field round-trips through the record,
	// that an old record and a cleared field read as "the radio's", that a refused value leaves the
	// field at the radio's rather than cut, and that no other byte of the record moves.
	{
		uint8_t before[CH_REC];
		// P25: TX NAC is its own copy (xt[2..3]), distinct from the RX NAC
		c = mk(CHM_P25); c.tg = 10200; chm_set_nac_rx(&c, 0x293); chans_encode(&c, before);
		CHECK(chm_nac_tx(&c) == 0x293, "P25 TX NAC follows the RX NAC while unset: %d", chm_nac_tx(&c));
		CHECK(!chm_nac_tx_has(&c), "P25 TX NAC has no value of its own while unset");
		chm_set_nac_tx(&c, 0x321); d = round_trip(&c, r);
		CHECK(chm_nac_rx(&d) == 0x293 && chm_nac_tx(&d) == 0x321, "P25 TX NAC set: rx %d tx %d", chm_nac_rx(&d), chm_nac_tx(&d));
		CHECK(chm_nac_tx_has(&d), "P25 TX NAC has a value once set");
		CHECK(r[24] == 0x21 && r[25] == 0x83, "P25 TX NAC bytes %02x %02x", r[24], r[25]);
		{ uint8_t after[CH_REC]; memcpy(after, r, CH_REC);
		  CHECK(!memcmp(before + 22, after + 22, 2) && !memcmp(before + 26, after + 26, CH_REC - 26),
			"P25 TX NAC leaves the RX bytes and every later byte alone"); }
		chm_set_nac_tx(&c, -1); d = round_trip(&c, r);
		CHECK(chm_nac_tx(&d) == 0x293 && chm_nac_rx(&d) == 0x293, "P25 clearing the TX NAC leaves it at the RX one");
		CHECK(!chm_nac_tx_has(&d), "P25 cleared TX NAC has no value of its own");
		chm_set_nac_tx(&c, 0x1000); chans_encode(&c, r); chans_decode(r, &d);
		CHECK(chm_nac_tx(&d) == 0x293 && !(r[24] & 0x80), "P25 TX NAC refuses 0x1000, not cut: %d", chm_nac_tx(&d));
		chm_set_nac_tx(&c, 0xFFFF); chans_encode(&c, r); chans_decode(r, &d);
		CHECK(chm_nac_tx(&d) == 0x293, "P25 TX NAC refuses 0xFFFF");
	}
	{
		// NXDN: TX RAN in xt[1], its own copy
		uint8_t before[CH_REC];
		c = mk(CHM_NXDN96); c.tg = 65000; chm_set_ran_rx(&c, 7); chans_encode(&c, before);
		CHECK(chm_ran_tx(&c) == 7, "NXDN TX RAN follows the RX RAN while unset: %d", chm_ran_tx(&c));
		chm_set_ran_tx(&c, 33); d = round_trip(&c, r);
		CHECK(chm_ran_rx(&d) == 7 && chm_ran_tx(&d) == 33, "NXDN TX RAN set: rx %d tx %d", chm_ran_rx(&d), chm_ran_tx(&d));
		CHECK(r[23] == 34, "NXDN TX RAN byte %02x", r[23]);
		{ uint8_t after[CH_REC]; memcpy(after, r, CH_REC);
		  CHECK(!memcmp(before + 22, after + 22, 1) && !memcmp(before + 24, after + 24, CH_REC - 24),
			"NXDN TX RAN leaves the RX byte and every later byte alone"); }
		chm_set_ran_tx(&c, -1); d = round_trip(&c, r);
		CHECK(chm_ran_tx(&d) == 7 && chm_ran_rx(&d) == 7, "NXDN clearing the TX RAN leaves it at the RX one");
		chm_set_ran_tx(&c, 64); chans_encode(&c, r); chans_decode(r, &d);
		CHECK(chm_ran_tx(&d) == 7 && !r[23], "NXDN TX RAN refuses 64, not cut: %d", chm_ran_tx(&d));
		chm_set_ran_tx(&c, 200); chans_encode(&c, r); chans_decode(r, &d);
		CHECK(chm_ran_tx(&d) == 7, "NXDN TX RAN refuses 200");
	}
	{
		// YSF: TX DG-ID (tg, 100 = 00), the WIRES-X room (xb) and the VW flag (xt[1])
		uint8_t before[CH_REC];
		c = mk(CHM_YSF); chm_set_dgid_rx(&c, 42); chans_encode(&c, before);
		CHECK(chm_dgid_tx(&c) == -1, "YSF TX DG-ID the radio's on an old record: %d", chm_dgid_tx(&c));
		CHECK(chm_room(&c) == 0 && chm_ysf_vw(&c) == -1, "YSF room and voice the radio's on an old record");
		chm_set_dgid_tx(&c, 42); d = round_trip(&c, r);
		CHECK(chm_dgid_tx(&d) == 42, "YSF TX DG-ID %d", chm_dgid_tx(&d));
		CHECK(d.tg == 42, "YSF TX DG-ID kept in the talk group field: %u", d.tg);
		chm_set_dgid_tx(&c, 0); d = round_trip(&c, r);
		CHECK(chm_dgid_tx(&d) == 0 && d.tg == 100, "YSF TX DG-ID 00 kept as 100: tg %u", d.tg);
		chm_set_dgid_tx(&c, 99); d = round_trip(&c, r);
		CHECK(chm_dgid_tx(&d) == 99, "YSF TX DG-ID 99");
		chm_set_dgid_tx(&c, -1); d = round_trip(&c, r);
		CHECK(chm_dgid_tx(&d) == -1, "YSF TX DG-ID back to the radio's");
		chm_set_dgid_tx(&c, 100); CHECK(chm_dgid_tx(&c) == -1, "YSF TX DG-ID refuses 100, not cut");
		chm_set_dgid_tx(&c, 1000); CHECK(chm_dgid_tx(&c) == -1, "YSF TX DG-ID refuses 1000");
		// an UNMARKED 1.6 record keeps its talk group as the TX DG-ID (radio.c's ch_dgid: 1-99). A pre-1.7
		// tg 100 is not a 1.7 DG-ID 00: it keeps the old as-heard behaviour.
		for (int tg = 0; tg <= 102; tg++) {
			chan_t raw = mk(CHM_YSF); raw.tg = (uint8_t)tg; uint8_t rawr[CH_REC]; chans_encode(&raw, rawr); chan_t u; chans_decode(rawr, &u);
			int got = chm_dgid_tx(&u), want = tg == 100 ? -1 : (tg >= 1 && tg <= 99 ? tg : -1);
			CHECK(got == want, "unmarked YSF tg %d reads %d, wants %d", tg, got, want);
		}
		{ chan_t m = mk(CHM_YSF); chm_set_dgid_tx(&m, 0); uint8_t mr[CH_REC]; chans_encode(&m, mr); chan_t md; chans_decode(mr, &md);
		  CHECK(chm_dgid_tx(&md) == 0 && md.tg == 100, "a marked 1.7 DG-ID 00 still sends 00: %d", chm_dgid_tx(&md)); }
		c = mk(CHM_DMR); c.tg = 7; chans_encode(&c, r); { chan_t o; chans_decode(r, &o); CHECK(chm_dgid_tx(&o) == -1, "a non-YSF mode never reads a TX DG-ID"); }
		c = mk(CHM_FM); c.tg = 7; chans_encode(&c, r); { chan_t o; chans_decode(r, &o); CHECK(chm_dgid_tx(&o) == -1, "FM never reads a TX DG-ID"); }
		c = mk(CHM_YSF); chm_set_dgid_tx(&c, 42); chm_set_room(&c, 12345); d = round_trip(&c, r);
		CHECK(chm_room(&d) == 12345, "YSF room %u", chm_room(&d));
		CHECK(r[35] == (12345 & 255) && r[36] == ((12345 >> 8) & 255) && r[37] == ((12345 >> 16) & 255), "YSF room bytes");
		chm_set_room(&c, 100000); CHECK(chm_room(&c) == 0, "YSF room refuses 100000, not cut");
		chm_ysf_vw_set(&c, 1); d = round_trip(&c, r);
		CHECK(chm_ysf_vw(&d) == 1, "YSF VW flag %d", chm_ysf_vw(&d));
		CHECK(r[23] == 2, "YSF VW byte %02x", r[23]);
		chm_ysf_vw_set(&c, 0); d = round_trip(&c, r);
		CHECK(chm_ysf_vw(&d) == 0, "YSF DN");
		chm_ysf_vw_set(&c, -1); d = round_trip(&c, r);
		CHECK(chm_ysf_vw(&d) == -1, "YSF voice back to the radio's");
		chm_ysf_vw_set(&c, 2); CHECK(chm_ysf_vw(&c) == -1, "YSF voice refuses 2, not cut");
		chm_ysf_vw_set(&c, 9); CHECK(chm_ysf_vw(&c) == -1, "YSF voice refuses 9");
		// the three YSF fields together, and the record otherwise the same
		c = mk(CHM_YSF); chm_set_dgid_tx(&c, 7); chm_set_room(&c, 654321 % 100000); chm_ysf_vw_set(&c, 1);
		chm_set_dgid_rx(&c, 8); chans_encode(&c, before);
		d = round_trip(&c, r);
		CHECK(chm_dgid_tx(&d) == 7 && chm_room(&d) == 654321 % 100000 && chm_ysf_vw(&d) == 1 && chm_dgid_rx(&d) == 8,
		      "YSF all four fields together");
		{ uint8_t after[CH_REC]; memcpy(after, r, CH_REC);
		  CHECK(!memcmp(before + 26, after + 26, CH_REC - 26), "YSF fields leave every later byte alone"); }
	}
	{
		// dPMR, M17, DMR and FM have no TX-only field of their own in this slice
		c = mk(CHM_DPMR); c.tg = 1234567; chm_set_own_id(&c, 1234567);
		CHECK(chm_nac_tx(&c) == -1 && chm_ran_tx(&c) == -1 && chm_dgid_tx(&c) == -1 && chm_room(&c) == 0 && chm_ysf_vw(&c) == -1,
		      "dPMR has none of the TX fields");
		c = mk(CHM_M17); chm_set_can(&c, 3);
		CHECK(chm_nac_tx(&c) == -1 && chm_ran_tx(&c) == -1 && chm_dgid_tx(&c) == -1, "M17 has none of the TX fields");
		c = mk(CHM_DMR); chm_set_own_id(&c, 310);
		CHECK(chm_nac_tx(&c) == -1 && chm_ran_tx(&c) == -1 && chm_dgid_tx(&c) == -1, "DMR has none of the TX fields");
		c = mk(CHM_FM); c.rx_tone = 885;
		CHECK(chm_nac_tx(&c) == -1 && chm_ran_tx(&c) == -1 && chm_dgid_tx(&c) == -1, "FM has none of the TX fields");
	}
	{
		// an old record: the new fields read as the radio's, and the record is untouched
		c = mk(CHM_P25); c.tg = 10200; chm_set_nac_rx(&c, 0x293); chans_encode(&c, r);
		r[24] = 0xAA; r[25] = 0xAA;				// a foreign byte in the TX NAC place
		chan_t o; chans_decode(r, &o);
		CHECK(chm_nac_tx(&o) == 0x293, "a byte that is no NAC reads as the RX one, not a number: %d", chm_nac_tx(&o));
		CHECK(chm_nac_rx(&o) == 0x293, "old record RX NAC still read");
		c = mk(CHM_YSF); chans_encode(&c, r); chan_t y; chans_decode(r, &y);
		CHECK(chm_dgid_tx(&y) == -1 && chm_room(&y) == 0 && chm_ysf_vw(&y) == -1, "unmarked YSF record: all the radio's");
		// a mode change clears the TX fields too, and one mode's bytes never read as another's
		c = mk(CHM_P25); chm_set_nac_tx(&c, 0x321); c.digital = CHM_NXDN;
		CHECK(chm_nac_tx(&c) == -1 && chm_ran_tx(&c) == -1, "P25 TX NAC does not leak to NXDN");
		chm_set_ran_tx(&c, 5);
		CHECK(chm_ran_tx(&c) == 5 && chm_nac_tx(&c) == -1, "NXDN RAN set after the change");
		c = mk(CHM_YSF); chm_set_dgid_tx(&c, 9); chm_ysf_vw_set(&c, 1); chm_set_room(&c, 777); c.digital = CHM_M17;
		CHECK(chm_dgid_tx(&c) == -1 && chm_ysf_vw(&c) == -1 && chm_room(&c) == 0, "YSF TX fields do not leak to M17");
	}

	printf(fails ? "chfields: %d FAILED\n" : "chfields: all passed\n", fails);
	return fails != 0;
}
