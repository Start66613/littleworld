/* Living-room shelf interaction contract. No I/O, timeout catch-up, or sprite fallback.
 * SPDX-License-Identifier: MIT */
#pragma once
#include "lw_v52_resident_motion.h"

typedef enum { LW_BOOK_STANDING, LW_BOOK_SEATED } lw_book_mode_t;
typedef enum {
    LW_BOOK_NONE, LW_BOOK_TAKE, LW_BOOK_READ_STANDING, LW_BOOK_PUT_BACK,
    LW_BOOK_WALK_TO_SEAT, LW_BOOK_SIT_HOLDING, LW_BOOK_READ_SEATED,
    LW_BOOK_RISE_HOLDING, LW_BOOK_WALK_TO_SHELF, LW_BOOK_STEP_COUNT
} lw_book_step_t;
typedef enum { LW_BOOK_ON_SHELF, LW_BOOK_HELD_BY_B } lw_book_owner_t;

#define LW_BOOK_MASK(step) ((uint16_t)(1u << (step)))
#define LW_BOOK_STANDING_ART (LW_BOOK_MASK(LW_BOOK_TAKE) | LW_BOOK_MASK(LW_BOOK_READ_STANDING) | LW_BOOK_MASK(LW_BOOK_PUT_BACK))
#define LW_BOOK_SEATED_ART (LW_BOOK_MASK(LW_BOOK_TAKE) | LW_BOOK_MASK(LW_BOOK_PUT_BACK) | LW_BOOK_MASK(LW_BOOK_WALK_TO_SEAT) | LW_BOOK_MASK(LW_BOOK_SIT_HOLDING) | LW_BOOK_MASK(LW_BOOK_READ_SEATED) | LW_BOOK_MASK(LW_BOOK_RISE_HOLDING) | LW_BOOK_MASK(LW_BOOK_WALK_TO_SHELF))

typedef struct {
    uint32_t scene_revision; /* resource/lighting/outfit identity; changes cancel this act */
    uint16_t approved_art; /* all exact actor/prop/wardrobe clips that are ready */
    bool visible_room;
} lw_book_context_t;

typedef struct {
    lw_book_step_t step;
    uint32_t token;
    lw_book_owner_t owner;
} lw_book_request_t;

typedef struct {
    lw_book_request_t request;
    uint32_t scene_revision;
    lw_book_mode_t mode;
} lw_book_interaction_t;

/* Only B (zero-based actor 1) can start at the shelf planner's BOOKS
 * destination. No clips means no state changes: let the planner rest/return. */
bool lw_book_offer(lw_book_interaction_t *book, lw_book_context_t ctx, unsigned actor,
                   const lw_resident_pose_t *pose, lw_book_mode_t mode);
/* A frame may call this before scheduling or displaying any requested clip.
 * On asset loss, nav, outfit or phase swap, discard the played overlay as
 * one unit; the regular scene owns the default book on its shelf. */
lw_book_request_t lw_book_request(lw_book_interaction_t *book, lw_book_context_t ctx);
/* Call only after the matching request played completely, not when enqueued
 * or when the nominal clip time expires during an I/O stall. For carry walks
 * the planner must also provide its actual arrival pose. A stale/wrong token,
 * actor or anchor cannot change the prop owner. */
bool lw_book_complete(lw_book_interaction_t *book, lw_book_context_t ctx, unsigned actor,
                      uint32_t token, lw_book_step_t step, const lw_resident_pose_t *arrival);
void lw_book_abort(lw_book_interaction_t *book);
