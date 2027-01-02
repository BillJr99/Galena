// SPDX-License-Identifier: GPL-3.0-or-later
#include "gtv1.h"

static uint32_t le32(const uint8_t *p)
{
	return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24;
}

// IEEE CRC-32 (poly 0xEDB88320, as the flasher uses) over [data, data + n), continued from [crc].
static uint32_t crc_run(uint32_t crc, const uint8_t *data, uint32_t n)
{
	for (uint32_t i = 0; i < n; i++) {
		crc ^= data[i];
		for (int k = 0; k < 8; k++)
			crc = crc >> 1 ^ (0xEDB88320u & (0u - (crc & 1u)));
	}
	return crc;
}

static int all_ff(const uint8_t *p, uint32_t n)
{
	for (uint32_t i = 0; i < n; i++)
		if (p[i] != 0xFFu)
			return 0;
	return 1;
}

int gtv1_check(const uint8_t *data, uint32_t len)
{
	if (!data || len < GTV1_SIZE)
		return GTV1_SHORT;
	if (len > GTV1_SIZE)
		return GTV1_LONG;
	if (all_ff(data, GTV1_HEADER))
		return GTV1_ERASED;
	if (data[0] != 'G' || data[1] != 'T' || data[2] != 'V' || data[3] != '1')
		return GTV1_MAGIC;
	if (((uint32_t)data[4] | (uint32_t)data[5] << 8) != 1u)
		return GTV1_VERSION;
	if (data[6] != 'D' || data[7] != 'M')
		return GTV1_TARGET;
	if (le32(data + 8) != GTV1_DATA)
		return GTV1_LENGTH;
	uint32_t crc = crc_run(0xFFFFFFFFu, data, 12);
	crc = crc_run(crc, data + GTV1_HEADER, GTV1_DATA);
	if (~crc != le32(data + 12))
		return GTV1_CRC;
	return GTV1_OK;
}
