/* SPDX-License-Identifier: MIT */
#include "lw_lwfa.h"

#include <assert.h>
#include <stdio.h>

int main(void)
{
    enum { TOTAL = 60 };
    uint8_t pack[TOTAL] = {
        'L','W','F','A','0','0','0','1', 1,0, 1,0, TOTAL,0,0,0,
        'c','a','t','.','w','a','l','k',0,0,0,0,
        2,0, 2,0, 1,0, 1,0, 1,0, 1,0, 80,0, 0,0, 48,0,0,0
    };
    lwfa_header_t info;
    assert(lwfa_header(pack, sizeof(pack), sizeof(pack), 48, &info) == LWFA_OK);
    assert(lwfa_header(pack, LWFA_HEADER_BYTES, 0, 48, &info) == LWFA_OK);
    assert(info.records == 1 && info.length == TOTAL && info.first_frame == 48);
    assert(lwfa_header(pack, 10, 0, 48, &info) == LWFA_TRUNCATED);
    assert(lwfa_header(pack, sizeof(pack), TOTAL - 1, 48, &info) == LWFA_TRUNCATED);
    assert(lwfa_header(pack, sizeof(pack), TOTAL, 0, &info) == LWFA_RECORD_COUNT);
    assert(lwfa_record_find(pack + LWFA_HEADER_BYTES, 31, 1, "cat.walk") == NULL);
    assert(lwfa_record_find(pack + LWFA_HEADER_BYTES, 32, 1, "cat") == NULL);
    const uint8_t *raw = lwfa_record_find(pack + LWFA_HEADER_BYTES, 32, 1, "cat.walk");
    assert(raw != NULL);
    lwfa_record_t clip = lwfa_record_read(raw);
    assert(clip.frames == 2 && clip.width == 2 && clip.height == 1);
    assert(clip.anchor_x == 1 && clip.anchor_y == 1 && clip.duration == 80 && clip.loop == 1);
    uint32_t bytes = 0;
    assert(lwfa_frame_span(info, clip, &bytes) == LWFA_OK && bytes == 6);
    clip.offset = 47;
    assert(lwfa_frame_span(info, clip, &bytes) == LWFA_OFFSET);
    clip.offset = 49;
    assert(lwfa_frame_span(info, clip, &bytes) == LWFA_TRUNCATED);
    clip.offset = 48;
    clip.frames = UINT16_MAX;
    clip.height = UINT16_MAX;
    clip.width = UINT16_MAX;
    assert(lwfa_frame_span(info, clip, &bytes) == LWFA_TRUNCATED);
    pack[8] = 2;
    assert(lwfa_header(pack, sizeof(pack), TOTAL, 48, &info) == LWFA_MAGIC);
    puts("LWFA wire-format and bounds checks passed");
}
