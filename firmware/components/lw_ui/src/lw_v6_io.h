/* Single writer and one in-flight job. No TF access in the stepping loop.
 * SPDX-License-Identifier: MIT */
#pragma once
#include "lw_v6_life.h"
#include "lw_v6_store.h"

typedef struct lw_life_io lw_life_io_t;
typedef struct {
    uint32_t commits, errors, archived, generation, written, pending_ms, boot_ms, loads, failures;
    lw_store_result_t status;
    bool readonly, busy;
} lw_life_io_stats_t;
lw_life_io_t *lw_life_io_begin(const char *root,const char *save,lw_life_caps_t caps,uint32_t seed);
/* Poll startup until 1 (usable) or -1 (leave the V5 UI and data untouched). */
int lw_life_io_boot(lw_life_io_t *io,lw_life_t **world,const lw_v6_library_t **library);
void lw_life_io_tick(lw_life_io_t *io,uint32_t now);
void lw_life_io_stats(const lw_life_io_t *io,lw_life_io_stats_t *out);
void lw_life_io_stop(lw_life_io_t *io);
