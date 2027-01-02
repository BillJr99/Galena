// SPDX-License-Identifier: GPL-3.0-or-later
// Galena DM-32: the codec module format and the start-up check. See docs/CODEC-MODULE.md.
#pragma once
#include <stdint.h>

#define CODEC_MAGIC		0x4D445647u	// "GVDM" as the bytes 47 56 44 4D
#define CODEC_TARGET		0x32334D44u	// "DM32" as the bytes 44 4D 33 32
#define CODEC_VERSION		1
#define CODEC_SLOT_ADDR		0x030E8000u
#define CODEC_SLOT_END		0x03100000u
#define CODEC_SLOT_SIZE		(CODEC_SLOT_END - CODEC_SLOT_ADDR)		// 96 KB, the whole slot span
// The codec data itself is held to the first 21 sectors. The last three [0x030FD000,
// 0x03100000) hold the optional voice container and must keep every byte.
#define CODEC_SLOT_SECTORS	21
#define CODEC_SLOT_LIMIT	(CODEC_SLOT_ADDR + (uint32_t)CODEC_SLOT_SECTORS * 4096u)	// 0x030FD000
#define CODEC_SLOT_BYTES	(CODEC_SLOT_LIMIT - CODEC_SLOT_ADDR)		// 86,016
#define CODEC_WINDOW_ADDR	0x00043A00u
#define CODEC_WINDOW_END	0x00058000u
#define CODEC_WINDOW_SIZE	(CODEC_WINDOW_END - CODEC_WINDOW_ADDR)	// 83,456
#define CODEC_ENTRIES		10

enum { CODEC_E_START, CODEC_E_READY, CODEC_E_SELFTEST, CODEC_E_STATUS, CODEC_E_DECODE, CODEC_E_ENCODE,
       CODEC_E_AMBE_DEC, CODEC_E_AMBE_DEC_E0, CODEC_E_AMBE_ENC, CODEC_E_CONCEAL };

typedef struct __attribute__((packed)) {
	uint32_t magic;
	uint16_t version, flags;
	uint32_t target;
	uint32_t load_addr, slot_addr;
	uint32_t length, entry_table;
	uint16_t entry_count, reserved;
	uint32_t crc32, mem_size;
	uint8_t sha256[32];
	char name[24];
} codec_header_t;

int codec_module_load(void);			// start-up: 1 a module is loaded and passed
int codec_module_check_buf(const uint8_t *img, uint32_t buf_size);	// a candidate image: header, bounds, entries, CRC
void *codec_module_entry(int i);		// its entry i in the window, 0 when none
const char *codec_module_name(void);		// its name, "" when none
const char *codec_module_status(void);		// "loaded", "did not start", "bad module", "skipped", "none"
void codec_module_remove(void);			// drop the loaded module (this session)
int codec_slot_contains(uint32_t addr, uint32_t len);	// the loader's write guard
const char *codec_voice_status(void);			// "present", "none" or "invalid": read-only at start
const char *codec_voice_word(int check);			// the same words from a gtv1_check result
