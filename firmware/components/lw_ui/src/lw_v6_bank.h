/* V6 resident cels. An immutable validated TF bank, with no mutable frame cache.
 * SPDX-License-Identifier: MIT */
#pragma once
#include <stdbool.h>
#include <stdint.h>
#include <stddef.h>

typedef enum {
    LW_CEL_IDLE, LW_CEL_RISE, LW_CEL_DOWN, LW_CEL_LEFT, LW_CEL_RIGHT, LW_CEL_UP,
    LW_CEL_DOWN_LEFT, LW_CEL_DOWN_RIGHT, LW_CEL_UP_LEFT, LW_CEL_UP_RIGHT,
    LW_CEL_TAKE, LW_CEL_READ, LW_CEL_PUT, LW_CEL_CAT, LW_CEL_SPINE, LW_CEL_COUNT
} lw_cel_kind_t;

enum { LW_CEL_MAX_BYTES = 224 * 240 * 3, LW_BANK_MAX_BYTES = 5 * 1024 * 1024 };

typedef struct {
    uint16_t w, h, ax, ay, count, ms;
    const uint8_t *block;
    uint32_t size;
} lw_cel_clip_t;
typedef struct {
    lw_cel_clip_t clips[2][LW_CEL_COUNT];
    uint8_t *memory;
    uint32_t bytes, crc;
} lw_cel_bank_t;

/* Decode a single independent raw LZ4 block. No allocation on the LVGL thread. */
bool lw_cel_expand(uint8_t *dst, size_t capacity, const uint8_t *src, size_t bytes);
bool lw_cel_frame(const lw_cel_clip_t *clip, unsigned i, uint8_t *dst, size_t size);
bool lw_cel_bank_open(lw_cel_bank_t *bank, const char *root);
void lw_cel_bank_close(lw_cel_bank_t *bank);
uint32_t lw_v6_crc(const void *data, size_t bytes);
void *lw_v6_space_alloc(size_t bytes);
