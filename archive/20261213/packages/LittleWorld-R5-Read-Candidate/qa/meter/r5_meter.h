/* Host-only observation, separate from shipping sources. */
#pragma once
#include <stddef.h>
enum { MET_BANK=0, MET_CAST, MET_PLATE, MET_TABLE };
void *r5_take(void *address,size_t bytes,unsigned tag);
void r5_release(void *address);
void r5_sample(unsigned t,unsigned cam,unsigned kind,unsigned key);
void r5_painted(void);
