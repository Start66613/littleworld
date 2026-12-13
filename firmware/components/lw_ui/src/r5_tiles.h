/* R5 independent host study. Rendering only; no life state, no planning. */
#pragma once
#include "lw_v6_bank.h"
#include "lw_v52_lighting.h"
enum {
    R5_WIDTH=106, R5_HEIGHT=210, R5_CEL_BYTES=66780, R5_ALIGN=66784,
    R5_LOCATIONS=82, R5_VARIANTS=240, R5_EXPOSURES=20, R5_MS=125,
    R5_DELTA_BYTES=26121, R5_ROW_BYTES=22, R5_PART=192,
    R5_ORIGINALS=R5_PART*R5_LOCATIONS, R5_GRID_H=27, R5_GRID_W=14
};
bool r5_open_side(const lw_cel_bank_t *bank,const char *root);
void r5_close_side(const lw_cel_bank_t *bank);
const uint8_t *r5_side_for(const lw_cel_bank_t *bank);
void r5_snapshot(const uint8_t *pack,const uint8_t *raw,uint8_t *originals);
bool r5_apply_key(const uint8_t *pack,unsigned previous,unsigned key,
                  uint8_t *raw,const uint8_t *originals,uint8_t *tmp,uint16_t *dirty);
bool r5_light_mask(uint8_t *dst,const uint8_t *src,const uint8_t *normals,
                   unsigned w,unsigned h,int x,int y,bool mirror,
                   const lw_light_scene_t *scene,const uint16_t *dirty);
