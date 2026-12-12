#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L
#endif
#include "lw_v6_library.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#include <io.h>
#else
#include <unistd.h>
#endif

enum {
    PATH_BYTES = 384,
    CATALOG_HEADER = 16,
    ENTRY_BYTES = 188,
    MAX_ENTRIES = 512,
    INDEX_HEADER = 16,
    SPAN_BYTES = 12,
    MAX_INDEX_PAGES = 65536,
    MAX_BOOK_BYTES = 32 * 1024 * 1024,
    PROGRESS_BYTES = 36
};

#define REVIEWED_PUBLIC_CATALOG UINT32_C(0x52941852)

static const char *const catalog_files[LW_V6_SHELF_COUNT] = {
    "library-v1.bin", "library-news-v1.bin", "library-local-v1.bin"
};

static const char *const shelf_folders[LW_V6_SHELF_COUNT] = {
    "", "v6-news/", "v6-local/"
};

static bool shelf_valid(lw_v6_library_shelf_t shelf)
{
    return (unsigned)shelf < LW_V6_SHELF_COUNT;
}

static uint32_t get_u32(const uint8_t *data)
{
    return (uint32_t)data[0] | (uint32_t)data[1] << 8 |
           (uint32_t)data[2] << 16 | (uint32_t)data[3] << 24;
}

static void put_u32(uint8_t *data, uint32_t value)
{
    for (unsigned i = 0; i < 4; ++i) data[i] = (uint8_t)(value >> (i * 8u));
}

static uint32_t crc_append(uint32_t crc, const void *data, size_t bytes)
{
    const uint8_t *p = data;
    while (bytes--) {
        crc ^= *p++;
        for (unsigned i = 0; i < 8; ++i) {
            crc = (crc >> 1) ^ (UINT32_C(0xedb88320) & (0u - (crc & 1u)));
        }
    }
    return crc;
}

static uint32_t crc32(const void *data, size_t bytes)
{
    return ~crc_append(UINT32_MAX, data, bytes);
}

static bool ascii_slug_char(unsigned value)
{
    return (value >= 'a' && value <= 'z') || (value >= '0' && value <= '9');
}

static bool slug_valid(const char *slug)
{
    if (!ascii_slug_char((unsigned char)slug[0])) return false;
    for (size_t i = 1; i < sizeof(((lw_v6_library_entry_t *)0)->slug); ++i) {
        const unsigned c = (unsigned char)slug[i];
        if (!c) return true;
        if (!ascii_slug_char(c) && c != '-' && c != '_') return false;
    }
    return false;
}

/* Validate exact byte bounds without reading past a split UTF-8 sequence. */
static bool valid_utf8(const void *data, size_t size, bool body)
{
    const uint8_t *p = data;
    size_t i = 0;
    while (i < size) {
        const uint8_t lead = p[i++];
        if (lead < 0x80) {
            if (lead == '\t' || lead == '\n' || lead == '\r') {
                if (!body) return false;
            } else if (lead < 0x20 || lead == 0x7f) {
                return false;
            }
            continue;
        }
        unsigned left;
        uint32_t value, minimum;
        if (lead >= 0xc2 && lead <= 0xdf) {
            left = 1;
            value = lead & 31u;
            minimum = 0x80;
        } else if (lead >= 0xe0 && lead <= 0xef) {
            left = 2;
            value = lead & 15u;
            minimum = 0x800;
        } else if (lead >= 0xf0 && lead <= 0xf4) {
            left = 3;
            value = lead & 7u;
            minimum = 0x10000;
        } else {
            return false;
        }
        if (left > size - i) return false;
        while (left--) {
            const uint8_t next = p[i++];
            if ((next & 0xc0u) != 0x80u) return false;
            value = (value << 6) | (next & 63u);
        }
        if (value < minimum || value > 0x10ffffu ||
            (value >= 0xd800u && value <= 0xdfffu)) return false;
    }
    return true;
}

static bool decode_string(char *dest, const uint8_t *source, size_t bytes)
{
    const uint8_t *end = memchr(source, 0, bytes);
    if (!end || end == source || !valid_utf8(source, (size_t)(end - source), false)) return false;
    memset(dest, 0, bytes);
    memcpy(dest, source, (size_t)(end - source));
    return true;
}

