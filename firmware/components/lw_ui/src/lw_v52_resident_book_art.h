/* Dedicated sidecar for real standing bookshelf interaction. SPDX-License-Identifier: MIT */
#pragma once
#include "lw_v52_resident_art.h"
#include "lw_v52_resident_interaction.h"

enum {
    LW_BOOK_ART_PROP, LW_BOOK_ART_TAKE, LW_BOOK_ART_READ, LW_BOOK_ART_REPLACE,
    LW_BOOK_ART_COUNT, LW_BOOK_ART_HEADER = 8 + 8 * LW_BOOK_ART_COUNT,
    LW_BOOK_ART_LIMIT = 800 * 1024,
    LW_BOOK_ACTOR = 1, LW_BOOK_PROP_X = 923, LW_BOOK_PROP_Y = 357
};

typedef struct {
    lw_resident_art_clip_t clip[LW_BOOK_ART_COUNT];
    size_t bytes;
} lw_resident_book_art_t;

static inline bool lw_resident_book_art_decode(lw_resident_book_art_t *out, const uint8_t *p)
{
    if (memcmp(p, "LWB1", 4) || p[4] != LW_BOOK_ART_COUNT || p[5] || p[6] || p[7]) return false;
    p += 8;
    size_t bytes = 0;
    for (unsigned j = 0; j < LW_BOOK_ART_COUNT; ++j, p += 8) {
        const unsigned w = p[0], h = p[1], ax = p[2], ay = p[3],
                       count = p[4], ms = p[5] | ((unsigned)p[6] << 8);
        if (w < 2 || w > 160 || (w & 1u) || !h || h > 240 || ax >= w || ay > h ||
            count < (j == LW_BOOK_ART_PROP ? 1u : 4u) || count > (j == LW_BOOK_ART_PROP ? 1u : 16u) ||
            ms < 65 || ms > 300 || p[7]) return false;
        const size_t part = 3u * w * h * count;
        if (part > LW_BOOK_ART_LIMIT - bytes) return false;
        out->clip[j] = (lw_resident_art_clip_t){
            (uint16_t)w, (uint16_t)h, (uint16_t)ax, (uint16_t)ay, (uint16_t)count, (uint16_t)ms, bytes
        };
        bytes += part;
    }
    out->bytes = bytes;
    return true;
}

static inline bool lw_resident_book_art_complete(const lw_resident_book_art_t *art, const uint8_t *p)
{
    for (unsigned j = 0; j < LW_BOOK_ART_COUNT; ++j) {
        const lw_resident_art_clip_t *c = &art->clip[j];
        const size_t n = (size_t)c->w * c->h;
        for (unsigned k = 0; k < c->count; ++k)
            if (!memchr(p + c->offset + (size_t)k * n * 3u + n * 2u, 255, n)) return false;
    }
    return true;
}
