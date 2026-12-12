/* Real filesystem tests with an isolated UTF-8 fixture. */
#include "lw_v6_library.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <direct.h>
#include <process.h>
#define test_mkdir(path) _mkdir(path)
#define test_pid() _getpid()
#else
#include <unistd.h>
#include <sys/stat.h>
#define test_mkdir(path) mkdir(path, 0700)
#define test_pid() getpid()
#endif

#define CHECK(test) do { if (!(test)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #test); exit(1); } } while (0)

static const char *const fixture_text[] = {
    "春风过竹径，雨后石上有青苔。\n",
    "夏夜庭院里，树叶接住了微凉的风。\n",
    "折页上的手记：今天观察到蜻蜓停在池边。\n"
};

static void u32(uint8_t *dest, uint32_t data)
{
    for (unsigned i = 0; i < 4; ++i) dest[i] = (uint8_t)(data >> (8u * i));
}

static uint32_t checksum(const void *data, size_t length)
{
    uint32_t crc = UINT32_MAX;
    const uint8_t *bytes = data;
    for (size_t i = 0; i < length; ++i) {
        crc ^= bytes[i];
        for (unsigned bit = 0; bit < 8; ++bit)
            crc = (crc >> 1) ^ ((crc & 1u) ? 0xedb88320u : 0);
    }
    return ~crc;
}

static void path(char out[384], const char *root, const char *subpath)
{
    const int length = snprintf(out, 384, "%s/%s", root, subpath);
    CHECK(length > 0 && length < 384);
}

static void clean_write(const char *name, const void *data, size_t bytes)
{
    FILE *file = fopen(name, "wb");
    CHECK(file != NULL);
    CHECK(fwrite(data, 1, bytes, file) == bytes);
    CHECK(fclose(file) == 0);
}

