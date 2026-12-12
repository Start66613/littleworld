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

enum { LW_AUDIO_PET_TAKES = 3 };

/* Probe following takes in order; the most recently heard take is tried last
 * if files are missing. Callers only advance after successful delivery. */
static inline unsigned lw_audio_pet_candidate(unsigned next, unsigned attempt)
{
    return (next + attempt) % LW_AUDIO_PET_TAKES;
}

static inline void lw_audio_pet_delivered(unsigned *next, unsigned index)
{
    *next = lw_audio_pet_candidate(index, 1u);
}

static inline unsigned lw_audio_retry_ms(unsigned *failures)
{
    unsigned shift = *failures > 4u ? 4u : *failures;
    if (shift < 4u) ++*failures;
    return 500u << shift;
}
