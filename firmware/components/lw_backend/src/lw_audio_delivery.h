/* Pure state helpers; callers serialize mailbox access. SPDX-License-Identifier: MIT */
#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef struct {
    uint64_t sequence;
    bool done, ok;
} lw_audio_delivery_t;

static inline bool lw_audio_pending(lw_audio_delivery_t d, uint64_t sequence)
{
    return sequence != 0 && d.sequence == sequence && !d.done;
}

static inline bool lw_audio_acknowledge(lw_audio_delivery_t *d, uint64_t sequence, bool ok)
{
    if (!lw_audio_pending(*d, sequence)) return false;
    d->done = true;
    d->ok = ok;
    return true;
}

static inline bool lw_audio_finish_wait(lw_audio_delivery_t *d, uint64_t sequence,
                                        bool expired, bool *ok)
{
    if (!sequence || d->sequence != sequence || (!d->done && !expired)) return false;
    *ok = d->done && d->ok;
    *d = (lw_audio_delivery_t){0};
    return true;
}

static inline unsigned lw_audio_retry_ms(unsigned *failures)
{
    unsigned shift = *failures > 4u ? 4u : *failures;
    if (shift < 4u) ++*failures;
    return 500u << shift;
}
