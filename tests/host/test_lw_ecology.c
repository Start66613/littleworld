/* SPDX-License-Identifier: MIT */
#include "lw_ecology.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>

static void settle(lw_ecology_t *w, const lw_eco_input_t *e)
{
    lw_ecology_step(w, e, 30);
}

int main(void)
{
    lw_ecology_t w, other;
    lw_ecology_init(&w, 42);
    lw_ecology_init(&other, 42);
    assert(memcmp(&w, &other, sizeof w) == 0);
    lw_eco_input_t e = {.weather_valid=true, .temperature_valid=true,
                         .temperature_deci_c=230};
    assert(lw_ecology_target(LW_ECO_BUTTERFLY, &e)==3);
    assert(lw_ecology_target(LW_ECO_FIREFLY, &e)==0);
    assert(lw_ecology_target((lw_eco_species_t)99, &e)==0);
    lw_ecology_step(&w,&e,0);
    assert(memcmp(&w,&other,sizeof w)==0);
    settle(&w,&e);
    assert(w.species[LW_ECO_BUTTERFLY].present==3);
    assert(w.pets==LW_ECO_PETS_OUTDOOR);
    e.night=true;
    settle(&w,&e);
    assert(w.species[LW_ECO_BUTTERFLY].present==0);
    assert(w.species[LW_ECO_FIREFLY].present==2);
    e.night=false; e.wetness=800; e.rain=0;
    settle(&w,&e);
    assert(w.species[LW_ECO_DRAGONFLY].present==2);
    assert(w.species[LW_ECO_SNAIL].present==2);
    e.rain=300;
    settle(&w,&e);
    assert(w.species[LW_ECO_BUTTERFLY].present==0);
    assert(w.species[LW_ECO_DRAGONFLY].present==0);
    assert(w.species[LW_ECO_SNAIL].present==2);
    assert(w.pets==LW_ECO_PETS_COVER);
    e.thunder=true;
    lw_ecology_step(&w,&e,1);
    assert(w.pets==LW_ECO_PETS_INDOOR);
    settle(&w,&e);
    for(unsigned i=0;i<LW_ECO_SPECIES_COUNT;++i) assert(w.species[i].present==0);
    e.thunder=false; e.rain=0; e.wetness=0;
    lw_ecology_step(&w,&e,4);
    assert(w.pets==LW_ECO_PETS_INDOOR);
    lw_ecology_step(&w,&e,1);
    assert(w.pets==LW_ECO_PETS_OUTDOOR);
    e.temperature_deci_c=-20;
    settle(&w,&e);
    assert(w.pets==LW_ECO_PETS_INDOOR);
    assert(w.species[LW_ECO_BUTTERFLY].present==0);
    e.weather_valid=false; e.rain=65535; e.thunder=true; e.wetness=65535;
    settle(&w,&e);
    assert(w.pets==LW_ECO_PETS_OUTDOOR);
    assert(w.species[LW_ECO_BUTTERFLY].present==3);
    assert(w.species[LW_ECO_SNAIL].present==0);
    e.weather_valid=true; e.temperature_valid=false; e.thunder=false;
    e.rain=65535;
    assert(lw_ecology_target(LW_ECO_BUTTERFLY,&e)==0);
    lw_ecology_init(&w,99); lw_ecology_init(&other,99);
    lw_ecology_step(&w,&e,UINT32_MAX); lw_ecology_step(&other,&e,30);
    assert(memcmp(&w,&other,sizeof w)==0);
    lw_ecology_init(&w,3); lw_ecology_init(&other,3);
    e.rain=0; e.wetness=800;
    lw_ecology_step(&w,&e,15);
    for (unsigned i=0;i<15;++i) lw_ecology_step(&other,&e,1);
    assert(memcmp(&w,&other,sizeof w)==0);
    puts("ecology policy, transition, bounds and determinism checks passed");
    return 0;
}
