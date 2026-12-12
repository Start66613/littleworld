/* Stream CRC-checked native scenes into one owned allocation. SPDX-License-Identifier: MIT */
#include "lw_v6_rooms_assets.h"
#include "lw_path.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { HEADER_BYTES = 16, READ_BLOCK = 16 * 1024, GAIN_ONE = 256 };

static uint16_t read_le16(const uint8_t *source)
{
    return (uint16_t)(source[0] | (uint16_t)source[1] << 8);
}

static uint32_t read_le32(const uint8_t *source)
{
    return (uint32_t)source[0] | ((uint32_t)source[1] << 8) |
           ((uint32_t)source[2] << 16) | ((uint32_t)source[3] << 24);
}

static uint32_t crc32_block(uint32_t crc, const uint8_t *bytes, size_t length)
{
    static const uint32_t table[16] = {
        0x00000000u, 0x1db71064u, 0x3b6e20c8u, 0x26d930acu,
        0x76dc4190u, 0x6b6b51f4u, 0x4db26158u, 0x5005713cu,
        0xedb88320u, 0xf00f9344u, 0xd6d6a3e8u, 0xcb61b38cu,
        0x9b64c2b0u, 0x86d3d2d4u, 0xa00ae278u, 0xbdbdf21cu,
    };
    while (length--) {
        crc ^= *bytes++;
        crc = (crc >> 4) ^ table[crc & 15u];
        crc = (crc >> 4) ^ table[crc & 15u];
    }
    return crc;
}

static const char *scene_relative(lw_v6_room_asset_key_t key)
{
    static const char *const kitchen[] = {
        "rooms/kitchen-day.lwrm", "rooms/kitchen-dusk.lwrm", "rooms/kitchen-night.lwrm"
    };
    if ((unsigned)key.profile >= sizeof(kitchen) / sizeof(kitchen[0])) return NULL;
    if (key.room == LW_V6_SPACE_KITCHEN) return kitchen[key.profile];
    if (key.room == LW_V6_SPACE_BEDROOM) return "rooms/bedroom.lwrm";
    return NULL;
}

bool lw_v6_room_asset_key_equal(lw_v6_room_asset_key_t a, lw_v6_room_asset_key_t b)
{
    return a.room == b.room && a.profile == b.profile && a.lamp_on == b.lamp_on;
}

lw_v6_room_asset_key_t lw_v6_room_asset_key(lw_v6_space_t room, const lw_v6_room_lighting_t *light)
{
    lw_v6_room_asset_key_t key = {.room = room, .profile = LW_V6_ROOM_DAY, .lamp_on = true};
    if (light == NULL) return key;
    key.lamp_on = light->lamp_on;
    if (light->daylight < 73u) key.profile = LW_V6_ROOM_NIGHT;
    else if (light->daylight < 171u || light->dusk >= 124u) key.profile = LW_V6_ROOM_DUSK;
    return key;
}

uint8_t lw_v6_room_weather_shade(lw_weather_kind_t weather)
{
    switch (weather) {
    case LW_WEATHER_CLOUDY: return 14;
    case LW_WEATHER_FOG: return 21;
    case LW_WEATHER_RAIN: return 27;
    case LW_WEATHER_SNOW: return 14;
    case LW_WEATHER_STORM: return 41;
    default: return 0;
    }
}

bool lw_v6_room_light_values(lw_v6_space_t room, const lw_v6_room_lighting_t *lighting,
                             lw_light_scene_t *out)
{
    if (lighting == NULL || out == NULL ||
        (room != LW_V6_SPACE_KITCHEN && room != LW_V6_SPACE_BEDROOM)) return false;
    const bool bedroom = room == LW_V6_SPACE_BEDROOM;
    const unsigned weather = lw_v6_room_weather_shade(lighting->weather);
    const unsigned day = lighting->daylight;
    const unsigned twilight = lighting->dusk;
    *out = (lw_light_scene_t) {
        .ambient_r = (uint16_t)(115u + day * 108u / 255u + twilight * 20u / 255u - weather / 2u),
        .ambient_g = (uint16_t)(120u + day * 103u / 255u + twilight * 9u / 255u - weather / 3u),
        .ambient_b = (uint16_t)(155u + day * 65u / 255u - weather / 5u),
        .lamp = {
            {.x = bedroom ? 600 : 628, .y = bedroom ? 158 : 149, .depth = 195,
             .radius = bedroom ? 395 : 448,
             .intensity = (uint16_t)(102u + (255u - day) * 104u / 255u), .r = 255, .g = 158, .b = 102},
            {.x = bedroom ? 638 : 650, .y = bedroom ? 307 : 468, .depth = 110,
             .radius = bedroom ? 152 : 196,
             .intensity = (uint16_t)(30u + (255u - day) * 33u / 255u), .r = 245, .g = 168, .b = 109},
        },
        .lamp_count = lighting->lamp_on ? 2u : 0u
    };
    return true;
}

