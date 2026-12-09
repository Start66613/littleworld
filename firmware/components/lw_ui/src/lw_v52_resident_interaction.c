/* A book is only transferred on a genuine completed pickup/replacement.
 * SPDX-License-Identifier: MIT */
#include "lw_v52_resident_interaction.h"

enum { BOOK_ACTOR = 1, SHELF_X = 804, SHELF_Y = 418, SOFA_EDGE_X = 575, SOFA_EDGE_Y = 389, ARRIVAL_TOLERANCE = 4 };

static uint16_t required(lw_book_mode_t mode)
{
    return mode == LW_BOOK_STANDING ? LW_BOOK_STANDING_ART :
           mode == LW_BOOK_SEATED ? LW_BOOK_SEATED_ART : 0;
}

static bool can_play(lw_book_context_t ctx, lw_book_mode_t mode)
{
    const uint16_t arts = required(mode);
    return ctx.visible_room && arts != 0 && (ctx.approved_art & arts) == arts;
}

static bool pose_at(const lw_resident_pose_t *pose, lw_resident_phase_t phase,
                    lw_resident_facing_t facing, int x, int y)
{
    if (!pose || pose->activity != LW_RESIDENT_BOOKS || pose->phase != phase || pose->facing != facing)
        return false;
    const int dx = pose->feet.x - x, dy = pose->feet.y - y;
    return dx >= -ARRIVAL_TOLERANCE && dx <= ARRIVAL_TOLERANCE &&
           dy >= -ARRIVAL_TOLERANCE && dy <= ARRIVAL_TOLERANCE;
}

static bool shelf(const lw_resident_pose_t *pose)
{
    return pose_at(pose, LW_RESIDENT_ACTIVITY, LW_RESIDENT_UP, SHELF_X, SHELF_Y);
}

void lw_book_abort(lw_book_interaction_t *book)
{
    book->request.step = LW_BOOK_NONE;
    book->request.owner = LW_BOOK_ON_SHELF;
    book->scene_revision = 0;
    /* Keep the monotonic token so callbacks from a deleted clip stay stale. */
}

static bool schedule(lw_book_interaction_t *book, lw_book_step_t step)
{
    if (book->request.token == UINT32_MAX) {
        lw_book_abort(book);
        return false;
    }
    ++book->request.token;
    book->request.step = step;
    return true;
}

bool lw_book_offer(lw_book_interaction_t *book, lw_book_context_t ctx, unsigned actor,
                   const lw_resident_pose_t *pose, lw_book_mode_t mode)
{
    (void)lw_book_request(book, ctx);
    if (book->request.step != LW_BOOK_NONE || actor != BOOK_ACTOR ||
        !can_play(ctx, mode) || !shelf(pose)) return false;
    book->scene_revision = ctx.scene_revision;
    book->mode = mode;
    return schedule(book, LW_BOOK_TAKE);
}

lw_book_request_t lw_book_request(lw_book_interaction_t *book, lw_book_context_t ctx)
{
    if (book->request.step != LW_BOOK_NONE &&
        (book->scene_revision != ctx.scene_revision || !can_play(ctx, book->mode)))
        lw_book_abort(book);
    return book->request;
}

bool lw_book_complete(lw_book_interaction_t *book, lw_book_context_t ctx, unsigned actor,
                      uint32_t token, lw_book_step_t step, const lw_resident_pose_t *arrival)
{
    const lw_book_request_t now = lw_book_request(book, ctx);
    if (actor != BOOK_ACTOR || now.step != step || now.token != token) return false;
    switch (step) {
        case LW_BOOK_TAKE:
            book->request.owner = LW_BOOK_HELD_BY_B;
            return schedule(book, book->mode == LW_BOOK_STANDING ? LW_BOOK_READ_STANDING : LW_BOOK_WALK_TO_SEAT);
        case LW_BOOK_READ_STANDING:
            return schedule(book, LW_BOOK_PUT_BACK);
        case LW_BOOK_WALK_TO_SEAT:
            return pose_at(arrival, LW_RESIDENT_SIT, LW_RESIDENT_DOWN, SOFA_EDGE_X, SOFA_EDGE_Y) &&
                   schedule(book, LW_BOOK_SIT_HOLDING);
        case LW_BOOK_SIT_HOLDING:
            return schedule(book, LW_BOOK_READ_SEATED);
        case LW_BOOK_READ_SEATED:
            return schedule(book, LW_BOOK_RISE_HOLDING);
        case LW_BOOK_RISE_HOLDING:
            return schedule(book, LW_BOOK_WALK_TO_SHELF);
        case LW_BOOK_WALK_TO_SHELF:
            return shelf(arrival) && schedule(book, LW_BOOK_PUT_BACK);
        case LW_BOOK_PUT_BACK:
            lw_book_abort(book);
            return true;
        default:
            return false;
    }
}
