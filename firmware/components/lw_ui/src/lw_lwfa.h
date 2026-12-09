/* Shared wire-format validation for embedded and streamed LWFA0001 packs.
 * Clip limits and I/O lifetimes still belong to each consumer. SPDX-License-Identifier: MIT */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

enum { LWFA_HEADER_BYTES = 16, LWFA_RECORD_BYTES = 32, LWFA_NAME_BYTES = 12 };
typedef enum {
    LWFA_OK, LWFA_MAGIC, LWFA_RECORD_COUNT, LWFA_OFFSET, LWFA_TRUNCATED
} lwfa_status_t;
typedef struct {
    unsigned records;
    uint32_t length, first_frame;
} lwfa_header_t;
typedef struct {
    unsigned frames, width, height;
    int anchor_x, anchor_y;
    unsigned loop, duration;
    uint32_t offset;
} lwfa_record_t;

static inline unsigned lwfa_u16(const uint8_t *p)
{
    return p[0] | (unsigned)p[1] << 8;
}

static inline uint32_t lwfa_u32(const uint8_t *p)
{
    return (uint32_t)lwfa_u16(p) | (uint32_t)lwfa_u16(p + 2) << 16;
}

static inline int lwfa_anchor(const uint8_t *p)
{
    const int value = (int)lwfa_u16(p);
    return value >= 32768 ? value - 65536 : value;
}

/* Passing zero for expected_size allows header-only reads; callers must
 * still enforce an appropriate cap and use exact-length payload reads. */
static inline lwfa_status_t lwfa_header(const uint8_t *p, size_t available, size_t expected_size,
                                        unsigned max_records, lwfa_header_t *out)
{
    if (!p || !out || available < LWFA_HEADER_BYTES) return LWFA_TRUNCATED;
    if (memcmp(p, "LWFA0001", 8) != 0 || lwfa_u16(p + 8) != 1) return LWFA_MAGIC;
    const uint32_t length = lwfa_u32(p + 12);
    if (expected_size && length != expected_size) return LWFA_TRUNCATED;
    const unsigned records = lwfa_u16(p + 10);
    if (records == 0 || records > max_records) return LWFA_RECORD_COUNT;
    const uint32_t first = LWFA_HEADER_BYTES + (uint32_t)records * LWFA_RECORD_BYTES;
    if (first > length) return LWFA_TRUNCATED;
    *out = (lwfa_header_t){records, length, first};
    return LWFA_OK;
}

static inline const uint8_t *lwfa_record_find(const uint8_t *table, size_t available,
                                              unsigned count, const char *name)
{
    if (!table || !name || count > available / LWFA_RECORD_BYTES) return NULL;
    const size_t n = strlen(name);
    if (n == 0 || n > LWFA_NAME_BYTES) return NULL;
    for (unsigned i = 0; i < count; ++i) {
        const uint8_t *record = table + (size_t)i * LWFA_RECORD_BYTES;
        if (memcmp(record, name, n) == 0 && (n == LWFA_NAME_BYTES || record[n] == 0))
            return record;
    }
    return NULL;
}

static inline lwfa_record_t lwfa_record_read(const uint8_t *p)
{
    return (lwfa_record_t){lwfa_u16(p + 12), lwfa_u16(p + 14), lwfa_u16(p + 16),
                           lwfa_anchor(p + 18), lwfa_anchor(p + 20), p[22],
                           lwfa_u16(p + 24), lwfa_u32(p + 28)};
}

static inline lwfa_status_t lwfa_frame_span(lwfa_header_t h, lwfa_record_t r, uint32_t *frame_bytes)
{
    if (r.offset < h.first_frame) return LWFA_OFFSET;
    const uint64_t bytes = (uint64_t)r.width * r.height * 3u;
    if (!frame_bytes || !bytes || !r.frames || r.offset > h.length ||
        bytes > (h.length - r.offset) / r.frames) return LWFA_TRUNCATED;
    *frame_bytes = (uint32_t)bytes;
    return LWFA_OK;
}