static bool path_in_books(char out[PATH_BYTES], const lw_v6_library_t *library,
                          const char *folder, const char *file)
{
    if (!library || !library->root[0]) return false;
    const int length = snprintf(out, PATH_BYTES, "%s/books/%s%s", library->root, folder, file);
    return length > 0 && (size_t)length < PATH_BYTES;
}

static bool book_path(char out[PATH_BYTES], const lw_v6_library_t *library,
                      const lw_v6_library_entry_t *book, const char *file)
{
    if (!book || !shelf_valid(book->shelf) || !slug_valid(book->slug)) return false;
    char name[80];
    const int length = snprintf(name, sizeof(name), "%s/%s", book->slug, file);
    return length > 0 && (size_t)length < sizeof(name) &&
           path_in_books(out, library, shelf_folders[book->shelf], name);
}

/* ESP newlib normally allocates a stdio buffer on the first read.
 * The reader only needs short block reads, and holds one file handle at a time. */
static FILE *open_file(const char *path, const char *mode, lw_v6_library_status_t *status)
{
    FILE *file = fopen(path, mode);
    if (file == NULL) {
        *status = errno == ENOENT ? LW_V6_LIB_MISSING : LW_V6_LIB_IO;
    } else {
        (void)setvbuf(file, NULL, _IONBF, 0);
        *status = LW_V6_LIB_OK;
    }
    return file;
}

static lw_v6_library_status_t read_exact(FILE *file, void *out, size_t bytes)
{
    if (fread(out, 1, bytes, file) == bytes) return LW_V6_LIB_OK;
    return ferror(file) ? LW_V6_LIB_IO : LW_V6_LIB_CORRUPT;
}

static lw_v6_library_status_t seek_read(FILE *file, uint32_t offset, void *out, size_t bytes)
{
    return fseek(file, (long)offset, SEEK_SET) == 0 ? read_exact(file, out, bytes) : LW_V6_LIB_IO;
}

static lw_v6_library_status_t expect_size(FILE *file, uint32_t expected)
{
    if (fseek(file, 0, SEEK_END) != 0) return LW_V6_LIB_IO;
    const long length = ftell(file);
    if (length < 0) return LW_V6_LIB_IO;
    return (unsigned long)length == expected ? LW_V6_LIB_OK : LW_V6_LIB_CORRUPT;
}

static FILE *open_catalog(const lw_v6_library_t *library, lw_v6_library_shelf_t shelf,
                          lw_v6_library_catalog_t *info, lw_v6_library_status_t *status)
{
    char path[PATH_BYTES];
    if (!shelf_valid(shelf) || !path_in_books(path, library, "", catalog_files[shelf])) {
        *status = LW_V6_LIB_INVALID;
        return NULL;
    }
    FILE *file = open_file(path, "rb", status);
    if (!file) return NULL;
    uint8_t header[CATALOG_HEADER];
    *status = read_exact(file, header, sizeof(header));
    if (*status == LW_V6_LIB_OK) {
        info->version = get_u32(header + 4);
        info->count = get_u32(header + 8);
        if (memcmp(header, "LWL1", 4) != 0 || info->version != get_u32(header + 12)) {
            *status = LW_V6_LIB_CORRUPT;
        } else if (info->count > MAX_ENTRIES) {
            *status = LW_V6_LIB_LIMIT;
        }
    }
    if (*status == LW_V6_LIB_OK) {
        *status = expect_size(file, CATALOG_HEADER + info->count * ENTRY_BYTES);
    }
    if (*status != LW_V6_LIB_OK) {
        (void)fclose(file);
        return NULL;
    }
    return file;
}

static lw_v6_library_status_t scan_catalog(const lw_v6_library_t *library,
                                          lw_v6_library_shelf_t shelf,
                                          lw_v6_library_catalog_t *entry)
{
    lw_v6_library_status_t status;
    FILE *file = open_catalog(library, shelf, entry, &status);
    if (!file) return status;
    if (fseek(file, CATALOG_HEADER, SEEK_SET) != 0) status = LW_V6_LIB_IO;
    uint32_t checked = UINT32_MAX;
    uint8_t row[ENTRY_BYTES];
    for (uint32_t i = 0; i < entry->count && status == LW_V6_LIB_OK; ++i) {
        status = read_exact(file, row, sizeof(row));
        if (status == LW_V6_LIB_OK) checked = crc_append(checked, row, sizeof(row));
    }
    if (status == LW_V6_LIB_OK && ~checked != entry->version) status = LW_V6_LIB_CORRUPT;
    (void)fclose(file);
    return status;
}

