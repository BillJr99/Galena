// SPDX-License-Identifier: GPL-3.0-or-later
// MDC names in the ID database header extension, not in the sorted DMR records and not in the
// settings block: offset 16 of the WXID header sector holds "MDC1", a u8 count (1..4), then that many
// sorted little-endian u16 units each with 7 zero-padded printable ASCII label bytes. Unit 0 is invalid.
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "../src/iddb.h"
#include "../src/flash.h"

static uint8_t hdr[4096], rec0[4096], rec1[4096];
static unsigned long flash_reads;

int flash_read(uint32_t a, void *b, uint32_t n)
{
	flash_reads++;
	if (n > sizeof hdr) return 0;
	if (a == FLASH_IDDB) memcpy(b, hdr, n);
	else if (a >= FLASH_IDDB + 4096u && a - (FLASH_IDDB + 4096u) <= sizeof rec0 - n) memcpy(b, rec0 + (a - (FLASH_IDDB + 4096u)), n);
	else if (a == FLASH_IDDB + 8192u) memcpy(b, rec1, n);
	else return 0;
	return 1;
}
int flash_save(uint32_t a, const void *b, uint32_t n) { (void)a; (void)b; (void)n; return 1; }

static int fails = 0;
#define CHECK(c, m) do { if (!(c)) { printf("FAIL %s\n", m); fails++; } else printf("ok   %s\n", m); } while (0)

#define MDC_OFF 16
#define MDC_MAGIC "MDC1"

static void wipe_all(void)
{
	memset(hdr, 0xFF, sizeof hdr);
	memset(rec0, 0xFF, sizeof rec0);
	memset(rec1, 0xFF, sizeof rec1);
	iddb_reset();
}

// A WXID header with nrec DMR records to follow; the MDC extension is added separately.
static void wxid_header(uint32_t nrec)
{
	memcpy(hdr, "WXID", 4);
	hdr[4] = (uint8_t)nrec; hdr[5] = (uint8_t)(nrec >> 8); hdr[6] = (uint8_t)(nrec >> 16); hdr[7] = (uint8_t)(nrec >> 24);
	hdr[8] = 24;
	memset(hdr + 9, 0, 7);
}

// One 24-byte DMR record: u24 LE id, 7-byte callsign, 14-byte name, all zero padded.
static void dmr_rec(uint8_t *dst, uint32_t id, const char *call, const char *name)
{
	memset(dst, 0, 24);
	dst[0] = (uint8_t)id; dst[1] = (uint8_t)(id >> 8); dst[2] = (uint8_t)(id >> 16);
	strncpy((char *)dst + 3, call, 7);
	strncpy((char *)dst + 10, name, 14);
}

// The MDC extension: magic, u8 count, then sorted u16 LE units each with a 7-byte label.
static void mdc_ext(uint8_t count, const uint16_t *units, const char labels[][7])
{
	memcpy(hdr + MDC_OFF, MDC_MAGIC, 4);
	hdr[MDC_OFF + 4] = count;
	for (uint8_t i = 0; i < count && i < 4; i++) {
		hdr[MDC_OFF + 5 + 9 * i] = (uint8_t)units[i];
		hdr[MDC_OFF + 6 + 9 * i] = (uint8_t)(units[i] >> 8);
		memcpy(hdr + MDC_OFF + 7 + 9 * i, labels[i], 7);
	}
}

static int label_is(const char *got, const char *want)
{
	return strncmp(got, want, 8) == 0;
}

