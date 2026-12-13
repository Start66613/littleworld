#include "r5_tiles.h"
/* Little World sprite lighting. SPDX-License-Identifier: MIT */
#include "lw_v52_lighting.h"

#include <string.h>

enum { TILE = 8, MAX_SIDE = 512, MAX_GAIN = 1024, MAX_REACH = 2048 };
typedef struct { int x, y, z, fall; } ray_t;

static int clip(int a, int min, int max)
{
    return a < min ? min : a > max ? max : a;
}

static unsigned root_u32(uint32_t n)
{
    uint32_t bit = UINT32_C(1) << 30, out = 0;
    while (bit > n) bit >>= 2;
    for (; bit; bit >>= 2) {
        if (n >= out + bit) { n -= out + bit; out = (out >> 1) + bit; }
        else out >>= 1;
    }
    return out;
}

static ray_t ray(const lw_light_point_t *p, int x, int y)
{
    const int radius = clip(p->radius, 0, MAX_REACH);
    const int dx = (int)p->x - x, dy = y - (int)p->y; /* world screen Y is down */
    if (p->intensity == 0 || radius == 0 || dx <= -radius || dx >= radius ||
        dy <= -radius || dy >= radius) return (ray_t){0, 0, 127, 0};
    const int distance2 = dx * dx + dy * dy, radius2 = radius * radius;
    if (distance2 >= radius2) return (ray_t){0, 0, 127, 0};
    const int depth = clip(p->depth, 1, MAX_REACH);
    const int len = (int)root_u32((uint32_t)(distance2 + depth * depth));
    /* Soft cutoff for a finite light pool, with inverse-square attenuation
     * normalized to the on-axis irradiance of each fixture. */
    const uint32_t taper = (uint32_t)(radius2 - distance2) * 256u / (unsigned)radius2;
    const uint32_t reference2 = (uint32_t)(radius2 / 3 + depth * depth);
    const uint32_t fall = (uint32_t)clip(p->intensity, 0, MAX_GAIN) * taper / 256u;
    const int atten = (int)((uint64_t)fall * reference2 /
                            (reference2 + (uint32_t)distance2 * 2u));
    return (ray_t){dx * 127 / len, dy * 127 / len, depth * 127 / len, atten};
}

static int interpolate(int a, int b, int c, int d, unsigned x, unsigned y)
{
    const int px = (int)x, py = (int)y;
    return ((a * (TILE - px) + b * px) * (TILE - py) +
            (c * (TILE - px) + d * px) * py) / (TILE * TILE);
}

static unsigned alpha_at(const uint8_t *alpha, unsigned w, unsigned h, int x, int y)
{
    return x < 0 || y < 0 || x >= (int)w || y >= (int)h ? 0u : alpha[(size_t)y * w + (unsigned)x];
}

static uint16_t color565(const uint8_t *p, int r, int g, int b)
{
    const unsigned c = (unsigned)p[0] | (unsigned)p[1] << 8;
    const int rr = clip(((int)(c >> 11) * r + 128) >> 8, 0, 31);
    const int gg = clip(((int)((c >> 5) & 63u) * g + 128) >> 8, 0, 63);
    const int bb = clip(((int)(c & 31u) * b + 128) >> 8, 0, 31);
    return (uint16_t)(rr << 11 | gg << 5 | bb);
}

