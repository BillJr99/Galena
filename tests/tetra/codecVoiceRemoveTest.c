// SPDX-License-Identifier: GPL-3.0-or-later
// The real codec module must forget the voice container on Remove: load, read "present", Remove,
// read "none". Uses src/codec_module.c itself and a made-up GTV1 vector; no stub status.
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>

#include "codec_module.h"
#include "gtv1_vectors.h"

int keys_scan(void) { return 0; }		// no key held at power-on
int wd_active(void) { return 0; }
void wd_arm_tmp(void) {}
void wd_stop(void) {}

static void map_flash(void)
{
	void *p = mmap((void *)(uintptr_t)CODEC_SLOT_ADDR, CODEC_SLOT_SIZE, PROT_READ | PROT_WRITE,
		       MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED, -1, 0);

	if (p == MAP_FAILED) {
		perror("mmap codec slot");
		exit(1);
	}
	memcpy((char *)p + (CODEC_SLOT_LIMIT - CODEC_SLOT_ADDR), GTV1_VALID, sizeof GTV1_VALID);
}

int main(void)
{
	map_flash();
	codec_module_load();
	if (strcmp(codec_voice_status(), "present")) {
		printf("FAIL: after load the container is %s\n", codec_voice_status());
		return 1;
	}
	codec_module_remove();
	if (strcmp(codec_voice_status(), "none")) {
		printf("FAIL: after Remove the container is still %s\n", codec_voice_status());
		return 1;
	}
	printf("codecVoiceRemoveTest: present then none after Remove\n");
	return 0;
}