int main(void)
{
	char label[8], call[8], name[16];

	// 1. Full DMR collisions: the same numeric value lives in both namespaces and each lookup stays home.
	wipe_all();
	wxid_header(2);
	dmr_rec(rec0, 0x1234, "DMRONE", "Dee Em Are");
	dmr_rec(rec0 + 24, 0x98967F, "DMRHI", "High Band");
	{
		static const uint16_t units[1] = { 0x1234 };
		static const char labels[1][7] = { { 'M', 'D', 'C', '1', 0, 0, 0 } };
		mdc_ext(1, units, labels);
	}
	CHECK(iddb_find(0x1234, call, name) && !memcmp(call, "DMRONE", 7), "DMR id 0x1234 still resolves to its own contact");
	memset(label, 0xAA, sizeof label);
	CHECK(iddb_mdc_find(0x1234, label) == 1 && label_is(label, "MDC1"), "MDC unit 0x1234 resolves to its own label");
	CHECK(iddb_mdc_find(0x98967F & 0xFFFF, label) == 0, "a DMR-only value has no MDC label");

	// 2. Unknown unit: well-formed table, absent unit.
	wipe_all();
	wxid_header(0);
	{
		static const uint16_t units[1] = { 0x1111 };
		static const char labels[1][7] = { { 'H', 'O', 'M', 'E', 0, 0, 0 } };
		mdc_ext(1, units, labels);
	}
	CHECK(iddb_mdc_find(0x5678, label) == 0, "unknown unit finds nothing");
	CHECK(iddb_mdc_find(0x1111, label) == 1 && label_is(label, "HOME"), "listed unit still resolves");

	// 3. Old erased header: all 0xFF, nothing is listed anywhere. Uses an id never looked up
	// before: iddb_find's last-answer cache survives iddb_reset by design, so a reused id would answer stale.
	wipe_all();
	CHECK(iddb_mdc_find(0x1111, label) == 0, "erased header lists no MDC names");
	CHECK(iddb_find(0x555555, call, name) == 0, "erased header lists no DMR contacts");

	// 4. Legacy WXID header without the extension: DMR works, MDC does not exist.
	wipe_all();
	wxid_header(1);
	dmr_rec(rec0, 0x1234, "DMRONE", "Dee Em Are");
	CHECK(iddb_find(0x1234, call, name) == 1, "legacy header still serves DMR");
	CHECK(iddb_mdc_find(0x1234, label) == 0, "legacy header has no MDC extension");

	// 5. Duplicates make the mapping ambiguous.
	wipe_all();
	wxid_header(0);
	{
		static const uint16_t units[2] = { 0x2222, 0x2222 };
		static const char labels[2][7] = { { 'T', 'W', 'I', 'N', 0, 0, 0 }, { 'T', 'W', 'I', 'N', 0, 0, 0 } };
		mdc_ext(2, units, labels);
	}
	CHECK(!iddb_mdc_find(0x2222, label), "duplicate unit rejected");
	wipe_all();
	wxid_header(0);
	{
		static const uint16_t units[2] = { 0x2222, 0x2222 };
		static const char labels[2][7] = { { 'F', 'I', 'R', 'S', 'T', 0, 0 }, { 'S', 'E', 'C', 'N', 'D', 0, 0 } };
		mdc_ext(2, units, labels);
	}
	CHECK(!iddb_mdc_find(0x2222, label), "duplicate unit rejected");

	// 6. Malformed labels must fall back to the numeric ID.
	wipe_all();
	wxid_header(0);
	{
		static const uint16_t units[1] = { 0x3333 };
		static const char labels[1][7] = { { 'A', 'B', (char)0xFF, (char)0xFE, 0x01, 'X', 0x7F } };
		mdc_ext(1, units, labels);
	}
	CHECK(!iddb_mdc_find(0x3333, label), "malformed label rejected");

	// 7. Zero unit is invalid even when the table lists it.
	wipe_all();
	wxid_header(0);
	{
		static const uint16_t units[1] = { 0 };
		static const char labels[1][7] = { { 'Z', 'E', 'R', 'O', 0, 0, 0 } };
		mdc_ext(1, units, labels);
	}
	CHECK(iddb_mdc_find(0, label) == 0, "unit 0 is invalid");

	// 8. Bad count: 0 and 5 both invalidate the extension, DMR untouched.
	wipe_all();
	wxid_header(1);
	dmr_rec(rec0, 0x1234, "DMRONE", "Dee Em Are");
	{
		static const uint16_t units[1] = { 0x4444 };
		static const char labels[1][7] = { { 'N', 'O', 'N', 'E', 0, 0, 0 } };
		mdc_ext(0, units, labels);
	}
	CHECK(iddb_mdc_find(0x4444, label) == 0, "count 0 lists nothing");
	{
		static const uint16_t units[5] = { 0x4440, 0x4441, 0x4442, 0x4443, 0x4444 };
		static const char labels[5][7] = { { 'A', 0, 0, 0, 0, 0, 0 }, { 'B', 0, 0, 0, 0, 0, 0 }, { 'C', 0, 0, 0, 0, 0, 0 }, { 'D', 0, 0, 0, 0, 0, 0 }, { 'E', 0, 0, 0, 0, 0, 0 } };
		mdc_ext(5, units, labels);
	}
	CHECK(iddb_mdc_find(0x4444, label) == 0, "count 5 lists nothing");
	CHECK(iddb_find(0x1234, call, name) == 1, "DMR works beside a bad MDC count");

	// 9. Reset: rewrite the header, reset, and the new contents govern.
	wipe_all();
	wxid_header(0);
	{
		static const uint16_t units[1] = { 0x4444 };
		static const char labels[1][7] = { { 'B', 'E', 'F', 'O', 'R', 'E', 0 } };
		mdc_ext(1, units, labels);
	}
	CHECK(iddb_mdc_find(0x4444, label) == 1 && label_is(label, "BEFORE"), "listed before reset");
	wipe_all();
	wxid_header(0);
	{
		static const uint16_t units[1] = { 0x4444 };
		static const char labels[1][7] = { { 'A', 'F', 'T', 'E', 'R', 0, 0 } };
		mdc_ext(1, units, labels);
	}
	CHECK(iddb_mdc_find(0x4444, label) == 1 && label_is(label, "AFTER"), "reset re-reads the rewritten header");

	uint16_t ids[] = {1, 2, 3, 0xffff};
	const char names[][7] = {"AA", "BB", "CC", "SEVEN77"};
	mdc_ext(4, ids, names);
	CHECK(iddb_mdc_find(0xffff, label) && label_is(label, "SEVEN77"), "fourth unit and full label");
	hdr[23] = 0;
	CHECK(!iddb_mdc_find(0xffff, label), "reject embedded NUL");
	mdc_ext(4, ids, names);
	hdr[48] = 1; hdr[49] = 0;
	CHECK(!iddb_mdc_find(1, label), "reject unsorted tail");
	mdc_ext(4, ids, names);
	memset(hdr+23, 32, 7);
	CHECK(!iddb_mdc_find(1, label), "space-only label rejected");
	mdc_ext(4, ids, names);
	hdr[0] = 0;
	CHECK(!iddb_mdc_find(1, label), "MDC requires WXID");

	// 10. Cached names: a hit and a miss are read once, and iddb_reset invalidates both.
	wipe_all();
	wxid_header(0);
	{
		static const uint16_t units[1] = { 0x1111 };
		static const char labels[1][7] = { { 'H', 'O', 'M', 'E', 0, 0, 0 } };
		mdc_ext(1, units, labels);
	}
	unsigned long before = flash_reads;
	CHECK(iddb_mdc_name(0x1111, label) == 1 && label_is(label, "HOME"), "name hit fills the label");
	CHECK(flash_reads - before == 1, "first name hit reads the header once");
	before = flash_reads;
	CHECK(iddb_mdc_name(0x1111, label) == 1 && label_is(label, "HOME"), "same unit answers again");
	CHECK(flash_reads == before, "cached name hit reads no flash");
	before = flash_reads;
	CHECK(iddb_mdc_name(0x5678, label) == 0, "unknown unit is a miss");
	CHECK(flash_reads - before == 1, "first miss reads the header once");
	before = flash_reads;
	CHECK(iddb_mdc_name(0x5678, label) == 0, "same unknown unit misses again");
	CHECK(flash_reads == before, "cached miss reads no flash");
	iddb_reset();
	before = flash_reads;
	CHECK(iddb_mdc_name(0x1111, label) == 1 && label_is(label, "HOME"), "reset re-reads a cached hit");
	CHECK(flash_reads > before, "reset invalidates the hit cache");
	iddb_reset();
	before = flash_reads;
	CHECK(iddb_mdc_name(0x5678, label) == 0, "reset re-reads a cached miss");
	CHECK(flash_reads > before, "reset invalidates the miss cache");
	// A new upload can add, rename or remove the same unit.
	const uint16_t same[] = {0x5678};
	const char first[][7] = {"LOCAL"}, second[][7] = {"NEW"};
	mdc_ext(1, same, first);
	iddb_reset();
	CHECK(iddb_mdc_name(0x5678, label) && label_is(label, "LOCAL"), "upload replaces cached miss");
	mdc_ext(1, same, second);
	iddb_reset();
	CHECK(iddb_mdc_name(0x5678, label) && label_is(label, "NEW"), "upload replaces cached hit");
	wipe_all();
	CHECK(!iddb_mdc_name(0x5678, label), "removal forgets name");
	// DMR lookups must observe the new database even for the same numeric ID.
	wxid_header(1);
	dmr_rec(rec0, 73, "FIRST", "One");
	CHECK(iddb_find(73, call, name) && !strcmp(call, "FIRST"), "initial DMR contact");
	dmr_rec(rec0, 73, "SECOND", "Two");
	iddb_reset();
	CHECK(iddb_find(73, call, name) && !strcmp(call, "SECOND") && !strcmp(name, "Two"), "DMR update replaces cached name");
	wipe_all();
	CHECK(!iddb_find(73, call, name), "DMR erase clears cached hit");
	CHECK(!iddb_find(74, call, name), "uncached DMR miss");
	wxid_header(1);
	dmr_rec(rec0, 74, "NEW", "Added");
	iddb_reset();
	CHECK(iddb_find(74, call, name) && !strcmp(call, "NEW"), "DMR upload replaces cached miss");
	return fails != 0;
}