bool lw_v6_library_init(lw_v6_library_t *library, const char *root)
{
    if (!library) return false;
    if (!root || !root[0] || strlen(root) >= sizeof(library->root)) {
        memset(library, 0, sizeof(*library));
        return false;
    }
    /* Support refreshing a library with its own current root. */
    memmove(library->root, root, strlen(root) + 1);
    for (unsigned i = 0; i < LW_V6_SHELF_COUNT; ++i) {
        memset(&library->catalogs[i], 0, sizeof(library->catalogs[i]));
        lw_v6_library_status_t status = scan_catalog(library, (lw_v6_library_shelf_t)i,
                                                     &library->catalogs[i]);
        library->catalogs[i].status = status;
    }
    return true;
}

uint32_t lw_v6_library_count(const lw_v6_library_t *library, lw_v6_library_shelf_t shelf)
{
    if (!library || !library->root[0] || !shelf_valid(shelf) ||
        library->catalogs[shelf].status != LW_V6_LIB_OK) return 0;
    return library->catalogs[shelf].count;
}

const char *lw_v6_library_status_name(lw_v6_library_status_t status)
{
    switch (status) {
        case LW_V6_LIB_OK: return "ok";
        case LW_V6_LIB_MISSING: return "missing";
        case LW_V6_LIB_IO: return "io_error";
        case LW_V6_LIB_CORRUPT: return "corrupt";
        case LW_V6_LIB_LIMIT: return "over_limit";
        case LW_V6_LIB_OUT_OF_RANGE: return "out_of_range";
        case LW_V6_LIB_INVALID: return "invalid";
    }
    return "unknown";
}

static void classify(lw_v6_library_entry_t *book)
{
    if (book->shelf == LW_V6_SHELF_NEWS) {
        book->source = LW_V6_SOURCE_NEWS;
        book->topic = LW_V6_TOPIC_NEWS;
        return;
    }
    book->source = book->shelf == LW_V6_SHELF_LOCAL ? LW_V6_SOURCE_LOCAL : LW_V6_SOURCE_PUBLIC_WORK;
    if (strcmp(book->category, "古典小说") == 0 ||
        strcmp(book->category, "民俗志怪") == 0 ||
        strcmp(book->category, "戏曲") == 0) {
        book->topic = LW_V6_TOPIC_STORIES;
        if (book->shelf == LW_V6_SHELF_PUBLIC) book->source = LW_V6_SOURCE_FICTION;
    } else if (strcmp(book->category, "诗词文集") == 0) {
        book->topic = LW_V6_TOPIC_ARTS;
        if (book->shelf == LW_V6_SHELF_PUBLIC) book->source = LW_V6_SOURCE_LITERATURE;
    } else if (strcmp(book->category, "历史地理") == 0) {
        book->topic = LW_V6_TOPIC_HISTORY;
    } else if (strcmp(book->category, "思想经典") == 0) {
        book->topic = LW_V6_TOPIC_THOUGHT;
    } else if (strcmp(book->category, "科技与生活") == 0) {
        book->topic = LW_V6_TOPIC_NATURE_TECH;
    }
}

static bool decode_catalog_row(lw_v6_library_entry_t *book, const uint8_t row[ENTRY_BYTES],
                               lw_v6_library_shelf_t shelf, uint32_t catalog_version)
{
    memset(book, 0, sizeof(*book));
    book->id = get_u32(row);
    book->revision = get_u32(row + 4);
    if (!book->id || get_u32(row + 8) != 0 ||
        !decode_string(book->slug, row + 12, sizeof(book->slug)) ||
        !slug_valid(book->slug) ||
        !decode_string(book->title, row + 60, sizeof(book->title)) ||
        !decode_string(book->category, row + 156, sizeof(book->category))) return false;
    book->shelf = shelf;
    book->model_public = shelf == LW_V6_SHELF_PUBLIC && catalog_version == REVIEWED_PUBLIC_CATALOG;
    classify(book);
    return true;
}

