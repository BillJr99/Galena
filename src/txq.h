// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32: the digital voice transmitters (P25, NXDN, YSF, M17, D-STAR) share one symbol queue and one
// microphone buffer. Only one of them transmits at a time, and each empties both when its transmission starts, so
// five copies were 23 KB of RAM that the stack needs (1.3). Weak, so that a host test of one module links alone.
#pragma once
#include <stdint.h>
#define TXQ_N 4096
__attribute__((weak)) uint8_t txq[TXQ_N];
__attribute__((weak)) int16_t txpend[1024];
