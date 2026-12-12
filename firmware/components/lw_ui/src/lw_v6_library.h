#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#define LW_V6_LIBRARY_ROOT_MAX 256u
#define LW_V6_LIBRARY_PAGE_BYTES 1024u
#define LW_V6_LIBRARY_NO_BOOKMARK UINT32_MAX

typedef enum {
    LW_V6_LIB_OK = 0,
    LW_V6_LIB_MISSING,
    LW_V6_LIB_IO,
    LW_V6_LIB_CORRUPT,
    LW_V6_LIB_LIMIT,
    LW_V6_LIB_OUT_OF_RANGE,
    LW_V6_LIB_INVALID
} lw_v6_library_status_t;

typedef enum {
    LW_V6_SHELF_PUBLIC = 0,
    LW_V6_SHELF_NEWS,
    LW_V6_SHELF_LOCAL,
    LW_V6_SHELF_COUNT
} lw_v6_library_shelf_t;

/* Source classes are independent of the theme. Historical claims still need verification. */
typedef enum {
    LW_V6_SOURCE_PUBLIC_WORK = 0,
    LW_V6_SOURCE_FICTION,
    LW_V6_SOURCE_LITERATURE,
    LW_V6_SOURCE_NEWS,
    LW_V6_SOURCE_LOCAL
} lw_v6_library_source_t;

typedef enum {
    LW_V6_TOPIC_GENERAL = 0,
    LW_V6_TOPIC_STORIES,
    LW_V6_TOPIC_HISTORY,
    LW_V6_TOPIC_THOUGHT,
    LW_V6_TOPIC_NATURE_TECH,
    LW_V6_TOPIC_ARTS,
    LW_V6_TOPIC_NEWS,
    LW_V6_TOPIC_COUNT
} lw_v6_library_topic_t;

typedef struct {
    uint32_t count;
    uint32_t version;
    lw_v6_library_status_t status;
} lw_v6_library_catalog_t;

typedef struct {
    char root[LW_V6_LIBRARY_ROOT_MAX];
    lw_v6_library_catalog_t catalogs[LW_V6_SHELF_COUNT];
} lw_v6_library_t;

typedef struct {
    uint32_t id;
    uint32_t revision;
    lw_v6_library_shelf_t shelf;
    lw_v6_library_source_t source;
    lw_v6_library_topic_t topic;
    bool model_public;
    char slug[48];
    char title[96];
    char category[32];
} lw_v6_library_entry_t;

typedef struct {
    uint32_t book_id;
    uint32_t revision;
    uint32_t page;             /* Zero-based index of a source spread. */
    uint32_t page_count;
    uint32_t chapter_count;
    uint32_t begin;            /* Offset in original.txt. */
    uint32_t end;              /* Exclusive. */
    uint32_t page_crc32;       /* CRC32 of original.txt[begin:end], unmodified. */
    uint16_t middle;           /* Offset within text of the right-hand half. */
    uint16_t length;
    char text[LW_V6_LIBRARY_PAGE_BYTES + 1u];
} lw_v6_library_page_t;

typedef struct {
    uint32_t page;
    uint32_t bookmark;
} lw_v6_library_user_progress_t;

/* root is the mounted "littleworld" directory. Missing shelves are independent.
 * Call after mount and again after an offline catalogue import. */
bool lw_v6_library_init(lw_v6_library_t *library, const char *root);
uint32_t lw_v6_library_count(const lw_v6_library_t *library, lw_v6_library_shelf_t shelf);
const char *lw_v6_library_status_name(lw_v6_library_status_t status);

lw_v6_library_status_t lw_v6_library_entry(const lw_v6_library_t *library,
                                          lw_v6_library_shelf_t shelf, uint32_t row,
                                          lw_v6_library_entry_t *entry);
lw_v6_library_status_t lw_v6_library_find(const lw_v6_library_t *library,
                                         lw_v6_library_shelf_t shelf, uint32_t id,
                                         lw_v6_library_entry_t *entry);
lw_v6_library_status_t lw_v6_library_read(const lw_v6_library_t *library,
                                         const lw_v6_library_entry_t *entry, uint32_t page,
                                         lw_v6_library_page_t *out);

lw_v6_library_status_t lw_v6_library_chapter(const lw_v6_library_t *library,
                                            const lw_v6_library_entry_t *entry, uint32_t chapter,
                                            uint32_t *page);

/* Per-title, per-revision user state on TF. Resident state belongs to the world engine.
 * Absent records produce page zero and no bookmark. Keep one writer per root. */
lw_v6_library_status_t lw_v6_library_user_load(const lw_v6_library_t *library,
                                              const lw_v6_library_entry_t *entry,
                                              lw_v6_library_user_progress_t *progress);
lw_v6_library_status_t lw_v6_library_user_save(const lw_v6_library_t *library,
                                              const lw_v6_library_entry_t *entry,
                                              uint32_t page_count,
                                              const lw_v6_library_user_progress_t *progress);
