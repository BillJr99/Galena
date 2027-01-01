// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32 host test (tests/dmr_host.c): the modem's set-up file with its registers on the PC's model
#include <stdint.h>
#include "../src/hw.h"
#undef REG
volatile uint32_t *host_reg(uint32_t a);
#define REG(a) (*host_reg((uint32_t)(a)))
#include "../src/c7000.c"

// The DMR model has no wide discriminator input.
void c7_wide_close(void) {}
void c7_wide_block(void) {}
