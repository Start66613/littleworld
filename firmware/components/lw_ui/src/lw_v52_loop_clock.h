/* Fixed-point weather animation playhead. SPDX-License-Identifier: MIT */
#pragma once

#include <stdint.h>

#define LW_V52_LOOP_ONE 20000u

/* Leave fractional phase at steady render rates. If more than one frame is
 * due, coalesce the backlog but hold the next sequential page. Never render
 * multiple frames (or ask for unprefetched pages) inside one UI callback.
 * Caller clamps elapsed to 250 ms and period to the checked LWFA range. */
static inline uint32_t lw_v52_loop_advance(uint32_t phase, uint32_t period,
                                           uint32_t elapsed, uint32_t speed)
{
    phase += elapsed * speed;
    return phase >= period * 2u ? period + phase % period : phase;
}
