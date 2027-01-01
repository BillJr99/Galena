// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 Manuel - EA7JRS
// WaveX DM-32: the image modes' working RAM, shared. The SSTV decoder (sstv.c) and the SSDV decoder (ssdv.c)
// run only inside their apps (Images), never at the same time, so their buffers can be the same 2 KB; each takes it
// (imgmem_owner) and starts clean when it finds the other had it. Weak, so that a host test of one module links alone.
#pragma once
#include <stdint.h>
#define IMGMEM_N 2048
enum { IMG_NONE, IMG_SSTV, IMG_SSDV };
__attribute__((weak, aligned(4))) uint8_t imgmem[IMGMEM_N];
__attribute__((weak)) uint8_t imgmem_owner;
