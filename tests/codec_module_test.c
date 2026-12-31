// SPDX-License-Identifier: GPL-3.0-or-later
// Galena DM-32: the codec module's refusals, with a made-up test module. No real codec, source or binary is read.
// The checks are the ones codec_module_load runs on the slot: bad magic, wrong version, wrong size, bad CRC and an
// entry table outside the module. The last test walks the whole slot and checks the loader's write guard.
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "codec_module.h"

int keys_scan(void) { return 0; }		// codec_module.c's only outside call

static int fails;
static void check(const char *what, int got, int want)
{
	if (got == want) printf("ok   %s\n", what);
	else { printf("FAIL %s: got %d want %d\n", what, got, want); fails++; }
}

// IEEE CRC-32 (poly 0xEDB88320) over the stored bytes, the crc32 and sha256 fields read as zero
static uint32_t crc32_zero(const uint8_t *p, uint32_t n)
{
	uint32_t c = 0xFFFFFFFFu;
	for (uint32_t i = 0; i < n; i++) {
		uint8_t b = p[i];
		if ((i >= 32 && i < 36) || (i >= 40 && i < 72)) b = 0;
		c ^= b;
		for (int k = 0; k < 8; k++) c = c >> 1 ^ (0xEDB88320u & (0u - (c & 1u)));
	}
	return ~c;
}

#define MODLEN 136
static void build_module(uint8_t *b, uint32_t magic, uint16_t version, uint32_t length, int bad_entry)
{
	memset(b, 0, MODLEN);
	codec_header_t *h = (codec_header_t *)b;
	h->magic = magic; h->version = version; h->flags = 1; h->target = CODEC_TARGET;
	h->load_addr = CODEC_WINDOW_ADDR; h->slot_addr = CODEC_SLOT_ADDR;
	h->length = length; h->entry_table = sizeof *h; h->entry_count = CODEC_ENTRIES;
	h->mem_size = length;
	memcpy(h->name, "made-up test module", 20);
	for (int i = 0; i < CODEC_ENTRIES; i++) { uint32_t off = sizeof *h + i * 4; memcpy(b + h->entry_table + i * 4, &off, 4); }
	if (bad_entry) memset(b + h->entry_table, 0xFF, 4);	// the first entry is outside the module
	h->crc32 = crc32_zero(b, length < MODLEN ? length : MODLEN);
}

int main(void)
{
	uint8_t mod[MODLEN];
	build_module(mod, CODEC_MAGIC, CODEC_VERSION, MODLEN, 0);
	check("a made-up module is accepted", codec_module_check_buf(mod, sizeof mod), 1);
	check("a short buffer is refused", codec_module_check_buf(mod, sizeof(codec_header_t) - 1), 0);
	build_module(mod, 0x12345678u, CODEC_VERSION, MODLEN, 0);
	check("bad magic is refused", codec_module_check_buf(mod, sizeof mod), 0);
	build_module(mod, CODEC_MAGIC, CODEC_VERSION + 1, MODLEN, 0);
	check("wrong version is refused", codec_module_check_buf(mod, sizeof mod), 0);
	build_module(mod, CODEC_MAGIC, CODEC_VERSION, MODLEN + 1, 0);
	check("wrong size is refused", codec_module_check_buf(mod, sizeof mod), 0);
	build_module(mod, CODEC_MAGIC, CODEC_VERSION, MODLEN, 0);
	mod[100] ^= 0x5A;
	check("bad CRC is refused", codec_module_check_buf(mod, sizeof mod), 0);
	build_module(mod, CODEC_MAGIC, CODEC_VERSION, MODLEN, 1);
	check("an entry outside the module is refused", codec_module_check_buf(mod, sizeof mod), 0);
	build_module(mod, CODEC_MAGIC, CODEC_VERSION, sizeof(codec_header_t) - 1, 0);
	check("a header that says less than itself is refused", codec_module_check_buf(mod, sizeof mod), 0);

	// the loader's write guard: every address of the slot is inside it, nothing outside is
	int outside = 0;
	for (uint32_t a = CODEC_SLOT_ADDR; a < CODEC_SLOT_END; a += 4096)
		if (!codec_slot_contains(a, 1)) outside++;
	check("no slot address is outside the slot", outside, 0);
	check("the last slot byte is inside", codec_slot_contains(CODEC_SLOT_END - 1, 1), 1);
	check("the whole slot is one write", codec_slot_contains(CODEC_SLOT_ADDR, CODEC_SLOT_SIZE), 1);
	check("the address past the slot is refused", codec_slot_contains(CODEC_SLOT_END, 1), 0);
	check("an address before the slot is refused", codec_slot_contains(CODEC_SLOT_ADDR - 1, 1), 0);
	check("a write crossing the end is refused", codec_slot_contains(CODEC_SLOT_END - 100, 200), 0);

	printf("%d checks, %d failed\n", 14, fails);
	return fails != 0;
}
