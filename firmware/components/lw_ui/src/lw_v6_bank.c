#include "r5_tiles.h"
/* TF motion bank. All offsets point inside a length-checked, CRC-bound file.
 * SPDX-License-Identifier: MIT */
#include "lw_v6_bank.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef ESP_PLATFORM
#include "esp_heap_caps.h"
#include "esp_rom_crc.h"
#else
#include "lw/lw_state.h"
#endif

void *lw_v6_space_alloc(size_t bytes)
{
#ifdef ESP_PLATFORM
    return heap_caps_malloc(bytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
#else
    return malloc(bytes);
#endif
}

uint32_t lw_v6_crc(const void *data, size_t bytes)
{
#ifdef ESP_PLATFORM
    return esp_rom_crc32_le(0, (const uint8_t *)data, (uint32_t)bytes);
#else
    return lw_crc32((const uint8_t *)data, bytes);
#endif
}

static uint16_t get16(const uint8_t *p)
{
    return (uint16_t)(p[0] | ((unsigned)p[1] << 8));
}

static uint32_t get32(const uint8_t *p)
{
    return get16(p) | ((uint32_t)get16(p + 2) << 16);
}

static bool extend(const uint8_t *data, size_t bytes, size_t *at, size_t *length)
{
    unsigned b;
    do {
        if (*at >= bytes) return false;
        b = data[(*at)++];
        if (*length > LW_CEL_MAX_BYTES - b) return false;
        *length += b;
    } while (b == 255u);
    return true;
}

bool lw_cel_expand(uint8_t *dst, size_t capacity, const uint8_t *src, size_t bytes)
{
    if (!dst || !src || !bytes || !capacity || capacity > LW_CEL_MAX_BYTES) return false;
    size_t i = 0, j = 0;
    while (i < bytes) {
        const unsigned token = src[i++];
        size_t n = token >> 4;
        if (n == 15 && !extend(src, bytes, &i, &n)) return false;
        if (n > bytes - i || n > capacity - j) return false;
        memcpy(dst + j, src + i, n);
        i += n;
        j += n;
        if (i == bytes) return j == capacity;
        if (bytes - i < 2) return false;
        const size_t back = get16(src + i);
        i += 2;
        if (!back || back > j) return false;
        n = token & 15;
        if (n == 15 && !extend(src, bytes, &i, &n)) return false;
        n += 4;
        if (n > capacity - j) return false;
        if (back == 1) memset(dst + j, dst[j - 1], n);
        else if (back >= n) memcpy(dst + j, dst + j - back, n);
        else {
            for (size_t k = 0; k < n; ++k) dst[j + k] = dst[j + k - back];
        }
        j += n;
    }
    return false;
}

bool lw_cel_frame(const lw_cel_clip_t *clip, unsigned i, uint8_t *dst, size_t size)
{
    if (!clip || !clip->block || i >= clip->count || clip->size < (clip->count + 1u) * 4u)
        return false;
    const uint32_t a = get32(clip->block + 4u * i);
    const uint32_t b = get32(clip->block + 4u * i + 4u);
    const size_t bytes = (size_t)clip->w * clip->h * 3u;
    return bytes <= size && a >= (clip->count + 1u) * 4u && b > a && b <= clip->size &&
           lw_cel_expand(dst, bytes, clip->block + a, b - a);
}

static bool parse(lw_cel_bank_t *bank)
{
    const uint8_t *p = bank->memory;
    const unsigned count = get16(p + 6);
    size_t offset = 16u + count * 24u;
    if (memcmp(p, "L6A1", 4) || get16(p + 4) != 1 || !count || count > LW_CEL_COUNT * 2 ||
        get32(p + 8) != bank->bytes || offset > bank->bytes) return false;
    bank->crc = lw_v6_crc(p + 16, bank->bytes - 16u);
    if (bank->crc != get32(p + 12)) return false;
    p += 16;
    for (unsigned i = 0; i < count; ++i, p += 24) {
        if (p[0] > 1 || p[1] >= LW_CEL_COUNT || get16(p + 22) || get32(p + 14) != offset)
            return false;
        lw_cel_clip_t *c = &bank->clips[p[0]][p[1]];
        if (c->block) return false;
        *c = (lw_cel_clip_t){get16(p + 2), get16(p + 4), get16(p + 6), get16(p + 8),
                              get16(p + 10), get16(p + 12), bank->memory + offset, get32(p + 18)};
        if (c->w < 2 || c->w > 224 || (c->w & 1) || !c->h || c->h > 240 ||
            c->ax >= c->w || c->ay > c->h || !c->count || c->count > 32 ||
            c->ms < 32 || c->ms > 500 || c->size > bank->bytes - offset ||
            c->size < (c->count + 1u) * 4u) return false;
        uint32_t prev = get32(c->block);
        if (prev != (c->count + 1u) * 4u) return false;
        for (unsigned j = 1; j <= c->count; ++j) {
            const uint32_t next = get32(c->block + j * 4u);
            if (next <= prev || next > c->size) return false;
            prev = next;
        }
        if (prev != c->size) return false;
        offset += c->size;
    }
    for (unsigned a = 0; a < 2; ++a) {
        for (unsigned k = LW_CEL_IDLE; k <= LW_CEL_UP; ++k)
            if (bank->clips[a][k].count < (k == LW_CEL_IDLE ? 1u : 4u)) return false;
    }
    return offset == bank->bytes;
}

void lw_cel_bank_close(lw_cel_bank_t *bank)
{
    if (!bank) return;
    r5_close_side(bank);
    free(bank->memory);
    memset(bank, 0, sizeof(*bank));
}

bool lw_cel_bank_open(lw_cel_bank_t *bank, const char *root)
{
    if (!root || !*root || !bank || bank->memory) return false;
    char path[360];
    int n = snprintf(path, sizeof(path), "%s/life/actors.lwa6", root);
    if (n <= 0 || n >= (int)sizeof(path)) return false;
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    const long bytes = fseek(f, 0, SEEK_END) == 0 ? ftell(f) : -1;
    bool ok = bytes >= 16 && bytes <= LW_BANK_MAX_BYTES && fseek(f, 0, SEEK_SET) == 0;
    if (ok) {
        bank->bytes = (uint32_t)bytes;
        bank->memory = lw_v6_space_alloc(bank->bytes);
        ok = bank->memory && fread(bank->memory, 1, bank->bytes, f) == bank->bytes;
    }
    if (fclose(f) != 0 || !ok || !parse(bank)) {
        lw_cel_bank_close(bank);
        return false;
    }
    (void)r5_open_side(bank,root);
    return true;
}
