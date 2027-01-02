// SPDX-License-Identifier: GPL-3.0-or-later
// Host tests for the GTV1 voice container check (src/tetra/speech/gtv1.c). Every vector comes from
// tools/galena/tests/gtv1-vectors.json via build/gtv1_vectors.h, the same file the page's reader
// (tools/galena/gtv1.mjs) and the flasher's reader (Gtv1.kt) run: no real TETRA table or payload.
#include "gtv1.h"
#include "gtv1_vectors.h"
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static int fails, checks;
static void ck(int ok, const char *what)
{
    checks++;
    if (!ok) { printf("FAIL %s\n", what); fails++; }
}

// One fixed block for every case: the largest any case can be (the container plus a whole pad block).
static uint8_t buf[GTV1_VEC_SIZE + 4096];

// The JSON's random bytes: the same LCG the generator writes into the header.
static void lcg_fill(uint8_t *p, uint32_t n)
{
    uint32_t s = GTV1_LCG_SEED;
    for (uint32_t i = 0; i < n; i++) {
        s = s * 1664525u + 1013904223u;
        p[i] = (uint8_t)(s >> 24);
    }
}

static enum gtv1_result run(const gtv1_vec_t *v, uint32_t *len)
{
    switch (v->op) {
    case GTV1_OP_TRUNCATE:
        memcpy(buf, GTV1_VALID, (size_t)v->a);
        *len = (uint32_t)v->a;
        break;
    case GTV1_OP_APPEND:
        memcpy(buf, GTV1_VALID, sizeof GTV1_VALID);
        buf[sizeof GTV1_VALID] = (uint8_t)v->a;
        *len = sizeof GTV1_VALID + 1;
        break;
    case GTV1_OP_ERASE:
        memset(buf, 0xFF, sizeof GTV1_VALID);
        *len = sizeof GTV1_VALID;
        break;
    case GTV1_OP_FLIP:
        memcpy(buf, GTV1_VALID, sizeof GTV1_VALID);
        buf[v->a] ^= (uint8_t)v->b;
        *len = sizeof GTV1_VALID;
        break;
    case GTV1_OP_SET:
        memcpy(buf, GTV1_VALID, sizeof GTV1_VALID);
        buf[v->a] = (uint8_t)v->b;
        *len = sizeof GTV1_VALID;
        break;
    case GTV1_OP_ERASE_FROM:
        memcpy(buf, GTV1_VALID, sizeof GTV1_VALID);
        memset(buf + v->a, 0xFF, sizeof GTV1_VALID - v->a);
        *len = sizeof GTV1_VALID;
        break;
    case GTV1_OP_RANDOM:
        lcg_fill(buf, sizeof GTV1_VALID);
        *len = sizeof GTV1_VALID;
        break;
    case GTV1_OP_RANDOM_FROM:
        memcpy(buf, GTV1_VALID, sizeof GTV1_VALID);
        lcg_fill(buf + v->a, sizeof GTV1_VALID - v->a);
        *len = sizeof GTV1_VALID;
        break;
    default:	// GTV1_OP_OK
        memcpy(buf, GTV1_VALID, sizeof GTV1_VALID);
        *len = sizeof GTV1_VALID;
        break;
    }
    return gtv1_check(buf, *len);
}

static int expected(enum gtv1_result r, const char *want)
{
    static const struct { const char *name; enum gtv1_result r; } map[] = {
        { "ok", GTV1_OK }, { "short", GTV1_SHORT }, { "long", GTV1_LONG },
        { "erased", GTV1_ERASED }, { "magic", GTV1_MAGIC }, { "version", GTV1_VERSION },
        { "target", GTV1_TARGET }, { "length", GTV1_LENGTH }, { "crc", GTV1_CRC },
    };
    for (unsigned i = 0; i < sizeof map / sizeof *map; i++)
        if (!strcmp(map[i].name, want))
            return r == map[i].r;
    return 0;
}

int main(void)
{
    for (unsigned i = 0; i < sizeof GTV1_VECTORS / sizeof *GTV1_VECTORS; i++) {
        const gtv1_vec_t *v = &GTV1_VECTORS[i];
        uint32_t len = 0;
        enum gtv1_result r = run(v, &len);
        char what[96];
        snprintf(what, sizeof what, "%s (%u bytes)", v->name, (unsigned)len);
        ck(expected(r, v->expect), what);
    }
    printf("GTV1: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
