/* Bounded read-only file frame cache. No LVGL calls on the worker. SPDX-License-Identifier: MIT */
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
typedef struct lw_file_cache lw_file_cache_t;
typedef struct {
    size_t budget_bytes,resident_bytes,peak_bytes,metadata_bytes;
    uint32_t hits,misses,reads,failures,evictions,prefetched,queue_drops;
    uint32_t borrows,borrow_misses;
    unsigned pending,loading;
} lw_file_cache_stats_t;
/* Existing directory only. Root is caller-selected, not scanned or created.
 * Bounded slots and queued read-ahead requests. Pixels use
 * PSRAM-only allocation on ESP; allocation failure falls back to uncached I/O. */
lw_file_cache_t *lw_file_cache_open(const char *root,size_t budget_bytes);
/* No root probe for a preselected resource root. Use only with prefetch and
 * borrow_ready from a latency-sensitive owner; reads fail on the worker if
 * the root does not exist or is no longer mounted. */
lw_file_cache_t *lw_file_cache_open_async(const char *root,size_t budget_bytes);
bool lw_file_cache_read(lw_file_cache_t *,const char *relative,uint64_t offset,void *dst,size_t bytes);
/* Borrow a resident frame instead of copying it out. The pointer stays valid
 * until the matching unborrow; a borrowed entry is never evicted, so the draw
 * cannot be handed freed bytes. Measured on the RPG page, copying a 97 KB frame
 * out of PSRAM on every sprite step cost more than the software blend that
 * consumed it, and walking is a stream of such steps: borrowing removes the copy
 * from the hot path entirely. Returns NULL when the frame is not resident and no
 * slot may be taken, in which case the caller falls back to lw_file_cache_read. */
const uint8_t *lw_file_cache_borrow(lw_file_cache_t *,const char *relative,uint64_t offset,size_t bytes);
/* Pin a resident frame without allocating a slot or performing file I/O. */
const uint8_t *lw_file_cache_borrow_ready(lw_file_cache_t *,const char *relative,uint64_t offset,size_t bytes);
void lw_file_cache_unborrow(lw_file_cache_t *,const void *data);
bool lw_file_cache_prefetch(lw_file_cache_t *,const char *relative,uint64_t offset,size_t bytes);
/* Optional whole-range CRC32, computed by the read-ahead worker before
 * publishing the entry. Use the matching CRC-ready borrow; no owner-thread
 * I/O or hashing, and the same byte budget applies. */
bool lw_file_cache_prefetch_crc(lw_file_cache_t *,const char *relative,uint64_t offset,size_t bytes);
const uint8_t *lw_file_cache_borrow_ready_crc(lw_file_cache_t *,const char *relative,
                                              uint64_t offset,size_t bytes,uint32_t *crc);

/* Invalidates READY data immediately; in-flight old-generation results are discarded. */
void lw_file_cache_invalidate(lw_file_cache_t *);
lw_file_cache_stats_t lw_file_cache_stats(lw_file_cache_t *);
/* LVGL-owner call, no simultaneous demand read. Cancels queue, joins worker,
 * then releases pixels/handles. Close all caches before unmounting storage. */
void lw_file_cache_close(lw_file_cache_t *);
bool lw_storage_relative_path(const char *);
