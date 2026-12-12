/* Bounded sidecar for reviewed, individually authored living-room actors. */
#pragma once
#include "lw_v52_resident_motion.h"
#include <stddef.h>
#include <string.h>

enum {
    LW_RES_ART_SEAT, LW_RES_ART_RISE, LW_RES_ART_SIT,
    LW_RES_ART_DOWN, LW_RES_ART_LEFT, LW_RES_ART_RIGHT, LW_RES_ART_UP,
    LW_RES_ART_STAND_DOWN, LW_RES_ART_STAND_UP, LW_RES_ART_CLIPS,
    LW_RES_ART_HEADER = 8 + LW_RESIDENT_COUNT * LW_RES_ART_CLIPS * 8,
    LW_RES_ART_LIMIT = 2500 * 1024
};
typedef struct {
    uint16_t w, h, ax, ay, count, ms;
    size_t offset;
} lw_resident_art_clip_t;
typedef struct {
    lw_resident_art_clip_t clip[LW_RESIDENT_COUNT][LW_RES_ART_CLIPS];
    size_t bytes;
} lw_resident_art_t;
static inline bool lw_resident_art_decode(lw_resident_art_t *out, const uint8_t *p, size_t n)
{
    if (!out || !p || n < LW_RES_ART_HEADER || memcmp(p, "LWM1", 4) ||
        p[4] != LW_RESIDENT_COUNT || p[5] != LW_RES_ART_CLIPS || p[6] || p[7]) return false;
    p += 8;
    size_t bytes = 0;
    for (unsigned a = 0; a < LW_RESIDENT_COUNT; ++a) {
        for (unsigned j = 0; j < LW_RES_ART_CLIPS; ++j, p += 8) {
            const unsigned w = p[0], h = p[1], ax = p[2], ay = p[3],
                           count = p[4], ms = p[5] | ((unsigned)p[6] << 8);
            const unsigned minimum = j == LW_RES_ART_RISE || j == LW_RES_ART_SIT ? 3u :
                                     j >= LW_RES_ART_DOWN && j <= LW_RES_ART_UP ? 4u : 1u;
            if (w < 2 || w > 160 || (w & 1u) || !h || h > 240 || ax >= w || ay > h ||
                count < minimum || count > 16 || ms < 40 || ms > 1000 || p[7]) return false;
            if ((j == LW_RES_ART_RISE && count * ms != 560u) ||
                (j == LW_RES_ART_SIT && count * ms != 520u)) return false;
            const size_t part = 3u * w * h * count;
            if (part > LW_RES_ART_LIMIT - bytes) return false;
            out->clip[a][j] = (lw_resident_art_clip_t){
                (uint16_t)w, (uint16_t)h, (uint16_t)ax, (uint16_t)ay,
                (uint16_t)count, (uint16_t)ms, bytes
            };
            bytes += part;
        }
    }
    out->bytes = bytes;
    return true;
}

static inline unsigned lw_resident_art_which(const lw_resident_pose_t *pose)
{
    switch (pose->phase) {
        case LW_RESIDENT_RISE: return LW_RES_ART_RISE;
        case LW_RESIDENT_SIT: return LW_RES_ART_SIT;
        case LW_RESIDENT_WALK: return LW_RES_ART_DOWN + (unsigned)pose->facing;
        case LW_RESIDENT_ACTIVITY: return pose->facing == LW_RESIDENT_UP ?
                                         LW_RES_ART_STAND_UP : LW_RES_ART_STAND_DOWN;
        default: return LW_RES_ART_SEAT;
    }
}

static inline size_t lw_resident_art_frame(const lw_resident_art_clip_t *clip,
                                          const lw_resident_pose_t *pose)
{
    unsigned frame = (pose->phase == LW_RESIDENT_WALK ? pose->walk_ms : pose->phase_ms) / clip->ms;
    if (pose->phase == LW_RESIDENT_RISE || pose->phase == LW_RESIDENT_SIT) {
        if (frame >= clip->count) frame = clip->count - 1u;
    } else frame %= clip->count;
    return clip->offset + (size_t)frame * clip->w * clip->h * 3u;
}

/* Reject empty keyframes and corrupt/placeholder transparent clips. This scan
 * stops at the first painted pixel per frame; runs once per mount, never per tick. */
static inline bool lw_resident_art_complete(const lw_resident_art_t *art, const uint8_t *p)
{
    for (unsigned a = 0; a < LW_RESIDENT_COUNT; ++a) {
        for (unsigned j = 0; j < LW_RES_ART_CLIPS; ++j) {
            const lw_resident_art_clip_t *c = &art->clip[a][j];
            const size_t n = (size_t)c->w * c->h;
            for (unsigned k = 0; k < c->count; ++k) {
                const uint8_t *alpha = p + c->offset + (size_t)k * n * 3u + n * 2u;
                if (memchr(alpha, 255, n) == NULL) return false;
            }
        }
    }
    return true;
}
