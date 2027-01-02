// SPDX-License-Identifier: GPL-3.0-or-later
// Host tests for the GTV1 voice container check (src/tetra/speech/gtv1.c). Every value is made up;
// no real TETRA table or payload is read. Covers size, version, target, length, CRC, an erased
// sector, a one-byte flip and interrupted writes.
#include "gtv1.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static int fails, checks;
static void ck(int ok, const char *what)
{
    checks++;
    if (!ok) { printf("FAIL %s\n", what); fails++; }
}

static uint32_t rng_state = 0x51A7E1u;
static uint32_t rng_next(void)
{
    rng_state = rng_state * 1664525u + 1013904223u;
    return rng_state;
}

static uint32_t crc_run(uint32_t crc, const uint8_t *p, uint32_t n)
{
    for (uint32_t i = 0; i < n; i++) {
        crc ^= p[i];
        for (int k = 0; k < 8; k++)
            crc = crc >> 1 ^ (0xEDB88320u & (0u - (crc & 1u)));
    }
    return crc;
}

static void put_le32(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); p[2] = (uint8_t)(v >> 16); p[3] = (uint8_t)(v >> 24);
}

// A valid made-up container: magic GTV1, version 1, target DM, 8,960 made-up payload bytes.
static void make_file(uint8_t *b)
{
    memset(b, 0xFF, GTV1_SIZE);
    b[0] = 'G'; b[1] = 'T'; b[2] = 'V'; b[3] = '1';
    b[4] = 1; b[5] = 0;
    b[6] = 'D'; b[7] = 'M';
    put_le32(b + 8, GTV1_DATA);
    rng_state = 0xC0DE1234u;
    for (uint32_t i = 0; i < GTV1_DATA; i++)
        b[GTV1_HEADER + i] = (uint8_t)(rng_next() >> 24);
    uint32_t crc = crc_run(0xFFFFFFFFu, b, 12);
    crc = crc_run(crc, b + GTV1_HEADER, GTV1_DATA);
    put_le32(b + 12, ~crc);
}

static uint8_t buf[GTV1_SIZE + 1];

int main(void)
{
    make_file(buf);
    ck(gtv1_check(buf, GTV1_SIZE) == GTV1_OK, "a made-up container is accepted");
    ck(gtv1_check(buf, sizeof buf) == GTV1_LONG, "trailing input is refused");

    for (uint32_t n = 0; n < GTV1_SIZE; n += (n < 16 ? 1 : 2000)) {
        ck(gtv1_check(buf, n) == GTV1_SHORT, "short container is refused");
    }
    ck(gtv1_check(NULL, GTV1_SIZE) == GTV1_SHORT, "NULL is refused as short");

    memset(buf, 0xFF, GTV1_SIZE);
    ck(gtv1_check(buf, GTV1_SIZE) == GTV1_ERASED, "an all-FF container reads as erased");

    // Interrupted writes: the header landed but the payload did not; the tail was cut off.
    make_file(buf);
    memset(buf + GTV1_HEADER + 5000, 0xFF, GTV1_DATA - 5000);
    ck(gtv1_check(buf, GTV1_SIZE) == GTV1_CRC, "an interrupted payload write is refused");
    make_file(buf);
    memset(buf + GTV1_HEADER, 0xFF, GTV1_DATA);
    ck(gtv1_check(buf, GTV1_SIZE) == GTV1_CRC, "header with an erased payload is refused");
    memset(buf + GTV1_HEADER, 0xFF, GTV1_DATA);
    memcpy(buf, "GTV1\x01\x00""DM", 8);
    put_le32(buf + 8, GTV1_DATA);
    ck(gtv1_check(buf, GTV1_SIZE) == GTV1_CRC, "a half-written header and erased payload is refused");

    make_file(buf); buf[0] = 'X';
    ck(gtv1_check(buf, GTV1_SIZE) == GTV1_MAGIC, "wrong magic is refused");
    make_file(buf); buf[4] = 2;
    ck(gtv1_check(buf, GTV1_SIZE) == GTV1_VERSION, "wrong version is refused");
    make_file(buf); buf[7] = '3';
    ck(gtv1_check(buf, GTV1_SIZE) == GTV1_TARGET, "wrong target is refused");
    make_file(buf); put_le32(buf + 8, GTV1_DATA - 1);
    ck(gtv1_check(buf, GTV1_SIZE) == GTV1_LENGTH, "short payload length is refused");
    make_file(buf); put_le32(buf + 8, GTV1_DATA + 1);
    ck(gtv1_check(buf, GTV1_SIZE) == GTV1_LENGTH, "long payload length is refused");

    // One flipped byte in the header CRC field, the payload start, middle and end.
    make_file(buf); buf[12] ^= 0x01;
    ck(gtv1_check(buf, GTV1_SIZE) == GTV1_CRC, "flipped CRC field is refused");
    make_file(buf); buf[GTV1_HEADER] ^= 0x80;
    ck(gtv1_check(buf, GTV1_SIZE) == GTV1_CRC, "flipped first payload byte is refused");
    make_file(buf); buf[GTV1_HEADER + GTV1_DATA / 2] ^= 0x10;
    ck(gtv1_check(buf, GTV1_SIZE) == GTV1_CRC, "flipped middle payload byte is refused");
    make_file(buf); buf[GTV1_SIZE - 1] ^= 0x01;
    ck(gtv1_check(buf, GTV1_SIZE) == GTV1_CRC, "flipped last payload byte is refused");

    printf("GTV1: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