static FILE *open_checked_catalog(const lw_v6_library_t *library, lw_v6_library_shelf_t shelf,
                                  lw_v6_library_status_t *status)
{
    if (!library || !library->root[0] || !shelf_valid(shelf)) {
        *status = LW_V6_LIB_INVALID;
        return NULL;
    }
    const lw_v6_library_catalog_t *expected = &library->catalogs[shelf];
    *status = expected->status;
    if (*status != LW_V6_LIB_OK) return NULL;
    lw_v6_library_catalog_t actual = {0};
    FILE *file = open_catalog(library, shelf, &actual, status);
    if (file && (actual.count != expected->count || actual.version != expected->version)) {
        (void)fclose(file);
        *status = LW_V6_LIB_CORRUPT;
        return NULL;
    }
    return file;
}

lw_v6_library_status_t lw_v6_library_entry(const lw_v6_library_t *library,
                                          lw_v6_library_shelf_t shelf, uint32_t row,
                                          lw_v6_library_entry_t *entry)
{
    if (!entry) return LW_V6_LIB_INVALID;
    memset(entry, 0, sizeof(*entry));
    lw_v6_library_status_t status;
    FILE *file = open_checked_catalog(library, shelf, &status);
    if (!file) return status;
    const lw_v6_library_catalog_t *info = &library->catalogs[shelf];
    if (row >= info->count) {
        status = LW_V6_LIB_OUT_OF_RANGE;
    } else {
        uint8_t data[ENTRY_BYTES];
        status = seek_read(file, CATALOG_HEADER + row * ENTRY_BYTES, data, sizeof(data));
        if (status == LW_V6_LIB_OK && !decode_catalog_row(entry, data, shelf, info->version)) {
            status = LW_V6_LIB_CORRUPT;
        }
    }
    (void)fclose(file);
    if (status != LW_V6_LIB_OK) memset(entry, 0, sizeof(*entry));
    return status;
}

lw_v6_library_status_t lw_v6_library_find(const lw_v6_library_t *library,
                                         lw_v6_library_shelf_t shelf, uint32_t id,
                                         lw_v6_library_entry_t *entry)
{
    if (!entry || !id) return LW_V6_LIB_INVALID;
    memset(entry, 0, sizeof(*entry));
    lw_v6_library_status_t status;
    FILE *file = open_checked_catalog(library, shelf, &status);
    if (!file) return status;
    const lw_v6_library_catalog_t *info = &library->catalogs[shelf];
    uint8_t row[ENTRY_BYTES];
    if (fseek(file, CATALOG_HEADER, SEEK_SET) != 0) status = LW_V6_LIB_IO;
    bool found = false;
    for (uint32_t i = 0; i < info->count && status == LW_V6_LIB_OK; ++i) {
        status = read_exact(file, row, sizeof(row));
        if (status == LW_V6_LIB_OK && get_u32(row) == id) {
            found = decode_catalog_row(entry, row, shelf, info->version);
            if (!found) status = LW_V6_LIB_CORRUPT;
            break;
        }
    }
    (void)fclose(file);
    if (!found) memset(entry, 0, sizeof(*entry));
    return status == LW_V6_LIB_OK && !found ? LW_V6_LIB_MISSING : status;
}

typedef struct {
    uint32_t length, pages, chapters;
} book_index_t;

