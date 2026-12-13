/* R5 independent host study. An optional spool of just the variants.
 * Binding is deliberately restricted to one known-good R4b base and one ink pass. */
#include "r5_tiles.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum {
    INDEX=32, OFFSETS=INDEX+R5_ROW_BYTES*R5_LOCATIONS,
    PAYLOAD=OFFSETS+2*(R5_VARIANTS+1), PIXELS=R5_WIDTH*R5_HEIGHT
};
static const lw_cel_bank_t *owner;
static uint8_t *art;

static unsigned short u16(const uint8_t *p)
{
    return (unsigned short)(p[0]|((unsigned)p[1]<<8));
}
static uint32_t u32(const uint8_t *p)
{
    return (uint32_t)u16(p)|((uint32_t)u16(p+2)<<16);
}
static bool part(const uint8_t *p,unsigned id,uint8_t *out)
{
    if (id==0 || id>R5_VARIANTS) return false;
    const unsigned from=u16(p+OFFSETS+2*(id-1)),to=u16(p+OFFSETS+2*id);
    if (from>=to || to>R5_DELTA_BYTES-PAYLOAD) return false;
    return lw_cel_expand(out,R5_PART,p+PAYLOAD+from,to-from);
}
static bool valid(const uint8_t *p)
{
    if (memcmp(p,"R5D1",4)!=0 || u32(p+4)!=R5_DELTA_BYTES ||
        u32(p+8)!=0x6c113ac2u || lw_v6_crc(p+32,R5_DELTA_BYTES-32u)!=u32(p+8) ||
        u32(p+12)!=0x1a78bfaau || u16(p+16)!=R5_WIDTH || u16(p+18)!=R5_HEIGHT ||
        u16(p+20)!=R5_EXPOSURES || u16(p+22)!=R5_MS ||
        u16(p+24)!=R5_LOCATIONS || u16(p+26)!=R5_VARIANTS ||
        u32(p+28)!=0x209c6fb8u || u16(p+OFFSETS)!=0 ||
        u16(p+OFFSETS+2*R5_VARIANTS)!=R5_DELTA_BYTES-PAYLOAD) return false;
    int last=-1;
    for (unsigned i=0;i<R5_LOCATIONS;++i) {
        const uint8_t *r=p+INDEX+i*R5_ROW_BYTES;
        const int ix=r[0]+R5_GRID_W*r[1];
        if (r[0]<2 || r[0]>=R5_GRID_W || r[1]<3 || r[1]>=16 ||
            (r[1]>=11 && r[0]<11) || ix<=last || r[2] || r[21]) return false;
        last=ix;
        for (unsigned k=0;k<R5_EXPOSURES;++k) if (r[k+2]>R5_VARIANTS) return false;
    }
    uint8_t tmp[R5_PART];
    for (unsigned i=1;i<=R5_VARIANTS;++i) if (!part(p,i,tmp)) return false;
    return true;
}
static void discard(uint8_t *p)
{
    free(p);
}
bool r5_open_side(const lw_cel_bank_t *bank,const char *root)
{
    if (owner || art || !bank || !root || bank->crc!=0x1a78bfaau) return false;
    const lw_cel_clip_t *c=&bank->clips[1][LW_CEL_READ];
    if (c->w!=R5_WIDTH || c->h!=R5_HEIGHT || c->ax!=52 || c->ay!=210 ||
        c->ms!=R5_MS || c->count!=1 || c->size!=17514 ||
        lw_v6_crc(c->block,c->size)!=0x209c6fb8u) return false;
    char path[360];
    const int n=snprintf(path,sizeof(path),"%s/life/qian-read.r5d",root);
    if (n<=0 || n>=(int)sizeof(path)) return false;
    FILE *fp=fopen(path,"rb");
    if (!fp) return false;
    uint8_t *p=lw_v6_space_alloc(R5_DELTA_BYTES);
    size_t bytes=R5_DELTA_BYTES;
    bool ok=p && fread(p,1,bytes,fp)==R5_DELTA_BYTES && fgetc(fp)==EOF && !ferror(fp);
    if (fclose(fp)) ok=false;
    if (!ok || !valid(p)) {discard(p);return false;}
    owner=bank;art=p;
    return true;
}
void r5_close_side(const lw_cel_bank_t *bank)
{
    if (owner==bank && art) {discard(art);owner=NULL;art=NULL;}
}
const uint8_t *r5_side_for(const lw_cel_bank_t *bank)
{
    return owner==bank?art:NULL;
}
void r5_snapshot(const uint8_t *pack,const uint8_t *raw,uint8_t *originals)
{
    for (unsigned i=0;i<R5_LOCATIONS;++i) {
        const uint8_t *r=pack+INDEX+i*R5_ROW_BYTES;
        const unsigned x=8u*r[0],y=8u*r[1],w=x+8u>R5_WIDTH?R5_WIDTH-x:8u;
        uint8_t *out=originals+i*R5_PART;
        if (w<8) memset(out,0,R5_PART);
        for (unsigned row=0;row<8;++row) {
            const unsigned off=(y+row)*R5_WIDTH+x;
            memcpy(out+16*row,raw+2*off,w*2u);
            memcpy(out+128+8*row,raw+2*PIXELS+off,w);
        }
    }
}
static void mark(uint16_t *dirty,unsigned tx,unsigned ty)
{
    if (tx<R5_GRID_W && ty<R5_GRID_H) dirty[ty]|=(uint16_t)(1u<<tx);
}
bool r5_apply_key(const uint8_t *pack,unsigned previous,unsigned key,
                  uint8_t *raw,const uint8_t *originals,uint8_t *tmp,uint16_t *dirty)
{
    if (previous>=R5_EXPOSURES || key>=R5_EXPOSURES) return false;
    if (key==previous) return true;
    for (unsigned i=0;i<R5_LOCATIONS;++i) {
        const uint8_t *r=pack+INDEX+i*R5_ROW_BYTES;
        const uint8_t id=r[2+key];
        if (id==r[2+previous]) continue;
        const unsigned tx=r[0],ty=r[1],x=tx*8u,y=ty*8u;
        const unsigned width=x+8u>R5_WIDTH?R5_WIDTH-x:8u;
        const uint8_t *part_pixels=originals+i*R5_PART;
        if (id) {
            if (!part(pack,id,tmp)) return false;
            part_pixels=tmp;
        }
        if (dirty) mark(dirty,tx,ty);
        for (unsigned row=0;row<8;++row) {
            const unsigned off=(y+row)*R5_WIDTH+x;
            uint8_t *a=raw+2*PIXELS+off;
            const uint8_t *b=part_pixels+128+8*row;
            /* A two-pixel normal stencil samples alpha across 8x8 borders. */
            if (dirty && memcmp(a,b,width)!=0) {
                if (row<2) mark(dirty,tx,ty-1);
                if (row>=6) mark(dirty,tx,ty+1);
                if (a[0]!=b[0] || a[1]!=b[1]) mark(dirty,tx-1,ty);
                if (width==8 && (a[6]!=b[6] || a[7]!=b[7])) mark(dirty,tx+1,ty);
            }
            memcpy(raw+2*off,part_pixels+16*row,width*2u);
            memcpy(a,b,width);
        }
    }
    return true;
}
