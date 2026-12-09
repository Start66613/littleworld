/* SPDX-License-Identifier: MIT */
#include "lw_v52_lighting.h"
#include <stdio.h>
#include <string.h>

enum { W = 8, H = 8, N = W*H };
static uint8_t input[3*N], left[3*N], right[3*N], normals[3*N];

static unsigned pixel(const uint8_t *p, unsigned i)
{
    return (unsigned)p[2*i] | (unsigned)p[2*i+1] << 8;
}
static unsigned red(const uint8_t *p, unsigned i) { return pixel(p,i) >> 11; }
static unsigned blue(const uint8_t *p, unsigned i) { return pixel(p,i) & 31u; }
#define CHECK(c) do { if (!(c)) { fprintf(stderr,"line %d: %s\n",__LINE__,#c); return 1; } } while (0)

int main(void)
{
    for (unsigned i = 0; i < N; ++i) {
        input[2*i] = 0xef; input[2*i+1] = 0x7b;
        input[2*N+i] = (i % W == 0) ? 0 : (uint8_t)(128+i);
        normals[3*i] = i % W < W/2 ? 36 : 220;
        normals[3*i+1] = 128; normals[3*i+2] = 216;
    }
    lw_light_scene_t scene = {.ambient_r=256,.ambient_g=256,.ambient_b=256};
    CHECK(lw_lighting_rgb565a8(left,input,NULL,W,H,0,0,false,&scene));
    CHECK(memcmp(left,input,sizeof(input)) == 0);
    CHECK(!lw_lighting_rgb565a8(input,input,NULL,W,H,0,0,false,&scene));
    CHECK(!lw_lighting_rgb565a8(left,input,NULL,513,1,0,0,false,&scene));

    const unsigned lp = 3*W+2, rp = 3*W+5;
    scene.ambient_r = scene.ambient_g = scene.ambient_b = 90;
    scene.lamp_count = 1;
    scene.lamp[0] = (lw_light_point_t){-35,4,34,180,640,255,205,119};
    CHECK(lw_lighting_rgb565a8(left,input,normals,W,H,0,0,false,&scene));
    scene.lamp[0].x = 42;
    CHECK(lw_lighting_rgb565a8(right,input,normals,W,H,0,0,false,&scene));
    CHECK(red(left,lp) > red(left,rp));
    CHECK(red(right,rp) > red(right,lp));
    CHECK(red(right,rp) > blue(right,rp));
    CHECK(memcmp(left+2*N,input+2*N,N) == 0 && memcmp(right+2*N,input+2*N,N) == 0);

    CHECK(lw_lighting_rgb565a8(left,input,normals,W,H,-245,0,false,&scene));
    CHECK(red(right,rp) > red(left,rp));
    CHECK(lw_lighting_rgb565a8(left,input,normals,W,H,0,0,true,&scene));
    CHECK(red(left,rp) > red(left,lp));
    for (unsigned i = 0; i < N; ++i) CHECK(left[2*N+i] == input[2*N+(i/W)*W+W-1-i%W]);

    scene.lamp[0].intensity = 0;
    CHECK(lw_lighting_rgb565a8(left,input,normals,W,H,0,0,false,&scene));
    CHECK(red(left,rp) == red(left,lp) && red(right,rp) > red(left,rp));

    uint8_t map[16+3*N] = {'L','W','N','M','0','0','0','1', W,0,H,0,1,0,0,0};
    CHECK(lw_lighting_normal_pack_size(W,H,1) == sizeof(map));
    CHECK(lw_lighting_normal_pack(map,sizeof(map),W,H,1) == map+16);
    CHECK(!lw_lighting_normal_pack(map,sizeof(map)-1,W,H,1));
    map[14] = 1;
    CHECK(!lw_lighting_normal_pack(map,sizeof(map),W,H,1));
    puts("Sprite lighting: falloff, warm energy, normals, mirroring, alpha, and sidecar bounds passed.");
    return 0;
}