/* Squared falloff. Splitting X and Y into inexpensive axis weights allows a
 * room plate to be transformed in place with a small worker task stack. */
static unsigned axis_glow(unsigned x, int center, int radius)
{
    const int distance = abs((int)x - center);
    if (distance >= radius) return 0;
    const int fraction = GAIN_ONE - distance * GAIN_ONE / radius;
    return (unsigned)(fraction * (2 * GAIN_ONE - fraction) / GAIN_ONE);
}

static unsigned glow(unsigned x, int center, int radius, unsigned vertical)
{
    if (vertical == 0) return 0;
    return (axis_glow(x, center, radius) * vertical) >> 8;
}

static unsigned larger(unsigned a, unsigned b) { return a > b ? a : b; }

static bool shade_picture(uint8_t *bytes, lw_v6_room_asset_key_t key,
                          lw_v6_rooms_canceled_fn canceled, void *user)
{
    if (key.lamp_on && (key.room == LW_V6_SPACE_KITCHEN || key.profile == LW_V6_ROOM_DAY)) return true;
    const bool bedroom = key.room == LW_V6_SPACE_BEDROOM;
    static const unsigned ambient[3][3] = {
        {256, 256, 256}, {197, 180, 182}, {114, 117, 156}
    };
    /* Historical bedroom has one authored plate with practical lights on.
     * Only its exposure changes. Kitchen's three authored plates stay exact
     * when the lamp is on. Turning it off attenuates the baked warm spots. */
    for (unsigned y = 0; y < LW_V6_ROOM_HEIGHT; ++y) {
        if ((y & 15u) == 0u && canceled && canceled(user)) return false;
        const unsigned lamp_y = axis_glow(y, bedroom ? 220 : 228, bedroom ? 248 : 252);
        const unsigned bounce_y = axis_glow(y, bedroom ? 342 : 473, bedroom ? 145 : 138);
        const unsigned yard_y = bedroom ? axis_glow(y, 189, 92) : 0;
        for (unsigned x = 0; x < LW_V6_ROOM_WIDTH; ++x) {
            const unsigned lamp = glow(x, bedroom ? 604 : 627, bedroom ? 182 : 234, lamp_y);
            const unsigned bounce = glow(x, bedroom ? 625 : 673, bedroom ? 179 : 271, bounce_y);
            unsigned r_gain, g_gain, b_gain;
            if (bedroom && key.profile != LW_V6_ROOM_DAY) {
                const unsigned local = key.lamp_on ? larger(lamp, bounce * 3u / 4u) : 0u;
                const unsigned yard = glow(x, 942, 75, yard_y) / 3u;
                const unsigned light = larger(local, yard);
                const unsigned *ambient_rgb = ambient[key.profile];
                r_gain = ambient_rgb[0] + ((251u - ambient_rgb[0]) * light >> 8);
                g_gain = ambient_rgb[1] + ((216u - ambient_rgb[1]) * light >> 8);
                b_gain = ambient_rgb[2] + ((193u - ambient_rgb[2]) * light >> 8);
            } else {
                const unsigned light = larger(lamp, bounce);
                const unsigned strength = key.profile == LW_V6_ROOM_NIGHT ? 152u :
                                          key.profile == LW_V6_ROOM_DUSK ? 112u : 67u;
                r_gain = 256u - (strength * light >> 8);
                g_gain = 256u - (strength * light * 3u >> 10);
                b_gain = 256u - (strength * light >> 10);
            }
            uint8_t *pixel = bytes + 2u * (y * LW_V6_ROOM_WIDTH + x);
            const unsigned before = read_le16(pixel);
            const unsigned r = (((before >> 11) & 31u) * r_gain + 128u) >> 8;
            const unsigned g = (((before >> 5) & 63u) * g_gain + 128u) >> 8;
            const unsigned b = ((before & 31u) * b_gain + 128u) >> 8;
            const unsigned after = (r << 11) | (g << 5) | b;
            pixel[0] = (uint8_t)after;
            pixel[1] = (uint8_t)(after >> 8);
        }
    }
    return true;
}

/* Trace only opaque pixels inside the existing tabletop, apron and legs.
 * The crop borrows its colors from the exact active scene phase. */
bool lw_v6_room_asset_table_alpha(unsigned local_x, unsigned local_y)
{
    if (local_x >= LW_V6_ROOM_TABLE_W || local_y >= LW_V6_ROOM_TABLE_H) return false;
    const unsigned x = local_x + LW_V6_ROOM_TABLE_X;
    const unsigned y = local_y + LW_V6_ROOM_TABLE_Y;
    if (y >= 441 && y < 475) {
        const unsigned t = y - 441u;
        return x >= 579u - t * 19u / 34u && x <= 826u + t * 27u / 34u;
    }
    if (y >= 475 && y <= 483) return x >= 560 && x <= 853;
    if (y >= 484 && y <= 489) return x >= 571 && x <= 839;
    if (y >= 490 && y <= 559) return (x >= 570 && x <= 579) || (x >= 832 && x <= 842);
    return false;
}

