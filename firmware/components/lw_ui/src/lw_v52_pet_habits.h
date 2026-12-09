/* Little World pet habits. SPDX-License-Identifier: MIT */
#ifndef LW_V52_PET_HABITS_H
#define LW_V52_PET_HABITS_H

#include <stdint.h>

/* Independent scene/actor streams, no libc-global random state or extra
 * entropy/polling work in the render loop. Timing needn't be cryptographic. */
static inline uint32_t lw_pet_seed(uint32_t now, uint32_t salt)
{
    const uint32_t seed = (now + 1u) * UINT32_C(2654435761) ^ salt;
    return seed ? seed : salt;
}

static inline uint32_t lw_pet_range(uint32_t *seed, uint32_t low, uint32_t high)
{
    uint32_t x = *seed;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    *seed = x;
    return low + x % (high - low + 1u);
}

#endif
