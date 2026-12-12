/* Private glue for lw_v6_life.c and lw_v6_planner.c. SPDX-License-Identifier: MIT */
#pragma once
#include "lw_v6_life.h"

void lw_life_options(lw_life_t *world, unsigned actor);
void lw_life_decide(lw_life_t *world, unsigned actor, uint32_t now);
void lw_life_poll(lw_life_t *world, uint32_t now);
uint32_t lw_life_random(lw_life_person_t *p);
bool lw_life_start_option(lw_life_t *world, unsigned a, lw_life_option_t option, unsigned source);
bool lw_life_passable(const lw_life_t *world, unsigned from, unsigned to);
void lw_life_phase(lw_life_t *world, unsigned actor, unsigned phase, unsigned ms);
bool lw_life_available(const lw_life_t *world, unsigned actor, unsigned action, unsigned target);
