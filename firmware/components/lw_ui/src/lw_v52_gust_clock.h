/* Bounded, irregular wind bursts. SPDX-License-Identifier: MIT */
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint32_t random, started, duration;
    bool armed, blowing;
} lw_v52_gust_t;

static inline uint32_t lw_v52_gust_draw(lw_v52_gust_t *g)
{
    uint32_t v = g->random ? g->random : UINT32_C(0x85ebca6b);
    v ^= v << 13; v ^= v >> 17; v ^= v << 5;
    return g->random = v;
}

static inline void lw_v52_gust_reset(lw_v52_gust_t *g, uint32_t now)
{
    /* Do not replay gusts skipped while the display or effect is off. */
    g->armed = false;
    g->blowing = false;
    g->started = now;
}

static inline unsigned lw_v52_gust_step(lw_v52_gust_t *g, uint32_t now, bool storm)
{
    if (!g->armed) {
        g->armed = true;
        g->started = now;
        g->duration = 2400u + lw_v52_gust_draw(g) % 3201u;
        return 0;
    }
    uint32_t age = now - g->started;
    if (age >= g->duration) {
        g->blowing = !g->blowing;
        g->started = now;
        age = 0;
        g->duration = g->blowing ? 1450u + lw_v52_gust_draw(g) % 1951u :
            (storm ? 7400u : 10200u) + lw_v52_gust_draw(g) % 10501u;
    }
    if (!g->blowing) return 0;
    if (age < 270u) return 1u + age * 254u / 270u;
    const uint32_t left = g->duration - age;
    if (left < 550u) return 1u + left * 254u / 550u;
    return 255;
}
