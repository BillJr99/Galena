// SPDX-License-Identifier: GPL-3.0-or-later
// Galena DM-32: the codec module's refusals, with a made-up test module. No real codec, source or binary is read.
// The checks are the ones codec_module_load runs on the slot: bad magic, wrong version, flags, wrong size, bad CRC,
// the entry table bounds and alignment, and offsets inside the header, even, or outside. The last tests walk the
// whole slot and check the loader's write guard.
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "codec_module.h"
#include "tetra/speech/gtv1.h"

int keys_scan(void) { return 0; }		// codec_module.c's only outside call
int wd_active(void) { return 0; }		// the host test never runs the module's own calls
void wd_arm_tmp(void) {}
void wd_stop(void) {}

static int fails, checks;
static void check(const char *what, int got, int want)
{
	checks++;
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
// off_mode: 0 good (odd, past the header), 1 even, 2 inside the header, 3 at the end
static void build_module(uint8_t *b, uint32_t magic, uint16_t version, uint32_t length, uint16_t flags, uint16_t reserved, uint32_t entry_table, int off_mode)
{
	memset(b, 0, MODLEN);
	codec_header_t *h = (codec_header_t *)b;
	h->magic = magic; h->version = version; h->flags = flags; h->reserved = reserved; h->target = CODEC_TARGET;
	h->load_addr = CODEC_WINDOW_ADDR; h->slot_addr = CODEC_SLOT_ADDR;
	h->length = length; h->entry_table = entry_table; h->entry_count = CODEC_ENTRIES;
	h->mem_size = length;
	memcpy(h->name, "made-up test module", 20);
	if (entry_table <= MODLEN - CODEC_ENTRIES * 4) for (int i = 0; i < CODEC_ENTRIES; i++) {
		uint32_t off;
		switch (off_mode) {
		case 1: off = sizeof *h + i * 4; break;
		case 2: off = 4 + i; break;
		case 3: off = length; break;
		default: off = (sizeof *h + i * 4) | 1; break;
		}
		memcpy(b + entry_table + i * 4, &off, 4);
	}
	h->crc32 = crc32_zero(b, length < MODLEN ? length : MODLEN);
}

int main(void)
{
	uint8_t mod[MODLEN];
	build_module(mod, CODEC_MAGIC, CODEC_VERSION, MODLEN, 1, 0, sizeof(codec_header_t), 0);
	check("a made-up module is accepted", codec_module_check_buf(mod, sizeof mod), 1);
	check("a short buffer is refused", codec_module_check_buf(mod, sizeof(codec_header_t) - 1), 0);
	build_module(mod, 0x12345678u, CODEC_VERSION, MODLEN, 1, 0, sizeof(codec_header_t), 0);
	check("bad magic is refused", codec_module_check_buf(mod, sizeof mod), 0);
	build_module(mod, CODEC_MAGIC, CODEC_VERSION + 1, MODLEN, 1, 0, sizeof(codec_header_t), 0);
	check("wrong version is refused", codec_module_check_buf(mod, sizeof mod), 0);
	build_module(mod, CODEC_MAGIC, CODEC_VERSION, MODLEN, 0, 0, sizeof(codec_header_t), 0);
	check("flags bit 0 clear is refused", codec_module_check_buf(mod, sizeof mod), 0);
	build_module(mod, CODEC_MAGIC, CODEC_VERSION, MODLEN, 1, 7, sizeof(codec_header_t), 0);
	check("a reserved byte is refused", codec_module_check_buf(mod, sizeof mod), 0);
	build_module(mod, CODEC_MAGIC, CODEC_VERSION, MODLEN + 1, 1, 0, sizeof(codec_header_t), 0);
	check("wrong size is refused", codec_module_check_buf(mod, sizeof mod), 0);
	build_module(mod, CODEC_MAGIC, CODEC_VERSION, MODLEN, 1, 0, sizeof(codec_header_t), 0);
	mod[100] ^= 0x5A;
	check("bad CRC is refused", codec_module_check_buf(mod, sizeof mod), 0);
	build_module(mod, CODEC_MAGIC, CODEC_VERSION, MODLEN, 1, 0, sizeof(codec_header_t), 3);
	check("an entry at the end is refused", codec_module_check_buf(mod, sizeof mod), 0);
	build_module(mod, CODEC_MAGIC, CODEC_VERSION, MODLEN, 1, 0, sizeof(codec_header_t), 1);
	check("an even entry offset is refused", codec_module_check_buf(mod, sizeof mod), 0);
	build_module(mod, CODEC_MAGIC, CODEC_VERSION, MODLEN, 1, 0, sizeof(codec_header_t), 2);
	check("an entry inside the header is refused", codec_module_check_buf(mod, sizeof mod), 0);
	build_module(mod, CODEC_MAGIC, CODEC_VERSION, MODLEN, 1, 0, sizeof(codec_header_t) + 2, 0);
	check("an unaligned entry table is refused", codec_module_check_buf(mod, sizeof mod), 0);
	build_module(mod, CODEC_MAGIC, CODEC_VERSION, MODLEN, 1, 0, 0xFFFFFFE0u, 0);
	check("a wrapped entry table end is refused", codec_module_check_buf(mod, sizeof mod), 0);
	build_module(mod, CODEC_MAGIC, CODEC_VERSION, sizeof(codec_header_t) - 1, 1, 0, sizeof(codec_header_t), 0);
	check("a header that says less than itself is refused", codec_module_check_buf(mod, sizeof mod), 0);

	// the loader's write guard: every usable sector is inside it, nothing outside is; the last
	// three sectors are not the codec's and must keep every byte.
	int outside = 0;
	for (uint32_t a = CODEC_SLOT_ADDR; a < CODEC_SLOT_LIMIT; a += 4096)
		if (!codec_slot_contains(a, 1)) outside++;
	check("no usable slot address is outside the slot", outside, 0);
	check("the last usable byte is inside", codec_slot_contains(CODEC_SLOT_LIMIT - 1, 1), 1);
	check("the whole usable region is one write", codec_slot_contains(CODEC_SLOT_ADDR, CODEC_SLOT_BYTES), 1);
	check("the first reserved byte is refused", codec_slot_contains(CODEC_SLOT_LIMIT, 1), 0);
	check("an address past the slot is refused", codec_slot_contains(CODEC_SLOT_END, 1), 0);
	check("the old last slot byte is now reserved and refused", codec_slot_contains(CODEC_SLOT_END - 1, 1), 0);
	check("an address before the slot is refused", codec_slot_contains(CODEC_SLOT_ADDR - 1, 1), 0);
	check("a write crossing into the reserved sectors is refused", codec_slot_contains(CODEC_SLOT_LIMIT - 100, 200), 0);
	outside = 0;
	for (uint32_t a = CODEC_SLOT_LIMIT; a < CODEC_SLOT_END; a++)
		if (codec_slot_contains(a, 1)) outside++;
	check("every byte of the last 3 sectors is outside the codec writes", outside, 0);

	// the start-up voice-table word: a wrong magic (an older codec or stock bytes) means none, only
	// a GTV1 header that then fails its own fields is invalid.
	static const struct { int r; const char *word; } words[] = {
		{ GTV1_OK, "present" }, { GTV1_MAGIC, "none" }, { GTV1_ERASED, "none" },
		{ GTV1_VERSION, "invalid" }, { GTV1_TARGET, "invalid" },
		{ GTV1_LENGTH, "invalid" }, { GTV1_CRC, "invalid" },
	};
	for (unsigned i = 0; i < sizeof words / sizeof *words; i++)
		if (strcmp(codec_voice_word(words[i].r), words[i].word)) {
			printf("FAIL voice word for %d: got %s want %s\n", words[i].r, codec_voice_word(words[i].r), words[i].word);
			fails++;
		} else checks++;

	printf("%d checks, %d failed\n", checks, fails);
	return fails != 0;
}
