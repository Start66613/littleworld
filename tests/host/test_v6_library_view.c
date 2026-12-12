/* Drive real LVGL pointer events against the reviewed public 128-book archive. */
#include "host_display.h"
#include "lw_v6_reader.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#else
#include <unistd.h>
#include <time.h>
#endif

#define CHECK(test) do { if (!(test)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #test); exit(1); } } while (0)

#ifdef _WIN32
/* The capture path reads the framebuffer directly, without an OS window. */
void lw_host_window_present(const lv_area_t *area, const uint16_t *pixels)
{
    (void)area;
    (void)pixels;
}
#endif

static void pause_ms(unsigned ms)
{
#ifdef _WIN32
    Sleep(ms);
#else
    const struct timespec time = {(time_t)(ms / 1000u), (long)(ms % 1000u) * 1000000L};
    (void)nanosleep(&time, NULL);
#endif
}

static void pump(unsigned duration)
{
    const uint32_t started = lv_tick_get();
    do {
        (void)lv_timer_handler();
        pause_ms(4);
    } while (lv_tick_elaps(started) < duration);
}

static lv_obj_t *find_text(lv_obj_t *root, const char *expected)
{
    if (lv_obj_check_type(root, &lv_label_class) && strcmp(lv_label_get_text(root), expected) == 0) {
        return root;
    }
    const uint32_t count = lv_obj_get_child_count(root);
    for (uint32_t i = 0; i < count; ++i) {
        lv_obj_t *found = find_text(lv_obj_get_child(root, (int32_t)i), expected);
        if (found) return found;
    }
    return NULL;
}

static bool wait_for(lv_obj_t *root, const char *expected, unsigned timeout)
{
    const uint32_t started = lv_tick_get();
    do {
        pump(30);
        if (find_text(root, expected)) return true;
    } while (lv_tick_elaps(started) < timeout);
    fprintf(stderr, "missing LVGL label: %s\n", expected);
    return false;
}

static void pin(int x, int y, bool pressed)
{
    lw_host_pointer_t *touch = lw_host_pointer();
    touch->x = x;
    touch->y = y;
    touch->pressed = pressed;
}

static void tap(int x, int y)
{
    pin(x, y, true);
    pump(80);
    pin(x, y, false);
    pump(170);
}

static void drag_up(void)
{
    pin(483, 375, true);
    pump(90);
    for (int i = 1; i <= 8; ++i) {
        pin(483, 375 - 17 * i, true);
        pump(42);
    }
    pin(483, 239, false);
    pump(200);
}

static void capture(const char *prefix, const char *name)
{
    if (!prefix) return;
    char path[384];
    const int length = snprintf(path, sizeof(path), "%s-%s.bmp", prefix, name);
    CHECK(length > 0 && length < (int)sizeof(path));
    pin(1, 1, false);
    pump(160);
    CHECK(lw_host_screenshot_bmp(path) == 0);
}

int main(int argc, char **argv)
{
    if (argc < 2 || argc > 3) {
        fprintf(stderr, "usage: test_v6_library_view <writable public test root> [capture prefix]\n");
        return 1;
    }
    lw_v6_library_t library;
    CHECK(lw_v6_library_init(&library, argv[1]));
    CHECK(lw_v6_library_count(&library, LW_V6_SHELF_PUBLIC) == 128);
    lw_v6_library_entry_t title;
    CHECK(lw_v6_library_entry(&library, LW_V6_SHELF_PUBLIC, 0, &title) == LW_V6_LIB_OK);
    CHECK(title.model_public && title.source == LW_V6_SOURCE_FICTION);
    CHECK(strcmp(title.title, "三國志演義") == 0);
    lw_v6_library_page_t first, second;
    CHECK(lw_v6_library_read(&library, &title, 0, &first) == LW_V6_LIB_OK);
    CHECK(lw_v6_library_read(&library, &title, 1, &second) == LW_V6_LIB_OK);
    CHECK(first.page_crc32 && second.page_crc32 && first.page_crc32 != second.page_crc32);

    /* Write to a separate writable test card. Establish a stable starting page. */
    lw_v6_library_user_progress_t progress = {0, LW_V6_LIBRARY_NO_BOOKMARK};
    CHECK(lw_v6_library_user_save(&library, &title, first.page_count, &progress) == LW_V6_LIB_OK);

    CHECK(lw_host_display_init() != NULL);
    lv_obj_t *root = lv_screen_active();
    lv_obj_set_style_bg_color(root, lv_color_hex(0x9c755a), 0);
    CHECK(lw_v6_reader_open(root, &library));
    CHECK(wait_for(root, title.title, 4000));

    /* Wait for the PSRAM atlas equivalent and test a critical rare glyph. */
    lv_font_glyph_dsc_t glyph;
    for (unsigned i = 0; i < 100; ++i) {
        pump(30);
        if (lv_font_get_glyph_dsc(lw_v6_reader_font(), &glyph, 0x67b6u, 0) &&
            glyph.format == LV_FONT_GLYPH_FORMAT_A2) break;
    }
    CHECK(lv_font_get_glyph_dsc(lw_v6_reader_font(), &glyph, 0x67b6u, 0));
    CHECK(glyph.format == LV_FONT_GLYPH_FORMAT_A2);
    CHECK(lv_font_get_glyph_dsc(lw_v6_reader_font(), &glyph, 0x9b31u, 0) && glyph.box_w > 0);
    capture(argc == 3 ? argv[2] : NULL, "01-public-shelf");

    tap(218, 125);
    CHECK(wait_for(root, first.text, 2600));
    capture(argc == 3 ? argv[2] : NULL, "02-real-first-page");

    drag_up();
    CHECK(wait_for(root, second.text, 2600));
    CHECK(lw_v6_library_user_load(&library, &title, &progress) == LW_V6_LIB_OK);
    CHECK(progress.page == 1 && progress.bookmark == LW_V6_LIBRARY_NO_BOOKMARK);
    tap(730, 553);
    pump(120);
    CHECK(lw_v6_library_user_load(&library, &title, &progress) == LW_V6_LIB_OK);
    CHECK(progress.page == 1 && progress.bookmark == 1);
    capture(argc == 3 ? argv[2] : NULL, "03-bookmarked-page");

    tap(933, 46);
    CHECK(!lw_v6_reader_active());
    pump(200);
    CHECK(lw_v6_library_init(&library, argv[1]));
    CHECK(lw_v6_reader_open(root, &library));
    CHECK(wait_for(root, title.title, 4000));
    tap(218, 125);
    CHECK(wait_for(root, second.text, 2600));
    CHECK(lw_v6_reader_active());

    tap(84, 553);
    CHECK(wait_for(root, first.text, 2600));
    tap(289, 553);
    CHECK(wait_for(root, second.text, 2600));
    lw_v6_reader_close();
    pump(180);

    lv_obj_t *preview = lw_v6_reader_preview(root, &library, &title, &second);
    CHECK(preview != NULL);
    lv_obj_center(preview);
    CHECK(wait_for(root, second.text, 2600));
    pump(350);
    capture(argc == 3 ? argv[2] : NULL, "04-actual-content-preview");
    lv_obj_delete(preview);
    pump(160);
    puts("Native LVGL reader passed real glyphs, pointer swipe, page bookmark, reopen restoration and content preview.");
    return 0;
}