static FILE *open_index(const lw_v6_library_t *library, const lw_v6_library_entry_t *book,
                        book_index_t *info, lw_v6_library_status_t *status)
{
    char path[PATH_BYTES];
    if (!book_path(path, library, book, "index.lwt")) {
        *status = LW_V6_LIB_INVALID;
        return NULL;
    }
    FILE *file = open_file(path, "rb", status);
    if (!file) return NULL;
    uint8_t header[INDEX_HEADER];
    *status = read_exact(file, header, sizeof(header));
    if (*status == LW_V6_LIB_OK) {
        info->length = get_u32(header + 4);
        info->pages = get_u32(header + 8);
        info->chapters = get_u32(header + 12);
        if (memcmp(header, "LWT1", 4) != 0 || !info->length || !info->pages ||
            !info->chapters || info->chapters > info->pages) {
            *status = LW_V6_LIB_CORRUPT;
        } else if (info->length > MAX_BOOK_BYTES || info->pages > MAX_INDEX_PAGES) {
            *status = LW_V6_LIB_LIMIT;
        }
    }
    if (*status == LW_V6_LIB_OK) {
        *status = expect_size(file, INDEX_HEADER + info->pages * SPAN_BYTES + info->chapters * 4u);
    }
    if (*status != LW_V6_LIB_OK) {
        (void)fclose(file);
        return NULL;
    }
    return file;
}

static lw_v6_library_status_t index_span(FILE *file, const book_index_t *index,
                                         uint32_t page, uint32_t *begin,
                                         uint32_t *middle, uint32_t *end)
{
    if (page >= index->pages) return LW_V6_LIB_OUT_OF_RANGE;
    /* Read neighbours in the same block to catch gaps, overlaps and chapter jumps. */
    const unsigned before = page > 0;
    const unsigned after = page + 1u < index->pages;
    uint8_t data[SPAN_BYTES * 3];
    lw_v6_library_status_t status = seek_read(file, INDEX_HEADER + (page - before) * SPAN_BYTES,
                                               data, (before + 1 + after) * SPAN_BYTES);
    if (status != LW_V6_LIB_OK) return status;
    const uint8_t *span = data + before * SPAN_BYTES;
    *begin = get_u32(span);
    *middle = get_u32(span + 4);
    *end = get_u32(span + 8);
    if (*begin > *middle || *middle > *end || *begin >= *end ||
        *end > index->length || (before ? get_u32(data + 8) : 0) != *begin ||
        (after ? get_u32(span + SPAN_BYTES) : index->length) != *end) {
        return LW_V6_LIB_CORRUPT;
    }
    return *end - *begin > LW_V6_LIBRARY_PAGE_BYTES ? LW_V6_LIB_LIMIT : LW_V6_LIB_OK;
}

lw_v6_library_status_t lw_v6_library_read(const lw_v6_library_t *library,
                                         const lw_v6_library_entry_t *entry, uint32_t page,
                                         lw_v6_library_page_t *out)
{
    if (!out) return LW_V6_LIB_INVALID;
    memset(out, 0, sizeof(*out));
    lw_v6_library_status_t status;
    book_index_t index = {0};
    FILE *file = open_index(library, entry, &index, &status);
    if (!file) return status;
    uint32_t begin, middle, end;
    status = index_span(file, &index, page, &begin, &middle, &end);
    (void)fclose(file);
    if (status != LW_V6_LIB_OK) return status;

    char path[PATH_BYTES];
    if (!book_path(path, library, entry, "original.txt")) return LW_V6_LIB_INVALID;
    file = open_file(path, "rb", &status);
    if (!file) return status;
    status = expect_size(file, index.length);
    if (status == LW_V6_LIB_OK) status = seek_read(file, begin, out->text, end - begin);
    (void)fclose(file);
    if (status != LW_V6_LIB_OK || !valid_utf8(out->text, middle - begin, true) ||
        !valid_utf8(out->text + (middle - begin), end - middle, true)) {
        memset(out, 0, sizeof(*out));
        return status != LW_V6_LIB_OK ? status : LW_V6_LIB_CORRUPT;
    }
    out->book_id = entry->id;
    out->revision = entry->revision;
    out->page = page;
    out->page_count = index.pages;
    out->chapter_count = index.chapters;
    out->begin = begin;
    out->end = end;
    out->page_crc32 = crc32(out->text, end - begin);
    out->middle = (uint16_t)(middle - begin);
    out->length = (uint16_t)(end - begin);
    return LW_V6_LIB_OK;
}

