// SPDX-License-Identifier: MIT
// Copyright (c) 2026 The RadioFoundry Authors (the part of core/dmr/dmrData.h the files here need)
#pragma once
#include <stdint.h>
#include <stdbool.h>
#define DMR_TYPE_PI_HEADER		0x00U
#define DMR_TYPE_VOICE_LC_HEADER	0x01U
#define DMR_TYPE_TERMINATOR_LC		0x02U
#define DMR_TYPE_CSBK			0x03U
#define DMR_TYPE_MBC_HEADER		0x04U
#define DMR_TYPE_MBC_CONT		0x05U
#define DMR_TYPE_DATA_HEADER		0x06U
#define DMR_TYPE_RATE_1_2		0x07U
#define DMR_TYPE_RATE_3_4		0x08U
#define DMR_TYPE_IDLE			0x09U
#define DMR_TYPE_RATE_1			0x0AU
#define DMR_BURST_PAYLOAD_MAX		24
#define DMR_BURST_FLAG_MCU_CRC		0x01
typedef struct { uint8_t dataType, length, flags; uint8_t payload[DMR_BURST_PAYLOAD_MAX]; } dmrBurst_t;
