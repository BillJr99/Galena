// SPDX-License-Identifier: GPL-3.0-or-later
// Galena DM-32: the codec module's start-up check. The published build has no voice code of its own; a module the
// user loaded into the slot provides it. Any failure leaves the radio exactly as it is with no module.
#include "codec_module.h"
#include "digivoice.h"
#include "ui.h"
#include "mini.h"
#include "tetra/speech/gtv1.h"

extern int keys_scan(void) __attribute__((weak));	// the key held now; a host test need not provide it
extern int wd_active(void) __attribute__((weak));	// the watchdog, armed around the module's own calls
extern void wd_arm_tmp(void) __attribute__((weak));
extern void wd_stop(void) __attribute__((weak));

#ifdef VOICE_AMBE
int voice_ready = 1;			// a build with the voice folder always has its codec
#else
int voice_ready;
#endif

static const uint32_t *entries;		// the entry table, once the module is in the window
static uint32_t window;			// where the module runs
static char mod_name[25];
static const char *status = "none";
static uint32_t mark_magic __attribute__((section(".noinit"))), mark_crc __attribute__((section(".noinit")));
#define MARK_MAGIC 0x434F4445u		// "CODE": the module with this crc32 crashed in its own call

// The optional voice container is read only, once at start; no table is used yet.
static const char *voice_status;

void *codec_module_entry(int i)
{
	if (!entries || i < 0 || i >= CODEC_ENTRIES) return 0;
	return (void *)(uintptr_t)(window + entries[i]);
}

const char *codec_module_name(void) { return mod_name; }
const char *codec_module_status(void) { return status; }
const char *codec_voice_status(void)
{
	return voice_status ? voice_status : "none";
}

// Wrong magic (an older codec or stock bytes) or an erased sector means there are no voice tables.
// Only a GTV1 header that then fails version, target, length or CRC counts as invalid.
const char *codec_voice_word(int check)
{
	switch (check) {
	case GTV1_OK: return "present";
	case GTV1_MAGIC:
	case GTV1_ERASED: return "none";
	default: return "invalid";
	}
}

int codec_slot_contains(uint32_t addr, uint32_t len)
{
	return addr >= CODEC_SLOT_ADDR && addr <= CODEC_SLOT_LIMIT && len <= CODEC_SLOT_LIMIT - addr;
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
	if (!(h->flags & 1) || h->reserved != 0) return 0;	// the page: bit 0 set, reserved zero
	if (h->load_addr != CODEC_WINDOW_ADDR || h->slot_addr != CODEC_SLOT_ADDR) return 0;
	if (h->length < sizeof *h || h->length > buf_size || h->length > CODEC_SLOT_BYTES || h->length > CODEC_WINDOW_SIZE) return 0;
	if (h->mem_size < h->length || h->mem_size > CODEC_WINDOW_SIZE) return 0;
	if (h->entry_count != CODEC_ENTRIES) return 0;
	if (h->entry_table < sizeof *h || h->entry_table & 3) return 0;	// 4-byte aligned, past the header
	if (h->entry_table > h->length - (uint32_t)h->entry_count * 4) return 0;	// no uint32 wrap
	if (module_crc(img, h->length) != h->crc32) return 0;
	for (int i = 0; i < CODEC_ENTRIES; i++) {
		uint32_t off;
		memcpy(&off, img + h->entry_table + i * 4, 4);
		// Thumb: the low bit is set (a call to an even address faults); the function is past the header
		if (off < sizeof *h || off >= h->length || !(off & 1)) return 0;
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
	voice_status = "none";	// Remove erases the container; nothing may decode or play after it
	status = "off";
}

int codec_module_load(void)
{
	clear();
	mod_name[0] = 0;
	// The optional voice container, read once here; nothing is decoded or played yet.
	voice_status = "none";
	switch (gtv1_check((const uint8_t *)(uintptr_t)CODEC_SLOT_LIMIT, GTV1_SIZE)) {
	case GTV1_OK: voice_status = "present"; break;
	case GTV1_MAGIC:
	case GTV1_ERASED: break;
	default: voice_status = "invalid"; break;
	}
	if (keys_scan() == K_SK2) { status = "skipped"; return 0; }	// held at power on: no module this start
	const uint8_t *slot = (const uint8_t *)(uintptr_t)CODEC_SLOT_ADDR;
	uint32_t slot_crc = ((const codec_header_t *)slot)->crc32;
	if (mark_magic == MARK_MAGIC && mark_crc == slot_crc) { status = "did not start"; return 0; }	// that module crashed
	mark_magic = 0; mark_crc = 0;
	if (((const codec_header_t *)slot)->magic == 0xFFFFFFFFu) { status = "none"; return 0; }	// an erased slot
	if (!codec_module_check_buf(slot, CODEC_SLOT_BYTES)) { status = "bad module"; return 0; }
	const codec_header_t *h = (const codec_header_t *)slot;
	memcpy((void *)(uintptr_t)CODEC_WINDOW_ADDR, slot, h->length);
	memset((void *)(uintptr_t)(CODEC_WINDOW_ADDR + h->length), 0, h->mem_size - h->length);
	const uint32_t *tab = (const uint32_t *)(uintptr_t)(CODEC_WINDOW_ADDR + h->entry_table);
	entries = tab;
	window = CODEC_WINDOW_ADDR;
	memcpy(mod_name, h->name, sizeof mod_name - 1);
	mod_name[sizeof mod_name - 1] = 0;
	// a module that hangs must not freeze the radio: the watchdog (off at this point) restarts it, and the mark
	// makes the next start skip this same module. The mark holds the module's crc32, so a fixed one is not skipped.
	int wd_was = wd_active();
	if (!wd_was) wd_arm_tmp();
	mark_magic = MARK_MAGIC; mark_crc = h->crc32;
	int (*start_fn)(void) = (int (*)(void))(uintptr_t)(window + tab[CODEC_E_START]);
	int (*test_fn)(void) = (int (*)(void))(uintptr_t)(window + tab[CODEC_E_SELFTEST]);
	int ok = start_fn() == 0 && test_fn() == 0;	// 0 is passed
	mark_magic = 0; mark_crc = 0;
	if (!wd_was) wd_stop();
	if (!ok) { clear(); status = "did not start"; return 0; }
	voice_ready = 1;
	status = "loaded";
	return 1;
}
