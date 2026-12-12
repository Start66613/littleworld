#include "lw_v6_reader_font.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef ESP_PLATFORM
#include "esp_heap_caps.h"
#endif

LV_FONT_DECLARE(lw_font_device_22);

enum {
    FONT_HEADER = 32,
    FONT_RECORD = 16,
    FONT_LIMIT = 2 * 1024 * 1024,
    FONT_MAX_GLYPHS = 22000,
    GLYPH_MAX_SIDE = 36
};

struct lw_v6_reader_font_data {
    lv_font_t font;
    uint32_t count;
    uint8_t *payload;
    const uint8_t *bitmap;
};

static uint32_t get_u32(const uint8_t *bytes)
{
    return (uint32_t)bytes[0] | (uint32_t)bytes[1] << 8 |
           (uint32_t)bytes[2] << 16 | (uint32_t)bytes[3] << 24;
}

static int16_t get_i16(const uint8_t *bytes)
{
    const uint16_t value = (uint16_t)((uint16_t)bytes[0] | (uint16_t)bytes[1] << 8);
    return (int16_t)(value >= 32768u ? (int32_t)value - 65536 : value);
}

static uint32_t crc32(const uint8_t *data, size_t size)
{
    static const uint32_t table[] = {
        0u, 0x1db71064u, 0x3b6e20c8u, 0x26d930acu, 0x76dc4190u, 0x6b6b51f4u,
        0x4db26158u, 0x5005713cu, 0xedb88320u, 0xf00f9344u, 0xd6d6a3e8u, 0xcb61b38cu,
        0x9b64c2b0u, 0x86d3d2d4u, 0xa00ae278u, 0xbdbdf21cu
    };
    uint32_t crc = UINT32_MAX;
    while (size--) {
        crc ^= *data++;
        crc = (crc >> 4) ^ table[crc & 15u];
        crc = (crc >> 4) ^ table[crc & 15u];
    }
    return ~crc;
}