lw_v6_library_status_t lw_v6_library_chapter(const lw_v6_library_t *library,
                                            const lw_v6_library_entry_t *entry, uint32_t chapter,
                                            uint32_t *page)
{
    if (!page) return LW_V6_LIB_INVALID;
    lw_v6_library_status_t status;
    book_index_t index = {0};
    FILE *file = open_index(library, entry, &index, &status);
    if (!file) return status;
    if (chapter >= index.chapters) {
        status = LW_V6_LIB_OUT_OF_RANGE;
    } else {
        uint8_t row[4];
        status = seek_read(file, INDEX_HEADER + index.pages * SPAN_BYTES + chapter * 4u,
                           row, sizeof(row));
        if (status == LW_V6_LIB_OK) {
            const uint32_t value = get_u32(row);
            if (value >= index.pages || (!chapter && value != 0)) status = LW_V6_LIB_CORRUPT;
            else *page = value;
        }
    }
    (void)fclose(file);
    return status;
}

typedef struct {
    uint32_t sequence, page_count;
    lw_v6_library_user_progress_t progress;
    unsigned slot;
} progress_record_t;

static bool progress_path(char path[PATH_BYTES], const lw_v6_library_t *library,
                          const lw_v6_library_entry_t *entry, const char *suffix)
{
    if (!entry || !entry->id || !shelf_valid(entry->shelf)) return false;
    char file[48];
    const int length = snprintf(file, sizeof(file), "%u-%08lx-%08lx.%s", (unsigned)entry->shelf,
                                (unsigned long)entry->id, (unsigned long)entry->revision, suffix);
    return length > 0 && (size_t)length < sizeof(file) &&
           path_in_books(path, library, "v6-progress/", file);
}

static bool progress_valid(uint32_t pages, const lw_v6_library_user_progress_t *progress)
{
    return pages && pages <= MAX_INDEX_PAGES && progress->page < pages &&
           (progress->bookmark == LW_V6_LIBRARY_NO_BOOKMARK || progress->bookmark < pages);
}

static lw_v6_library_status_t read_progress(const char *path, const lw_v6_library_entry_t *entry,
                                            progress_record_t *record)
{
    lw_v6_library_status_t status;
    FILE *file = open_file(path, "rb", &status);
    if (!file) return status;
    uint8_t data[PROGRESS_BYTES];
    status = read_exact(file, data, sizeof(data));
    if (status == LW_V6_LIB_OK && fgetc(file) != EOF) status = LW_V6_LIB_CORRUPT;
    if (ferror(file)) status = LW_V6_LIB_IO;
    (void)fclose(file);
    if (status != LW_V6_LIB_OK) return status;
    record->sequence = get_u32(data + 4);
    record->page_count = get_u32(data + 20);
    record->progress.page = get_u32(data + 24);
    record->progress.bookmark = get_u32(data + 28);
    if (memcmp(data, "LWP6", 4) != 0 || !record->sequence ||
        get_u32(data + 8) != entry->id || get_u32(data + 12) != entry->revision ||
        get_u32(data + 16) != (unsigned)entry->shelf ||
        get_u32(data + 32) != crc32(data, 32) ||
        !progress_valid(record->page_count, &record->progress)) return LW_V6_LIB_CORRUPT;
    return LW_V6_LIB_OK;
}

static bool same_progress(const lw_v6_library_user_progress_t *a,
                          const lw_v6_library_user_progress_t *b)
{
    return a->page == b->page && a->bookmark == b->bookmark;
}

static lw_v6_library_status_t select_progress(const lw_v6_library_t *library,
                                              const lw_v6_library_entry_t *entry,
                                              progress_record_t *record)
{
    lw_v6_library_status_t failure = LW_V6_LIB_MISSING;
    memset(record, 0, sizeof(*record));
    for (unsigned slot = 0; slot < 2; ++slot) {
        char path[PATH_BYTES];
        if (!progress_path(path, library, entry, slot ? "b" : "a")) return LW_V6_LIB_INVALID;
        progress_record_t candidate = {.slot = slot};
        const lw_v6_library_status_t status = read_progress(path, entry, &candidate);
        if (status == LW_V6_LIB_OK) {
            if (candidate.sequence == record->sequence &&
                (candidate.page_count != record->page_count ||
                 !same_progress(&candidate.progress, &record->progress))) return LW_V6_LIB_CORRUPT;
            if (candidate.sequence > record->sequence) *record = candidate;
        } else if (status == LW_V6_LIB_IO || (failure == LW_V6_LIB_MISSING && status != failure)) {
            failure = status;
        }
    }
    return record->sequence ? LW_V6_LIB_OK : failure;
}

