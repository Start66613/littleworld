/* Weather-aware courtyard ecology model; no LVGL, I/O or allocation.
 * SPDX-License-Identifier: MIT */
#pragma once
#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    LW_ECO_BUTTERFLY, LW_ECO_DRAGONFLY, LW_ECO_FIREFLY, LW_ECO_SNAIL,
    LW_ECO_SPECIES_COUNT
} lw_eco_species_t;

typedef enum {
    LW_ECO_PETS_OUTDOOR, LW_ECO_PETS_COVER, LW_ECO_PETS_INDOOR
} lw_eco_pet_advice_t;

/* Normalized environmental input. Manual/demo weather may also be valid.
 * rain/wind/wetness are 0..1000, not physical weather units.
 * temperature_deci_c is tenths of a degree Celsius. If weather_valid=false
 * use neutral dry conditions (the caller may instead provide cached weather).
 * The ecology layer never performs location or network requests. */
typedef struct {
    bool weather_valid, night, temperature_valid, thunder;
    uint16_t rain, wind, wetness;
    int16_t temperature_deci_c;
} lw_eco_input_t;

typedef struct {
    uint8_t desired;  /* target outdoor population */
    uint8_t present;  /* population budget; not a renderer/object count */
    uint16_t phase_seed; /* stable initial animation/placement variation */
} lw_eco_population_t;

typedef struct {
    lw_eco_population_t species[LW_ECO_SPECIES_COUNT];
    lw_eco_pet_advice_t pets;
    uint8_t shelter_relax_seconds;
    uint8_t population_seconds[LW_ECO_SPECIES_COUNT];
} lw_ecology_t;

#define LW_ECO_MAX_CATCHUP_SECONDS 30u

/* One world instance persists across room/courtyard navigation.
 * Caller owns the state, calls step on a single thread, and reads it there.
 * No wall clock dependency; fixed seed gives reproducible animation phases. */
void lw_ecology_init(lw_ecology_t *world, uint32_t seed);
/* Advance by whole seconds (0 is a no-op). Large elapsed values are capped
 * at 30 s: do not replay hours of simulation after standby. */
void lw_ecology_step(lw_ecology_t *world, const lw_eco_input_t *input,
                     uint32_t elapsed_seconds);
/* Pure desired-population policy, useful for previews and tests. */
uint8_t lw_ecology_target(lw_eco_species_t species, const lw_eco_input_t *input);

#ifdef __cplusplus
}
#endif