bool r5_light_mask(uint8_t *dst, const uint8_t *src, const uint8_t *normals,
                          unsigned w, unsigned h, int x, int y, bool mirror,
                          const lw_light_scene_t *scene,const uint16_t *dirty)
{
    if (dirty && (w!=R5_WIDTH || h!=R5_HEIGHT || mirror)) return false;
    if (!dst || !src || !scene || !w || !h || w > MAX_SIDE || h > MAX_SIDE ||
        x < INT16_MIN || x > INT16_MAX || y < INT16_MIN || y > INT16_MAX ||
        scene->lamp_count > 3) return false;
    const size_t pixels = (size_t)w * h;
    const uintptr_t d = (uintptr_t)dst, s = (uintptr_t)src;
    if ((d >= s ? d - s : s - d) < pixels * 3u) return false;
    const uint8_t *alpha = src + pixels * 2u;
    uint8_t *out_alpha = dst + pixels * 2u;
    const int amb_r = clip(scene->ambient_r, 0, MAX_GAIN);
    const int amb_g = clip(scene->ambient_g, 0, MAX_GAIN);
    const int amb_b = clip(scene->ambient_b, 0, MAX_GAIN);
    if (!scene->lamp_count && !mirror && amb_r == 256 && amb_g == 256 && amb_b == 256) {
        if (!dirty) memcpy(dst, src, pixels * 3u);
        else for (unsigned row=0;row<h;++row) {
            for (unsigned x0=0;x0<w;x0+=TILE) {
                if (!(dirty[row/8]&(1u<<(x0/8)))) continue;
                unsigned n=x0+TILE>w ? w-x0:TILE;
                const size_t at=row*w+x0;
                memcpy(dst+2*at,src+2*at,n*2u);
                memcpy(out_alpha+at,alpha+at,n);
            }
        }
        return true;
    }

    for (unsigned ty = 0; ty < h; ty += TILE) for (unsigned tx = 0; tx < w; tx += TILE) {
        /* Only four normalized light samples per 8x8 region. Smoothly
         * interpolate vectors and attenuation for the intervening pixels. */
        if (dirty && !(dirty[ty/8]&(1u<<(tx/8)))) continue;
        ray_t field[3][4];
        unsigned lamp_mask = 0;
        for (unsigned l = 0; l < scene->lamp_count; ++l) {
            const lw_light_point_t *p = &scene->lamp[l];
            for (unsigned k = 0; k < 4; ++k) {
                field[l][k] = ray(p, x + (int)tx + (k & 1u ? TILE : 0),
                                   y + (int)ty + (k & 2u ? TILE : 0));
                if (field[l][k].fall) lamp_mask |= 1u << l;
            }
        }
        for (unsigned py = 0; py < TILE && ty + py < h; ++py)
        for (unsigned px = 0; px < TILE && tx + px < w; ++px) {
            const unsigned u = tx + px, v = ty + py, su = mirror ? w - 1u - u : u;
            const size_t from = (size_t)v * w + su, to = (size_t)v * w + u;
            const uint8_t *p = src + 2u * from;
            out_alpha[to] = alpha[from];
            int r = amb_r, g = amb_g, b = amb_b;

            if (alpha[from] && lamp_mask) {
                const uint8_t *normal = normals ? normals + from * 3u : NULL;
                int nx, ny, nz;
                /* A real authored map gives local bump direction. A rounded
                 * relief fitted to the alpha edges is the older-card fallback. */
                if (normal && normal[2] >= 128u) {
                    nx = (int)normal[0] - 128;
                    ny = (int)normal[1] - 128;
                    nz = (int)normal[2] - 128;
                } else {
                    nx = ((int)su * 2 + 1 - (int)w) * 82 / (int)w;
                    ny = ((int)h - (int)v * 2 - 1) * 65 / (int)h;
                    nx += ((int)alpha_at(alpha,w,h,(int)su-2,(int)v) -
                           (int)alpha_at(alpha,w,h,(int)su+2,(int)v)) / 10;
                    ny += ((int)alpha_at(alpha,w,h,(int)su,(int)v+2) -
                           (int)alpha_at(alpha,w,h,(int)su,(int)v-2)) / 10;
                    nx = clip(nx,-105,105); ny = clip(ny,-94,94);
                    const int ax = nx < 0 ? -nx : nx, ay = ny < 0 ? -ny : ny;
                    nz = 127 - (ax + ay) * 3 / 8;
                }
                if (mirror) nx = -nx;
                for (unsigned l = 0; l < scene->lamp_count; ++l) {
                    if (!(lamp_mask & (1u << l))) continue;
                    const ray_t *f = field[l];
#define BL(member) interpolate(f[0].member, f[1].member, f[2].member, f[3].member, px, py)
                    const int dot = clip(nx * BL(x) + ny * BL(y) + nz * BL(z), 0, 16129);
                    const int amount = dot * BL(fall) >> 14;
#undef BL
                    r += amount * scene->lamp[l].r >> 8;
                    g += amount * scene->lamp[l].g >> 8;
                    b += amount * scene->lamp[l].b >> 8;
                }
            }
            const uint16_t color = alpha[from] ? color565(p, r, g, b) : (uint16_t)(p[0] | (unsigned)p[1] << 8);
            dst[2u * to] = (uint8_t)color;
            dst[2u * to + 1u] = (uint8_t)(color >> 8);
        }
    }
    return true;
}

bool lw_lighting_rgb565a8(uint8_t *dst,const uint8_t *src,const uint8_t *normals,
                          unsigned w,unsigned h,int x,int y,bool mirror,
                          const lw_light_scene_t *scene)
{
    return r5_light_mask(dst,src,normals,w,h,x,y,mirror,scene,NULL);
}

size_t lw_lighting_normal_pack_size(unsigned w, unsigned h, unsigned frames)
{
    if (!w || !h || !frames || w > MAX_SIDE || h > MAX_SIDE || frames > 32u) return 0;
    return 16u + (size_t)w * h * frames * 3u;
}

const uint8_t *lw_lighting_normal_pack(const void *bytes, size_t len, unsigned w,
                                      unsigned h, unsigned frames)
{
    const size_t size = lw_lighting_normal_pack_size(w, h, frames);
    if (!bytes || !size || len != size) return NULL;
    const uint8_t *p = bytes;
#define U16(i) ((unsigned)p[i] | (unsigned)p[(i) + 1] << 8)
    const bool valid = memcmp(p, "LWNM0001", 8) == 0 &&
                       U16(8) == w && U16(10) == h && U16(12) == frames && U16(14) == 0;
#undef U16
    return valid ? p + 16 : NULL;
}
