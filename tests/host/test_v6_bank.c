/* SPDX-License-Identifier: MIT */
#include "lw_v6_bank.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#define CHECK(x) do { if (!(x)) {fprintf(stderr, "bank check failed at %d: %s\n",__LINE__,#x);return 1;} } while (0)
static uint8_t cel[LW_CEL_MAX_BYTES + 1];

int main(int argc, char **argv)
{
    static const uint8_t frame[] = {0x31,1,2,3,3,0,0x50,4,5,6,7,8};
    CHECK(lw_cel_expand(cel, 13, frame, sizeof(frame)));
    CHECK(!memcmp(cel, "\1\2\3\1\2\3\1\2\4\5\6\7\10", 13));
    CHECK(!lw_cel_expand(cel, 12, frame, sizeof(frame)));
    for (unsigned i = 0; i < sizeof(frame); ++i)
        CHECK(!lw_cel_expand(cel, 13, frame, i));
    static const uint8_t no_history[] = {0,0,0,0};
    static const uint8_t bad_offset[] = {0x10,0,2,0,0};
    static const uint8_t partial[] = {0xf0,255,255};
    CHECK(!lw_cel_expand(cel, 12, no_history, sizeof(no_history)));
    CHECK(!lw_cel_expand(cel, 12, bad_offset, sizeof(bad_offset)));
    CHECK(!lw_cel_expand(cel, 12, partial, sizeof(partial)));
    uint32_t rng = 42;
    for (unsigned n = 0; n < 10000; ++n) {
        uint8_t block[96];
        for (unsigned i = 0; i < sizeof(block); ++i) {
            rng = rng * 1664525u + 1013904223u;
            block[i] = (uint8_t)(rng >> 24);
        }
        const size_t capacity = rng % 350u;
        cel[capacity] = 0x99;
        (void)lw_cel_expand(cel, capacity, block, n % sizeof(block));
        CHECK(cel[capacity] == 0x99);
    }
    if (argc < 2) return 0;
    lw_cel_bank_t b = {0};
    clock_t start = clock();
    CHECK(lw_cel_bank_open(&b, argv[1]));
    clock_t loaded = clock();
    unsigned frames = 0;
    for (unsigned a = 0; a < 2; ++a) {
        for (unsigned k = 0; k < LW_CEL_COUNT; ++k) {
            const lw_cel_clip_t *c = &b.clips[a][k];
            if (!c->count) continue;
            size_t area = c->w * c->h, bytes = area * 3u;
            for (unsigned i = 0; i < c->count; ++i) {
                cel[bytes] = 0x75;
                CHECK(!lw_cel_frame(c,i,cel,bytes-1));
                CHECK(lw_cel_frame(c,i,cel,bytes));
                CHECK(cel[bytes] == 0x75);
                CHECK(memchr(cel + area * 2, 255, area));
                ++frames;
            }
            CHECK(!lw_cel_frame(c,c->count,cel,bytes));
        }
        CHECK(b.clips[a][LW_CEL_TAKE].count >= 4 && b.clips[a][LW_CEL_PUT].count >= 4);
    }
    printf("verified %u real cels, %u bytes, open %.2f ms, decode %.2f ms (host)\n",
           frames, b.bytes, 1e3*(loaded-start)/CLOCKS_PER_SEC, 1e3*(clock()-loaded)/CLOCKS_PER_SEC);
    lw_cel_bank_close(&b);
    CHECK(!b.memory && !b.bytes && !b.clips[0][0].block);
    return 0;
}
