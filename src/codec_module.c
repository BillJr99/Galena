// SPDX-License-Identifier: GPL-3.0-or-later
// Galena DM-32: the codec module's start-up check. The published build has no voice code of its own; a module the
// user loaded into the slot provides it. Any failure leaves the radio exactly as it is with no module.
#include "codec_module.h"
#include "digivoice.h"
#include "ui.h"
#include "mini.h"

int keys_scan(void) __attribute__((weak));		// the key held now; a host test need not provide it

#ifdef VOICE_AMBE
int voice_ready = 1;			// a build with the voice folder always has its codec
#else
int voice_ready;
#endif

static const uint32_t *entries;		// the entry table, once the module is in the window
static uint32_t window;			// where the module runs
static char mod_name[25];
static const char *status = "none";
static uint32_t mark_a __attribute__((section(".noinit"))), mark_b __attribute__((section(".noinit")));
#define MARK_A 0x434F4445u		// "CODE"
#define MARK_B 0xBCB0BBBAu		// ~MARK_A

void *codec_module_entry(int i)
{
	if (!entries || i < 0 || i >= CODEC_ENTRIES) return 0;
	return (void *)(uintptr_t)(window + entries[i]);
}

const char *codec_module_name(void) { return mod_name; }
const char *codec_module_status(void) { return status; }

int codec_slot_contains(uint32_t addr, uint32_t len)
{
	return addr >= CODEC_SLOT_ADDR && addr <= CODEC_SLOT_END && len <= CODEC_SLOT_END - addr;
}

// IEEE CRC-32 (poly 0xEDB88320, as the flasher uses) over the stored bytes, the crc32 and sha256 fields read as zero
static uint32_t module_crc(const uint8_t *p, uint32_t n)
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

// A candidate module image: the header, the bounds, the entry table and the CRC. No copy, no call. The host tests
// drive this with a made-up module; codec_module_load drives it with the slot.
int codec_module_check_buf(const uint8_t *img, uint32_t buf_size)
{
	if (!img || buf_size < sizeof(codec_header_t)) return 0;
	const codec_header_t *h = (const codec_header_t *)img;
	if (h->magic != CODEC_MAGIC || h->version != CODEC_VERSION || h->target != CODEC_TARGET) return 0;
	if (h->load_addr != CODEC_WINDOW_ADDR || h->slot_addr != CODEC_SLOT_ADDR) return 0;
	if (h->length < sizeof *h || h->length > buf_size || h->length > CODEC_SLOT_SIZE || h->length > CODEC_WINDOW_SIZE) return 0;
	if (h->mem_size < h->length || h->mem_size > CODEC_WINDOW_SIZE) return 0;
	if (h->entry_count != CODEC_ENTRIES) return 0;
	if (h->entry_table < sizeof *h || h->entry_table + (uint32_t)h->entry_count * 4 > h->length) return 0;
	if (module_crc(img, h->length) != h->crc32) return 0;
	for (int i = 0; i < CODEC_ENTRIES; i++) {
		uint32_t off;
		memcpy(&off, img + h->entry_table + i * 4, 4);
		if (off == 0 || off >= h->length) return 0;
	}
	return 1;
}

static void clear(void)
{
	entries = 0;
	window = 0;
	voice_ready = 0;
}

void codec_module_remove(void)
{
	clear();
	status = "removed";
}

int codec_module_load(void)
{
	clear();
	mod_name[0] = 0;
	if (keys_scan() == K_SK2) { status = "skipped"; return 0; }	// held at power on: no module this start
	if (mark_a == MARK_A && mark_b == MARK_B) { status = "did not start"; return 0; }	// it crashed last time
	const uint8_t *slot = (const uint8_t *)(uintptr_t)CODEC_SLOT_ADDR;
	if (!codec_module_check_buf(slot, CODEC_SLOT_SIZE)) { status = "bad module"; return 0; }
	const codec_header_t *h = (const codec_header_t *)slot;
	memcpy((void *)(uintptr_t)CODEC_WINDOW_ADDR, slot, h->length);
	memset((void *)(uintptr_t)(CODEC_WINDOW_ADDR + h->length), 0, h->mem_size - h->length);
	const uint32_t *tab = (const uint32_t *)(uintptr_t)(CODEC_WINDOW_ADDR + h->entry_table);
	entries = tab;
	window = CODEC_WINDOW_ADDR;
	memcpy(mod_name, h->name, sizeof mod_name - 1);
	mod_name[sizeof mod_name - 1] = 0;
	// the module's own calls run under the crash mark: a hang or a fault here is not a dead radio
	mark_a = MARK_A; mark_b = MARK_B;
	int (*start_fn)(void) = (int (*)(void))(uintptr_t)(window + tab[CODEC_E_START]);
	int (*test_fn)(void) = (int (*)(void))(uintptr_t)(window + tab[CODEC_E_SELFTEST]);
	int ok = start_fn() == 0 && test_fn() == 0;
	mark_a = 0; mark_b = 0;
	if (!ok) { clear(); status = "did not start"; return 0; }
	voice_ready = 1;
	status = "loaded";
	return 1;
}
