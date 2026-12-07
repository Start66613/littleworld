/* SPDX-License-Identifier: MIT */
#include "lw_ecology.h"
#include <string.h>

static uint16_t bounded(uint16_t n) { return n > 1000u ? 1000u : n; }

static lw_eco_input_t normalize(const lw_eco_input_t *in)
{
    lw_eco_input_t e = {0};
    if (!in) return e;
    e = *in;
    if (!e.weather_valid) {
        e.rain = e.wind = e.wetness = 0;
        e.thunder = false;
        e.temperature_valid = false;
    }
    e.rain = bounded(e.rain);
    e.wind = bounded(e.wind);
    e.wetness = bounded(e.wetness);
    return e;
}

static uint8_t target(lw_eco_species_t s, const lw_eco_input_t *e)
{
    const bool warm = !e->temperature_valid || e->temperature_deci_c >= 150;
    const bool hot = e->temperature_valid && e->temperature_deci_c > 380;
    const bool frost = e->temperature_valid && e->temperature_deci_c < 40;
    if (e->thunder || e->rain >= 700 || e->wind >= 800 || frost) return 0;
    switch (s) {
    case LW_ECO_BUTTERFLY:
        return !e->night && warm && !hot && e->rain < 80 && e->wind < 500
            ? (e->wind < 250 ? 3 : 1) : 0;
    case LW_ECO_DRAGONFLY:
        /* Moist courtyard after rain, not during sustained rain. */
        return !e->night && warm && !hot && e->wetness >= 400 &&
            e->rain < 120 && e->wind < 400 ? 2 : 0;
    case LW_ECO_FIREFLY:
        return e->night && warm && !hot && e->rain < 100 && e->wind < 350
            ? (e->wetness >= 250 ? 4 : 2) : 0;
    case LW_ECO_SNAIL:
        return !hot && e->wetness >= 450 && e->wind < 650
            ? (e->wetness >= 750 ? 2 : 1) : 0;
    default: return 0;
    }
}

uint8_t lw_ecology_target(lw_eco_species_t s, const lw_eco_input_t *in)
{
    const lw_eco_input_t e = normalize(in);
    return target(s, &e);
}

static lw_eco_pet_advice_t pet_target(const lw_eco_input_t *e)
{
    if (e->thunder || e->rain >= 650 || e->wind >= 850 ||
        (e->temperature_valid && (e->temperature_deci_c <= 0 ||
                                   e->temperature_deci_c >= 400)))
        return LW_ECO_PETS_INDOOR;
    if (e->rain >= 180 || e->wind >= 550 || e->wetness >= 850)
        return LW_ECO_PETS_COVER;
    return LW_ECO_PETS_OUTDOOR;
}

void lw_ecology_init(lw_ecology_t *w, uint32_t seed)
{
    if (!w) return;
    memset(w, 0, sizeof(*w));
    for (unsigned i = 0; i < LW_ECO_SPECIES_COUNT; ++i) {
        seed = seed * UINT32_C(1664525) + UINT32_C(1013904223);
        w->species[i].phase_seed = (uint16_t)(seed >> 16);
        w->population_seconds[i] = (uint8_t)(seed % 4u);
    }
}

void lw_ecology_step(lw_ecology_t *w, const lw_eco_input_t *in, uint32_t seconds)
{
    if (!w || seconds == 0) return;
    if (seconds > LW_ECO_MAX_CATCHUP_SECONDS) seconds = LW_ECO_MAX_CATCHUP_SECONDS;
    const lw_eco_input_t e = normalize(in);
    const lw_eco_pet_advice_t advice = pet_target(&e);
    /* Escalate immediately, relax only after five consecutive calmer ticks. */
    for (unsigned i = 0; i < LW_ECO_SPECIES_COUNT; ++i)
        w->species[i].desired = target((lw_eco_species_t)i, &e);

    for (uint32_t tick = 0; tick < seconds; ++tick) {
        if (advice >= w->pets) {
            w->pets = advice;
            w->shelter_relax_seconds = 0;
        } else if (++w->shelter_relax_seconds >= 5) {
            w->pets = advice;
            w->shelter_relax_seconds = 0;
        }

        for (unsigned i = 0; i < LW_ECO_SPECIES_COUNT; ++i) {
            lw_eco_population_t *p = &w->species[i];
            if (p->present == p->desired) {
                w->population_seconds[i] = 0;
                continue;
            }
            /* Spawn slowly; retreat faster. No mass spawn or deletion. */
            const uint8_t interval = p->present < p->desired ? (uint8_t)(4u + i) : 2u;
            if (++w->population_seconds[i] >= interval) {
                w->population_seconds[i] = 0;
                if (p->present < p->desired) ++p->present;
                else --p->present;
            }
        }
    }
}
