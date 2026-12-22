// SPDX-License-Identifier: LGPL-2.1-only
// The constants of Codec 2's quantise.h that the 3200 bit/s integer coder uses (upstream drowe67/codec2)
#pragma once
#define WO_BITS 7
#define WO_LEVELS (1 << WO_BITS)
#define E_BITS 5
#define LPC_ORD 10
#define CODEC2_RAND_MAX 32767
void pack(unsigned char *bitArray, unsigned int *bitIndex, int field, unsigned int fieldWidth);
int unpack(const unsigned char *bitArray, unsigned int *bitIndex, unsigned int fieldWidth);
void pack_natural_or_gray(unsigned char *bitArray, unsigned int *bitIndex, int field, unsigned int fieldWidth, unsigned int gray);
int unpack_natural_or_gray(const unsigned char *bitArray, unsigned int *bitIndex, unsigned int fieldWidth, unsigned int gray);
