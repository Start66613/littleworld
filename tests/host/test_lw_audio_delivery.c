/* SPDX-License-Identifier: MIT */
#include "lw_audio_delivery.h"

#include <assert.h>
#include <stdio.h>

int main(void)
{
    unsigned cat = 0, dog = 0;
    for (unsigned i = 0; i < 8; ++i) {
        const unsigned take = lw_audio_pet_candidate(cat, 0);
        assert(take == i % LW_AUDIO_PET_TAKES);
        lw_audio_pet_delivered(&cat, take);
    }
    assert(dog == 0);
    lw_audio_pet_delivered(&dog, 0);
    /* A missing take #2 falls through to #3; with just #1 it tries #1 last. */
    assert(lw_audio_pet_candidate(dog, 0) == 1);
    assert(lw_audio_pet_candidate(dog, 1) == 2);
    assert(lw_audio_pet_candidate(dog, 2) == 0);
    lw_audio_pet_delivered(&dog, 2);
    assert(dog == 0 && cat == 2);

    unsigned failures = 0;
    const unsigned delays[] = {500, 1000, 2000, 4000, 8000, 8000, 8000};
    for (unsigned i = 0; i < sizeof(delays) / sizeof(delays[0]); ++i)
        assert(lw_audio_retry_ms(&failures) == delays[i]);
    failures = 0;
    assert(lw_audio_retry_ms(&failures) == delays[0]);

    /* A delayed codec acknowledgment must not complete the next clip. */
    bool ok = true;
    lw_audio_delivery_t delivery = {.sequence = 5};
    assert(lw_audio_pending(delivery, 5));
    assert(!lw_audio_finish_wait(&delivery, 5, false, &ok));
    assert(lw_audio_finish_wait(&delivery, 5, true, &ok) && !ok);
    assert(!lw_audio_acknowledge(&delivery, 5, true));
    delivery.sequence = 6;
    assert(!lw_audio_acknowledge(&delivery, 5, true));
    assert(!lw_audio_finish_wait(&delivery, 6, false, &ok));
    assert(lw_audio_acknowledge(&delivery, 6, false));
    assert(!lw_audio_pending(delivery, 6));
    assert(!lw_audio_acknowledge(&delivery, 6, true));
    assert(lw_audio_finish_wait(&delivery, 6, false, &ok) && !ok);
    delivery.sequence = 7;
    assert(lw_audio_acknowledge(&delivery, 7, true));
    assert(lw_audio_finish_wait(&delivery, 7, true, &ok) && ok);
    assert(delivery.sequence == 0);
    puts("Audio acknowledgment, timeout and retry checks passed");
}