static void *atlas_memory(size_t size)
{
#ifdef ESP_PLATFORM
    /* Keep the entire atlas out of DMA/internal RAM. */
    return heap_caps_malloc(size, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
#else
    return malloc(size);
#endif
}

static bool validate_records(const uint8_t *payload, uint32_t count, uint32_t bitmap_size)
{
    uint32_t previous = 0, next_offset = 0;
    for (uint32_t n = 0; n < count; ++n) {
        const uint8_t *record = payload + (size_t)n * FONT_RECORD;
        const uint32_t code = get_u32(record);
        const uint32_t offset = get_u32(record + 4);
        const unsigned width = record[8], height = record[9], advance = record[10];
        const unsigned size = (width * height + 3u) / 4u;
        const int16_t x = get_i16(record + 12), y = get_i16(record + 14);
        if (code <= previous || code > 0x10ffffu || (code >= 0xd800u && code <= 0xdfffu) ||
            offset != next_offset || width > GLYPH_MAX_SIDE || height > GLYPH_MAX_SIDE ||
            !!width != !!height || advance > 64u || record[11] != 0 ||
            x < -36 || x > 36 || y < -36 || y > 36 ||
            offset > bitmap_size || size > bitmap_size - offset) return false;
        previous = code;
        next_offset += size;
    }
    return next_offset == bitmap_size;
}

static bool glyph_description(const lv_font_t *font, lv_font_glyph_dsc_t *out,
                              uint32_t code, uint32_t following)
{
    (void)following;
    const lw_v6_reader_font_data_t *atlas = font->dsc;
    const bool tab = code == '\t';
    if (tab) code = ' ';
    uint32_t lo = 0, hi = atlas->count;
    while (lo < hi) {
        const uint32_t slot = lo + (hi - lo) / 2u;
        const uint8_t *record = atlas->payload + (size_t)slot * FONT_RECORD;
        const uint32_t value = get_u32(record);
        if (code < value) {
            hi = slot;
        } else if (code > value) {
            lo = slot + 1u;
        } else {
            out->adv_w = (uint16_t)(record[10] * (tab ? 4u : 1u));
            out->box_w = record[8];
            out->box_h = record[9];
            out->ofs_x = get_i16(record + 12);
            out->ofs_y = get_i16(record + 14);
            out->stride = 0;
            out->format = out->box_w && out->box_h ? LV_FONT_GLYPH_FORMAT_A2 : LV_FONT_GLYPH_FORMAT_NONE;
            out->is_placeholder = false;
            out->gid.index = slot;
            return true;
        }
    }
    return false;
}

static const void *glyph_bitmap(lv_font_glyph_dsc_t *glyph, lv_draw_buf_t *draw)
{
    const lw_v6_reader_font_data_t *atlas = glyph->resolved_font->dsc;
    if (glyph->gid.index >= atlas->count) return NULL;
    const uint8_t *record = atlas->payload + (size_t)glyph->gid.index * FONT_RECORD;
    const uint8_t *bits = atlas->bitmap + get_u32(record + 4);
    if (glyph->req_raw_bitmap) return bits;
    if (!draw || !draw->data || !glyph->box_w || !glyph->box_h) return NULL;

    const uint32_t stride = lv_draw_buf_width_to_stride(glyph->box_w, LV_COLOR_FORMAT_A8);
    if (stride < glyph->box_w || stride * glyph->box_h > draw->data_size) return NULL;
    size_t i = 0;
    for (unsigned row = 0; row < glyph->box_h; ++row) {
        uint8_t *dest = draw->data + row * stride;
        for (unsigned x = 0; x < glyph->box_w; ++x, ++i) {
            const unsigned shift = 6u - 2u * (i & 3u);
            dest[x] = (uint8_t)(((bits[i >> 2] >> shift) & 3u) * 85u);
        }
        memset(dest + glyph->box_w, 0, stride - glyph->box_w);
    }
    return draw;
}

lw_v6_reader_font_data_t *lw_v6_reader_font_load(const char *resource_root)
{
    if (!resource_root || !*resource_root) return NULL;
    char path[384];
    const int size = snprintf(path, sizeof(path), "%s/books/v6-font22.lwbf", resource_root);
    if (size <= 0 || (size_t)size >= sizeof(path)) return NULL;
    FILE *file = fopen(path, "rb");
    if (!file) return NULL;
    (void)setvbuf(file, NULL, _IONBF, 0);

    uint8_t header[FONT_HEADER];
    if (fread(header, 1, sizeof(header), file) != sizeof(header) || memcmp(header, "LWF6", 4) != 0) {
        (void)fclose(file);
        return NULL;
    }
    const uint32_t count = get_u32(header + 4);
    const uint32_t bitmap_size = get_u32(header + 8);
    const uint32_t checked = get_u32(header + 12);
    const uint32_t line_height = get_u32(header + 16);
    const uint32_t descent = get_u32(header + 20);
    if (!count || count > FONT_MAX_GLYPHS || bitmap_size > FONT_LIMIT ||
        count * FONT_RECORD > FONT_LIMIT - bitmap_size ||
        line_height < 20 || line_height > 40 || descent >= line_height ||
        get_u32(header + 24) != 22 || get_u32(header + 28) != 0) {
        (void)fclose(file);
        return NULL;
    }
    const size_t bytes = count * FONT_RECORD + bitmap_size;
    lw_v6_reader_font_data_t *atlas = atlas_memory(sizeof(*atlas) + bytes);
    if (!atlas) {
        (void)fclose(file);
        return NULL;
    }
    uint8_t *payload = (uint8_t *)(atlas + 1);
    /* Chunked stdio avoids requesting an equally large internal bounce buffer. */
    size_t at = 0;
    while (at < bytes) {
        const size_t chunk = bytes - at > 4096u ? 4096u : bytes - at;
        if (fread(payload + at, 1, chunk, file) != chunk) break;
        at += chunk;
    }
    const bool loaded = at == bytes && fgetc(file) == EOF && !ferror(file);
    (void)fclose(file);
    if (!loaded || crc32(payload, bytes) != checked || !validate_records(payload, count, bitmap_size)) {
        free(atlas);
        return NULL;
    }
    *atlas = (lw_v6_reader_font_data_t){
        .font = {
            .get_glyph_dsc = glyph_description,
            .get_glyph_bitmap = glyph_bitmap,
            .line_height = (int32_t)line_height,
            .base_line = (int32_t)descent,
            .dsc = atlas,
            .fallback = &lw_font_device_22
        },
        .count = count,
        .payload = payload,
        .bitmap = payload + count * FONT_RECORD
    };
    return atlas;
}

void lw_v6_reader_font_free(lw_v6_reader_font_data_t *font)
{
    free(font);
}

const lv_font_t *lw_v6_reader_font_view(lw_v6_reader_font_data_t *font)
{
    return font ? &font->font : &lw_font_device_22;
}