int main(int argc, char **argv)
{
    if (argc != 2) {
        fprintf(stderr, "usage: test_v6_library <existing scratch directory>\n");
        return 1;
    }
    char rel[48], root[384], out[384], catalog_path[384], body_path[384], index_path[384];
    (void)snprintf(rel, sizeof(rel), "v6-lib-test-%ld", (long)test_pid());
    path(root, argv[1], rel);
    CHECK(test_mkdir(root) == 0);
    path(out, root, "books");
    CHECK(test_mkdir(out) == 0);
    path(out, root, "books/v6-local");
    CHECK(test_mkdir(out) == 0);
    path(out, root, "books/v6-local/fixture-woodland");
    CHECK(test_mkdir(out) == 0);
    path(catalog_path, root, "books/library-local-v1.bin");
    path(index_path, root, "books/v6-local/fixture-woodland/index.lwt");
    path(body_path, root, "books/v6-local/fixture-woodland/original.txt");

    unsigned offset = 0;
    uint8_t index[16 + 3 * 12 + 2 * 4] = {'L', 'W', 'T', '1'};
    char body[768];
    for (unsigned i = 0; i < 3; ++i) {
        const unsigned bytes = (unsigned)strlen(fixture_text[i]);
        memcpy(body + offset, fixture_text[i], bytes);
        u32(index + 16 + 12 * i, offset);
        u32(index + 16 + 12 * i + 4, offset + 3);
        offset += bytes;
        u32(index + 16 + 12 * i + 8, offset);
    }
    u32(index + 4, offset);
    u32(index + 8, 3);
    u32(index + 12, 2);
    u32(index + 16 + 3 * 12 + 4, 2);
    clean_write(body_path, body, offset);
    clean_write(index_path, index, sizeof(index));

    uint8_t catalog[16 + 188] = {'L', 'W', 'L', '1'};
    const uint32_t fixture_id = 0x173a12a1u;
    const uint32_t fixture_revision = checksum(body, offset);
    u32(catalog + 8, 1);
    u32(catalog + 16, fixture_id);
    u32(catalog + 20, fixture_revision);
    memcpy(catalog + 28, "fixture-woodland", sizeof("fixture-woodland"));
    memcpy(catalog + 76, "庭院观察手记", sizeof("庭院观察手记"));
    memcpy(catalog + 172, "科技与生活", sizeof("科技与生活"));
    const uint32_t crc = checksum(catalog + 16, 188);
    u32(catalog + 4, crc);
    u32(catalog + 12, crc);
    clean_write(catalog_path, catalog, sizeof(catalog));

    lw_v6_library_t library;
    CHECK(lw_v6_library_init(&library, root));
    CHECK(lw_v6_library_count(&library, LW_V6_SHELF_PUBLIC) == 0);
    CHECK(lw_v6_library_count(&library, LW_V6_SHELF_LOCAL) == 1);
    lw_v6_library_entry_t entry;
    CHECK(lw_v6_library_entry(&library, LW_V6_SHELF_LOCAL, 1, &entry) == LW_V6_LIB_OUT_OF_RANGE);
    CHECK(lw_v6_library_find(&library, LW_V6_SHELF_LOCAL, fixture_id + 1, &entry) == LW_V6_LIB_MISSING);
    CHECK(lw_v6_library_find(&library, LW_V6_SHELF_LOCAL, fixture_id, &entry) == LW_V6_LIB_OK);
    CHECK(entry.id == fixture_id && entry.revision == fixture_revision && !entry.model_public);
    CHECK(entry.source == LW_V6_SOURCE_LOCAL && entry.topic == LW_V6_TOPIC_NATURE_TECH);

    lw_v6_library_page_t page;
    CHECK(lw_v6_library_read(&library, &entry, 1, &page) == LW_V6_LIB_OK);
    CHECK(page.book_id == fixture_id && page.revision == fixture_revision);
    CHECK(page.page == 1 && page.page_count == 3 && page.chapter_count == 2);
    CHECK(page.page_crc32 == checksum(fixture_text[1], strlen(fixture_text[1])));
    CHECK(page.end - page.begin == strlen(fixture_text[1]));
    CHECK(strcmp(page.text, fixture_text[1]) == 0);
    CHECK(lw_v6_library_read(&library, &entry, 3, &page) == LW_V6_LIB_OUT_OF_RANGE);
    CHECK(page.length == 0 && page.book_id == 0);
    uint32_t chapter_page = 0;
    CHECK(lw_v6_library_chapter(&library, &entry, 1, &chapter_page) == LW_V6_LIB_OK);
    CHECK(chapter_page == 2);
    CHECK(lw_v6_library_chapter(&library, &entry, 2, &chapter_page) == LW_V6_LIB_OUT_OF_RANGE);

    lw_v6_library_entry_t escaped = entry;
    (void)strcpy(escaped.slug, "../library-v1.bin");
    CHECK(lw_v6_library_read(&library, &escaped, 0, &page) == LW_V6_LIB_INVALID);
    CHECK(page.length == 0);

    u32(index + 20, 2); /* Split a valid multibyte codepoint. */
    clean_write(index_path, index, sizeof(index));
    CHECK(lw_v6_library_read(&library, &entry, 0, &page) == LW_V6_LIB_CORRUPT);
    CHECK(page.length == 0 && page.page_crc32 == 0);
    u32(index + 20, 3);
    clean_write(index_path, index, sizeof(index));
    body[3] = (char)0xc0; /* Invalid overlong UTF-8 lead in the right half. */
    clean_write(body_path, body, offset);
    CHECK(lw_v6_library_read(&library, &entry, 0, &page) == LW_V6_LIB_CORRUPT);
    memcpy(body, fixture_text[0], strlen(fixture_text[0]));
    clean_write(body_path, body, offset - 1);
    CHECK(lw_v6_library_read(&library, &entry, 0, &page) == LW_V6_LIB_CORRUPT);
    CHECK(page.length == 0);
    CHECK(remove(body_path) == 0);
    CHECK(lw_v6_library_read(&library, &entry, 0, &page) == LW_V6_LIB_MISSING);
    clean_write(body_path, body, offset);

    lw_v6_library_user_progress_t progress;
    CHECK(lw_v6_library_user_load(&library, &entry, &progress) == LW_V6_LIB_MISSING);
    CHECK(progress.page == 0 && progress.bookmark == LW_V6_LIBRARY_NO_BOOKMARK);
    progress = (lw_v6_library_user_progress_t){1, 1};
    CHECK(lw_v6_library_user_save(&library, &entry, 3, &progress) == LW_V6_LIB_OK);
    progress.page = 2;
    CHECK(lw_v6_library_user_save(&library, &entry, 3, &progress) == LW_V6_LIB_OK);
    CHECK(lw_v6_library_init(&library, library.root));
    CHECK(lw_v6_library_user_load(&library, &entry, &progress) == LW_V6_LIB_OK);
    CHECK(progress.page == 2 && progress.bookmark == 1);

    char record[100];
    (void)snprintf(record, sizeof(record), "books/v6-progress/2-%08lx-%08lx.b",
                   (unsigned long)fixture_id, (unsigned long)fixture_revision);
    path(out, root, record);
    clean_write(out, "cut off mid-write", 17);
    CHECK(lw_v6_library_user_load(&library, &entry, &progress) == LW_V6_LIB_OK);
    CHECK(progress.page == 1 && progress.bookmark == 1);
    record[strlen(record) - 1] = 'a';
    path(out, root, record);
    clean_write(out, "second failed slot", 18);
    CHECK(lw_v6_library_user_load(&library, &entry, &progress) == LW_V6_LIB_CORRUPT);
    CHECK(lw_v6_library_user_save(&library, &entry, 3, &progress) == LW_V6_LIB_CORRUPT);
    char retained[19] = {0};
    FILE *file = fopen(out, "rb");
    CHECK(file && fread(retained, 1, 18, file) == 18 && fclose(file) == 0);
    CHECK(strcmp(retained, "second failed slot") == 0);

    lw_v6_library_entry_t changed = entry;
    ++changed.revision;
    CHECK(lw_v6_library_user_load(&library, &changed, &progress) == LW_V6_LIB_MISSING);
    CHECK(progress.page == 0 && progress.bookmark == LW_V6_LIBRARY_NO_BOOKMARK);

    catalog[100] ^= 0x81u;
    clean_write(catalog_path, catalog, sizeof(catalog));
    CHECK(lw_v6_library_init(&library, root));
    CHECK(library.catalogs[LW_V6_SHELF_LOCAL].status == LW_V6_LIB_CORRUPT);
    CHECK(lw_v6_library_count(&library, LW_V6_SHELF_LOCAL) == 0);
    puts("Native library body, typed sources, UTF-8, indices, bounds and TF A/B corruption tests passed.");
    return 0;
}