static void table_extract(const uint8_t *source, uint8_t *out)
{
    const unsigned count = LW_V6_ROOM_TABLE_W * LW_V6_ROOM_TABLE_H;
    uint8_t *alpha = out + count * 2u;
    for (unsigned row = 0; row < LW_V6_ROOM_TABLE_H; ++row) {
        const unsigned offset = (LW_V6_ROOM_TABLE_Y + row) * LW_V6_ROOM_WIDTH + LW_V6_ROOM_TABLE_X;
        memcpy(out + row * LW_V6_ROOM_TABLE_W * 2u, source + offset * 2u,
               LW_V6_ROOM_TABLE_W * 2u);
        for (unsigned col = 0; col < LW_V6_ROOM_TABLE_W; ++col)
            alpha[row * LW_V6_ROOM_TABLE_W + col] = lw_v6_room_asset_table_alpha(col, row) ? 255u : 0u;
    }
}

void lw_v6_room_asset_free(lw_v6_room_pixels_t *pixels)
{
    if (pixels == NULL) return;
    free(pixels->base);
    free(pixels->table);
    *pixels = (lw_v6_room_pixels_t){0};
}

lw_v6_room_load_t lw_v6_room_asset_read(const char *root, lw_v6_room_asset_key_t key,
                                       lw_v6_rooms_alloc_fn alloc, lw_v6_rooms_canceled_fn canceled,
                                       void *user, lw_v6_room_pixels_t *out)
{
    if (out == NULL || alloc == NULL) return LW_V6_ROOM_LOAD_INVALID;
    *out = (lw_v6_room_pixels_t){0};
    const char *relative = scene_relative(key);
    char path[384];
    if (relative == NULL || !lw_path_join(path, sizeof(path), root, relative))
        return LW_V6_ROOM_LOAD_INVALID;

    FILE *file = fopen(path, "rb");
    if (file == NULL) return errno == ENOENT || errno == ENOTDIR ? LW_V6_ROOM_LOAD_MISSING : LW_V6_ROOM_LOAD_IO;
    uint8_t header[HEADER_BYTES];
    lw_v6_room_load_t result = LW_V6_ROOM_LOAD_INVALID;
    if (fread(header, 1, sizeof(header), file) != sizeof(header)) {
        if (ferror(file)) result = LW_V6_ROOM_LOAD_IO;
        goto close;
    }
    if (memcmp(header, "LRM1", 4) != 0 || read_le16(header + 4) != LW_V6_ROOM_WIDTH ||
        read_le16(header + 6) != LW_V6_ROOM_HEIGHT || read_le32(header + 8) != LW_V6_ROOM_BITMAP_BYTES)
        goto close;

    if (canceled && canceled(user)) { result = LW_V6_ROOM_LOAD_IDLE; goto close; }
    out->base = alloc(LW_V6_ROOM_BITMAP_BYTES);
    if (out->base == NULL) { result = LW_V6_ROOM_LOAD_MEMORY; goto close; }

    uint32_t crc = UINT32_MAX;
    for (size_t at = 0; at < LW_V6_ROOM_BITMAP_BYTES;) {
        if (canceled && canceled(user)) { result = LW_V6_ROOM_LOAD_IDLE; goto close; }
        const size_t left = LW_V6_ROOM_BITMAP_BYTES - at;
        const size_t block = left < READ_BLOCK ? left : READ_BLOCK;
        if (fread(out->base + at, 1, block, file) != block) {
            if (ferror(file)) result = LW_V6_ROOM_LOAD_IO;
            goto close;
        }
        crc = crc32_block(crc, out->base + at, block);
        at += block;
    }
    if (fgetc(file) != EOF || (crc ^ UINT32_MAX) != read_le32(header + 12)) goto close;
    if (ferror(file)) { result = LW_V6_ROOM_LOAD_IO; goto close; }
    result = LW_V6_ROOM_LOAD_READY;

close:
    (void)fclose(file);
    if (result == LW_V6_ROOM_LOAD_READY && !shade_picture(out->base, key, canceled, user))
        result = LW_V6_ROOM_LOAD_IDLE;
    if (result == LW_V6_ROOM_LOAD_READY && key.room == LW_V6_SPACE_KITCHEN) {
        out->table = alloc(LW_V6_ROOM_TABLE_BYTES);
        if (out->table) table_extract(out->base, out->table);
        /* The rear actor layer is unsafe without its occluder. */
        else result = LW_V6_ROOM_LOAD_MEMORY;
    }
    if (result != LW_V6_ROOM_LOAD_READY) lw_v6_room_asset_free(out);
    else out->key = key;
    return result;
}