lw_v6_library_status_t lw_v6_library_user_load(const lw_v6_library_t *library,
                                              const lw_v6_library_entry_t *entry,
                                              lw_v6_library_user_progress_t *progress)
{
    if (!progress) return LW_V6_LIB_INVALID;
    *progress = (lw_v6_library_user_progress_t){0, LW_V6_LIBRARY_NO_BOOKMARK};
    progress_record_t record;
    const lw_v6_library_status_t status = select_progress(library, entry, &record);
    if (status == LW_V6_LIB_OK) *progress = record.progress;
    return status;
}

static bool make_progress_dir(const lw_v6_library_t *library)
{
    char path[PATH_BYTES];
    if (!path_in_books(path, library, "", "v6-progress")) return false;
#ifdef _WIN32
    if (_mkdir(path) != 0 && errno != EEXIST) return false;
#else
    if (mkdir(path, 0700) != 0 && errno != EEXIST) return false;
#endif
    struct stat info;
    return stat(path, &info) == 0 && (info.st_mode & S_IFMT) == S_IFDIR;
}

static bool sync_file(FILE *file)
{
    if (fflush(file) != 0) return false;
#ifdef _WIN32
    return _commit(_fileno(file)) == 0;
#else
    return fsync(fileno(file)) == 0;
#endif
}

lw_v6_library_status_t lw_v6_library_user_save(const lw_v6_library_t *library,
                                              const lw_v6_library_entry_t *entry,
                                              uint32_t page_count,
                                              const lw_v6_library_user_progress_t *progress)
{
    if (!progress || !progress_valid(page_count, progress)) return LW_V6_LIB_INVALID;
    progress_record_t current;
    lw_v6_library_status_t status = select_progress(library, entry, &current);
    if (status == LW_V6_LIB_OK && current.page_count == page_count &&
        same_progress(&current.progress, progress)) return LW_V6_LIB_OK;
    if (status != LW_V6_LIB_OK && status != LW_V6_LIB_MISSING) return status;
    if (current.sequence == UINT32_MAX) return LW_V6_LIB_LIMIT;
    if (!make_progress_dir(library)) return LW_V6_LIB_IO;

    char pending[PATH_BYTES], destination[PATH_BYTES];
    if (!progress_path(pending, library, entry, "pending") ||
        !progress_path(destination, library, entry, current.sequence && !current.slot ? "b" : "a"))
        return LW_V6_LIB_INVALID;

    /* FAT can require removing the destination before rename. Only the inactive
     * slot is replaceable. The current checked position remains recoverable. */
    uint8_t data[PROGRESS_BYTES] = {'L', 'W', 'P', '6'};
    put_u32(data + 4, current.sequence + 1u);
    put_u32(data + 8, entry->id);
    put_u32(data + 12, entry->revision);
    put_u32(data + 16, (uint32_t)entry->shelf);
    put_u32(data + 20, page_count);
    put_u32(data + 24, progress->page);
    put_u32(data + 28, progress->bookmark);
    put_u32(data + 32, crc32(data, 32));

    /* On newlib, fopen("wbx") support varies. Remove a stale stage first;
     * neither write nor failure ever truncates a committed file. */
    if ((remove(pending) != 0 && errno != ENOENT)) return LW_V6_LIB_IO;
    FILE *file = open_file(pending, "wb", &status);
    if (!file) return LW_V6_LIB_IO;
    bool ok = fwrite(data, 1, sizeof(data), file) == sizeof(data) && sync_file(file);
    if (fclose(file) != 0) ok = false;
    progress_record_t checked = {0};
    if (!ok || read_progress(pending, entry, &checked) != LW_V6_LIB_OK ||
        checked.sequence != current.sequence + 1u || checked.page_count != page_count ||
        !same_progress(&checked.progress, progress)) {
        (void)remove(pending);
        return LW_V6_LIB_IO;
    }
    if ((remove(destination) != 0 && errno != ENOENT) || rename(pending, destination) != 0) {
        (void)remove(pending);
        return LW_V6_LIB_IO;
    }
    return LW_V6_LIB_OK;
}
