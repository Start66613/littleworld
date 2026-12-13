#include "lw_v6_reader.h"
#include "lw_v6_reader_font.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef ESP_PLATFORM
#include "esp_heap_caps.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#endif
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <process.h>
#else
#include <stdatomic.h>
#ifndef ESP_PLATFORM
#include <pthread.h>
#endif
#endif

enum { BOOKS_PER_SHELF_PAGE = 12, FONT_LABELS = 64 };

typedef enum {
    JOB_NONE, JOB_SHELF, JOB_OPEN, JOB_PAGE, JOB_CHAPTER, JOB_SAVE, JOB_FONT
} job_type_t;

typedef enum {
    ACTION_CLOSE = 1, ACTION_SHELF, ACTION_PUBLIC, ACTION_NEWS, ACTION_LOCAL,
    ACTION_PREV, ACTION_NEXT, ACTION_MARK, ACTION_JUMP,
    ACTION_CHAPTER_PREV, ACTION_CHAPTER_NEXT, ACTION_BOOK = 32
} reader_action_t;

typedef struct {
    lw_v6_library_entry_t books[BOOKS_PER_SHELF_PAGE];
    bool available[BOOKS_PER_SHELF_PAGE];
    unsigned count;
} shelf_page_t;

typedef struct {
    job_type_t type;
    uint32_t view_epoch;
    lw_v6_library_t library;
    lw_v6_library_shelf_t shelf;
    lw_v6_library_entry_t book;
    lw_v6_library_user_progress_t progress;
    uint32_t at;
    uint32_t pages;
    uint32_t chapters;
    bool forward;
    lw_v6_library_status_t status, saved;
    union {
        shelf_page_t shelf_page;
        lw_v6_library_page_t page;
        lw_v6_reader_font_data_t *font;
    } result;
} reader_job_t;

enum { WORKER_IDLE, WORKER_BUSY, WORKER_DONE };

#ifdef _WIN32
static volatile LONG worker_phase;
static unsigned phase_get(void) { return (unsigned)InterlockedCompareExchange(&worker_phase, 0, 0); }
static void phase_set(unsigned phase) { (void)InterlockedExchange(&worker_phase, (LONG)phase); }
#else
static atomic_uint worker_phase;
static unsigned phase_get(void) { return atomic_load_explicit(&worker_phase, memory_order_acquire); }
static void phase_set(unsigned phase) { atomic_store_explicit(&worker_phase, phase, memory_order_release); }
#endif

static reader_job_t job;
static lv_timer_t *poll_timer;

static struct {
    const lw_v6_library_t *library;
    uint32_t epoch;
    lv_obj_t *overlay;
    lv_obj_t *header;
    lv_obj_t *title;
    lv_obj_t *stage;
    lv_obj_t *footer;
    lv_obj_t *status;
    lv_obj_t *status_container;
    lv_obj_t *scroller;
    lv_obj_t *mark_button, *jump_button;
    lw_v6_library_entry_t book;
    lw_v6_library_user_progress_t progress;
    lw_v6_library_page_t page;
    unsigned page_slot;
    char page_text[2][LW_V6_LIBRARY_PAGE_BYTES + 1u];
    shelf_page_t list;
    lw_v6_library_shelf_t shelf;
    uint32_t shelf_at;
    bool reading;
    bool loaded;
    bool needs_shelf;
    reader_action_t queued_action;
    bool press_started;
    bool press_at_top, press_at_bottom;
    lv_point_t pressed;
} view;

static struct {
    lw_v6_reader_font_data_t *loaded;
    char root[LW_V6_LIBRARY_ROOT_MAX];
    unsigned users;
    bool attempted;
    lv_obj_t *labels[FONT_LABELS];
} atlas;

static const uint32_t C_PARCHMENT = 0xf0e4d2;
static const uint32_t C_PAPER = 0xfff8e9;
static const uint32_t C_CARD = 0xf8eedf;
static const uint32_t C_INK = 0x423227;
static const uint32_t C_SOFT = 0x775f51;
static const uint32_t C_BORDER = 0xd3b79a;
static const uint32_t C_ACCENT = 0x884f3b;

static void reader_poll(lv_timer_t *timer);
static void handle_action(lv_event_t *event);
static void perform_action(reader_action_t action);
static void show_shelf(void);
static void show_read_page(void);

const lv_font_t *lw_v6_reader_font(void)
{
    return lw_v6_reader_font_view(atlas.loaded);
}

static void drop_label(lv_event_t *event)
{
    const unsigned index = (unsigned)(uintptr_t)lv_event_get_user_data(event);
    atlas.labels[index] = NULL;
}

static void style_font(lv_obj_t *label)
{
    lv_obj_set_style_text_font(label, lw_v6_reader_font(), LV_PART_MAIN);
    for (unsigned i = 0; i < FONT_LABELS; ++i) {
        if (!atlas.labels[i]) {
            atlas.labels[i] = label;
            lv_obj_add_event_cb(label, drop_label, LV_EVENT_DELETE, (void *)(uintptr_t)i);
            return;
        }
    }
}

static void detach_font(lv_event_t *event)
{
    (void)event;
    if (atlas.users) --atlas.users;
}

static bool ensure_timer(void)
{
    if (!poll_timer) poll_timer = lv_timer_create(reader_poll, 33, NULL);
    return poll_timer != NULL;
}

bool lw_v6_reader_hold(lv_obj_t *owner, const lw_v6_library_t *library)
{
    const char *root = library->root;
    if (!root[0] || !ensure_timer()) return false;
    if (strcmp(atlas.root, root) != 0) {
        if (atlas.users) return false;
        /* Even if an earlier root finishes loading, only the live root owns it. */
        lw_v6_reader_font_free(atlas.loaded);
        atlas.loaded = NULL;
        atlas.attempted = false;
        memcpy(atlas.root, root, strlen(root) + 1);
    }
    ++atlas.users;
    lv_obj_add_event_cb(owner, detach_font, LV_EVENT_DELETE, NULL);
    return true;
}

static void refresh_fonts(void)
{
    for (unsigned i = 0; i < FONT_LABELS; ++i) {
        if (atlas.labels[i]) lv_obj_set_style_text_font(atlas.labels[i], lw_v6_reader_font(), LV_PART_MAIN);
    }
}

static lw_v6_library_status_t choose_chapter(const reader_job_t *request, uint32_t *destination)
{
    uint32_t lo = 0, hi = request->chapters;
    while (lo < hi) {
        const uint32_t middle = lo + (hi - lo) / 2u;
        uint32_t first = 0;
        const lw_v6_library_status_t status = lw_v6_library_chapter(&request->library, &request->book, middle, &first);
        if (status != LW_V6_LIB_OK) return status;
        if (first <= request->at) lo = middle + 1u;
        else hi = middle;
    }
    if ((request->forward && lo >= request->chapters) || (!request->forward && lo < 2u))
        return LW_V6_LIB_OUT_OF_RANGE;
    return lw_v6_library_chapter(&request->library, &request->book,
                                 request->forward ? lo : lo - 2u, destination);
}

static void perform_job(void)
{
    job.status = LW_V6_LIB_OK;
    switch (job.type) {
        case JOB_SHELF: {
            shelf_page_t *list = &job.result.shelf_page;
            const uint32_t count = lw_v6_library_count(&job.library, job.shelf);
            list->count = job.at < count ? (unsigned)(count - job.at) : 0;
            if (list->count > BOOKS_PER_SHELF_PAGE) list->count = BOOKS_PER_SHELF_PAGE;
            job.status = job.library.catalogs[job.shelf].status;
            for (unsigned i = 0; i < list->count; ++i) {
                const lw_v6_library_status_t status = lw_v6_library_entry(&job.library, job.shelf,
                                                                        job.at + i, &list->books[i]);
                list->available[i] = status == LW_V6_LIB_OK;
                if (status != LW_V6_LIB_OK) job.status = status;
            }
            break;
        }
        case JOB_OPEN:
            job.saved = lw_v6_library_user_load(&job.library, &job.book, &job.progress);
            job.at = job.progress.page;
            job.status = lw_v6_library_read(&job.library, &job.book, job.at, &job.result.page);
            if (job.status == LW_V6_LIB_OUT_OF_RANGE && job.at != 0) {
                job.progress = (lw_v6_library_user_progress_t){0, LW_V6_LIBRARY_NO_BOOKMARK};
                job.saved = LW_V6_LIB_CORRUPT;
                job.status = lw_v6_library_read(&job.library, &job.book, 0, &job.result.page);
            }
            break;
        case JOB_CHAPTER:
            job.status = choose_chapter(&job, &job.at);
            if (job.status == LW_V6_LIB_OK)
                job.status = lw_v6_library_read(&job.library, &job.book, job.at, &job.result.page);
            break;
        case JOB_PAGE:
            job.status = lw_v6_library_read(&job.library, &job.book, job.at, &job.result.page);
            break;
        case JOB_SAVE:
            job.status = lw_v6_library_user_save(&job.library, &job.book, job.pages, &job.progress);
            break;
        case JOB_FONT:
            job.result.font = lw_v6_reader_font_load(job.library.root);
            break;
        case JOB_NONE:
            break;
    }
    phase_set(WORKER_DONE);
}

#ifdef ESP_PLATFORM
static void reader_worker(void *arg)
{
    (void)arg;
    perform_job();
    vTaskDeleteWithCaps(NULL);
}
#elif defined(_WIN32)
static unsigned __stdcall reader_worker(void *arg)
{
    (void)arg;
    perform_job();
    return 0;
}
#else
static void *reader_worker(void *arg)
{
    (void)arg;
    perform_job();
    return NULL;
}
#endif

static bool launch_job(void)
{
    phase_set(WORKER_BUSY);
#ifdef ESP_PLATFORM
    if (xTaskCreateWithCaps(reader_worker, "lw-book-io", 6144, NULL, tskIDLE_PRIORITY + 1, NULL,
                           MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT) == pdPASS) return true;
#elif defined(_WIN32)
    const uintptr_t thread = _beginthreadex(NULL, 0, reader_worker, NULL, 0, NULL);
    if (thread) {
        (void)CloseHandle((HANDLE)thread);
        return true;
    }
#else
    pthread_t thread;
    if (pthread_create(&thread, NULL, reader_worker, NULL) == 0) {
        (void)pthread_detach(thread);
        return true;
    }
#endif
    phase_set(WORKER_IDLE);
    return false;
}

static bool prepare_job(job_type_t type)
{
    if (phase_get() != WORKER_IDLE) return false;
    memset(&job, 0, sizeof(job));
    job.type = type;
    job.view_epoch = view.epoch;
    if (type == JOB_FONT) {
        memcpy(job.library.root, atlas.root, strlen(atlas.root) + 1);
    } else {
        if (!view.overlay || !view.library) return false;
        job.library = *view.library;
        job.shelf = view.shelf;
        job.book = view.book;
        job.progress = view.progress;
        job.pages = view.page.page_count;
        job.chapters = view.page.chapter_count;
    }
    return true;
}

static lv_obj_t *surface(lv_obj_t *parent, int x, int y, int w, int h,
                         uint32_t color, unsigned border_width)
{
    lv_obj_t *surface_object = lv_obj_create(parent);
    lv_obj_remove_style_all(surface_object);
    lv_obj_remove_flag(surface_object, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_pos(surface_object, x, y);
    lv_obj_set_size(surface_object, w, h);
    lv_obj_set_style_bg_color(surface_object, lv_color_hex(color), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(surface_object, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_border_color(surface_object, lv_color_hex(C_BORDER), LV_PART_MAIN);
    lv_obj_set_style_border_width(surface_object, (int32_t)border_width, LV_PART_MAIN);
    lv_obj_set_style_radius(surface_object, (int32_t)(border_width ? 10 : 0), LV_PART_MAIN);
    return surface_object;
}

static lv_obj_t *text_label(lv_obj_t *parent, const char *msg, int x, int y, int width,
                            uint32_t color)
{
    lv_obj_t *label = lv_label_create(parent);
    lv_obj_set_pos(label, x, y);
    if (width) {
        lv_obj_set_width(label, width);
        lv_label_set_long_mode(label, LV_LABEL_LONG_DOT);
    }
    lv_obj_set_style_text_color(label, lv_color_hex(color), LV_PART_MAIN);
    style_font(label);
    lv_label_set_text(label, msg);
    return label;
}

#include "lw_v6_paper_marks.inc"

/* Paint each tiny mark inside an existing hit target. Nothing is attached to
 * the scrolling body, and no extra input objects, timers or layers are needed. */
static void draw_paper_mark(lv_event_t *event)
{
    lv_obj_t *hit = lv_event_get_target_obj(event);
    const unsigned action = (unsigned)(uintptr_t)lv_event_get_user_data(event);
    const bool down = lv_obj_has_state(hit, LV_STATE_PRESSED);
    const bool disabled = lv_obj_has_state(hit, LV_STATE_DISABLED);
    const lv_image_dsc_t *art;
    lv_area_t box;
    lv_obj_get_coords(hit, &box);
    int x = box.x1 + 9;
    int dy = down ? 2 : 0;
    lv_color_t ink = lv_color_hex(0xffcf89);
    if (action >= ACTION_BOOK) {
        static const lv_image_dsc_t *const covers[] = {
            &paper_book0, &paper_book1, &paper_book2, &paper_book3
        };
        art = covers[(action - ACTION_BOOK) % 4u];
    } else if (action == ACTION_SHELF) {
        art = &paper_open;
        x = box.x1 + 11;
    } else if (action == ACTION_MARK) {
        art = &paper_flag;
        x = box.x1 + 12;
        ink = lv_obj_get_style_text_color(hit, LV_PART_MAIN);
    } else {
        const bool next = action == ACTION_NEXT;
        art = next ? &paper_next : &paper_prev;
        const int step = down ? 2 : 0;
        x = box.x1 + (lv_area_get_width(&box) - 10) / 2 + (next ? 34 + step : -34 - step);
        if (disabled) ink = lv_color_hex(C_SOFT);
        dy = 0;
    }
    const int y = box.y1 + (lv_area_get_height(&box) - art->header.h) / 2 + dy;
    const lv_area_t rect = {x, y, x + art->header.w - 1, y + art->header.h - 1};
    lv_draw_image_dsc_t mark;
    lv_draw_image_dsc_init(&mark);
    mark.src = art;
    mark.antialias = false;
    mark.recolor = ink;
    lv_draw_image(lv_event_get_layer(event), &mark, &rect);
}

/* The same pressed finish is applied after toggling a bookmark, not just
 * when constructing the page. Light text never lands on the pale key. */
static void paint_reader_button(lv_obj_t *hit, reader_action_t action, bool selected)
{
    const bool turn = action == ACTION_PREV || action == ACTION_NEXT;
    const uint32_t rest = turn ? 0x283746 : selected ? C_ACCENT : C_CARD;
    const uint32_t held = turn ? 0x425e71 : selected ? 0x693f34 : 0xe7cfad;
    lv_obj_set_style_bg_color(hit, lv_color_hex(rest), LV_PART_MAIN);
    lv_obj_set_style_bg_color(hit, lv_color_hex(held), LV_STATE_PRESSED);
    lv_obj_set_style_text_color(hit, lv_color_hex(turn || selected ? C_PAPER : C_INK), LV_PART_MAIN);
}

static lv_obj_t *button(lv_obj_t *parent, const char *label, int x, int y, int w, int h,
                        reader_action_t action, bool selected, bool enabled)
{
    lv_obj_t *hit = surface(parent, x, y, w, h, C_CARD, 1);
    lv_obj_add_flag(hit, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(hit, handle_action, LV_EVENT_CLICKED, (void *)(uintptr_t)action);
    paint_reader_button(hit, action, selected);
    lv_obj_set_style_bg_color(hit, lv_color_hex(0xe7ddce), LV_STATE_DISABLED);
    lv_obj_set_style_border_color(hit, lv_color_hex(0xd4c7b7), LV_STATE_DISABLED);
    lv_obj_set_style_text_color(hit, lv_color_hex(0x6f6259), LV_STATE_DISABLED);
    if (!enabled) lv_obj_add_state(hit, LV_STATE_DISABLED);
    lv_obj_t *caption = text_label(hit, label, 0, 0, 0, C_INK);
    lv_obj_remove_local_style_prop(caption, LV_STYLE_TEXT_COLOR, LV_PART_MAIN);
    const int offset = action == ACTION_PREV ? 7 : action == ACTION_NEXT ? -7 :
                       action == ACTION_MARK ? 10 : action == ACTION_SHELF ? 15 : 0;
    lv_obj_align(caption, LV_ALIGN_CENTER, offset, 0);
    if (offset) lv_obj_add_event_cb(hit, draw_paper_mark, LV_EVENT_DRAW_MAIN, (void *)(uintptr_t)action);
    return hit;
}


static void show_status(const char *text)
{
    if (!view.status) return;
    lv_label_set_text(view.status, text);
    if (*text) lv_obj_remove_flag(view.status_container, LV_OBJ_FLAG_HIDDEN);
    else lv_obj_add_flag(view.status_container, LV_OBJ_FLAG_HIDDEN);
}

static void reset_content(void)
{
    lv_obj_clean(view.header);
    lv_obj_clean(view.stage);
    lv_obj_clean(view.footer);
    view.title = NULL;
    view.scroller = view.mark_button = view.jump_button = NULL;
    view.press_started = false;
}

static void show_shelf(void)
{
    reset_content();
    view.reading = false;
    view.title = text_label(view.header, "书架", 0, 13, 145, C_INK);
    static const char *tab_words[] = {"公开藏书", "新闻", "本地藏书"};
    for (unsigned n = 0; n < LW_V6_SHELF_COUNT; ++n) {
        (void)button(view.header, tab_words[n], 158 + 126 * (int)n, 5,
                     112, 44, (reader_action_t)(ACTION_PUBLIC + n), (unsigned)view.shelf == n, true);
    }
    (void)button(view.header, "关闭", 842, 5, 102, 44, ACTION_CLOSE, false, true);
    const uint32_t count = lw_v6_library_count(view.library, view.shelf);
    for (unsigned n = 0; n < view.list.count; ++n) {
        const int x = n < 6 ? 13 : 477;
        const int y = 8 + 68 * (int)(n % 6u);
        const char *title = view.list.available[n] ? view.list.books[n].title : "书目无法读取";
        const char *category = view.list.available[n] ? view.list.books[n].category : "";
        lv_obj_t *tile = surface(view.stage, x, y, 452, 62, C_CARD, 1);
        lv_obj_add_flag(tile, LV_OBJ_FLAG_CLICKABLE);
        lv_obj_set_style_bg_color(tile, lv_color_hex(0xe9d6b6), LV_STATE_PRESSED);
        lv_obj_set_style_border_color(tile, lv_color_hex(0xab7550), LV_STATE_PRESSED);
        if (!view.list.available[n]) lv_obj_add_state(tile, LV_STATE_DISABLED);
        lv_obj_add_event_cb(tile, handle_action, LV_EVENT_CLICKED, (void *)(uintptr_t)(ACTION_BOOK + n));
        if (view.list.available[n]) {
            lv_obj_add_event_cb(tile, draw_paper_mark, LV_EVENT_DRAW_MAIN,
                                (void *)(uintptr_t)(ACTION_BOOK + n));
        }
        /* DOT needs a fixed height. The default content height lets long
         * book titles reflow over the category, even after the atlas loads. */
        lv_obj_t *name = text_label(tile, title, 32, 3, 414, C_INK);
        lv_obj_set_height(name, 27);
        (void)text_label(tile, category, 32, 30, 414, C_SOFT);
    }
    if (!view.list.count) {
        const char *message = view.loaded ? "本栏暂无可读内容" : "正在读取书目";
        lv_obj_t *empty = text_label(view.stage, message, 0, 0, 0, C_SOFT);
        lv_obj_center(empty);
    }
    (void)button(view.footer, "上一屏", 0, 1, 112, 44, ACTION_PREV, false, view.shelf_at > 0);
    (void)button(view.footer, "下一屏", 832, 1, 112, 44, ACTION_NEXT, false,
                 view.shelf_at + BOOKS_PER_SHELF_PAGE < count);
    if (count) {
        char number[50];
        const uint32_t pages = (count + BOOKS_PER_SHELF_PAGE - 1u) / BOOKS_PER_SHELF_PAGE;
        (void)snprintf(number, sizeof(number), "%lu / %lu 屏  ·  %lu 部",
                       (unsigned long)(view.shelf_at / BOOKS_PER_SHELF_PAGE + 1u),
                       (unsigned long)pages, (unsigned long)count);
        lv_obj_t *counter = text_label(view.footer, number, 0, 0, 0, C_SOFT);
        lv_obj_center(counter);
    }
}


static bool turn_to(uint32_t page)
{
    if (page >= view.page.page_count || page == view.page.page || !prepare_job(JOB_PAGE)) return false;
    job.at = page;
    if (!launch_job()) {
        show_status("阅读服务暂时不可用");
        return false;
    }
    return true;
}

static void read_swipe(lv_event_t *event)
{
    const lv_event_code_t code = lv_event_get_code(event);
    if (!view.scroller || (code != LV_EVENT_PRESSED && code != LV_EVENT_RELEASED &&
                          code != LV_EVENT_PRESS_LOST)) return;
    lv_indev_t *touch = lv_indev_active();
    if (!touch || lv_indev_get_type(touch) != LV_INDEV_TYPE_POINTER) return;

    if (code == LV_EVENT_PRESSED) {
        lv_indev_get_point(touch, &view.pressed);
        view.press_at_top = lv_obj_get_scroll_top(view.scroller) <= 1;
        view.press_at_bottom = lv_obj_get_scroll_bottom(view.scroller) <= 1;
        view.press_started = true;
    } else if (view.press_started) {
        view.press_started = false;
        if (code == LV_EVENT_PRESS_LOST) return;
        lv_point_t released;
        lv_indev_get_point(touch, &released);
        const int32_t dx = released.x - view.pressed.x;
        const int32_t dy = released.y - view.pressed.y;
        if (abs(dy) < 44 || abs(dy) <= abs(dx)) return;
        if (dy < 0 && view.press_at_bottom && view.page.page + 1u < view.page.page_count) {
            (void)turn_to(view.page.page + 1u);
        } else if (dy > 0 && view.press_at_top && view.page.page > 0) {
            (void)turn_to(view.page.page - 1u);
        }
    }
}

static const char *source_name(lw_v6_library_source_t source)
{
    switch (source) {
        case LW_V6_SOURCE_FICTION: return "小说与故事";
        case LW_V6_SOURCE_LITERATURE: return "文学作品";
        case LW_V6_SOURCE_NEWS: return "新闻报道";
        case LW_V6_SOURCE_LOCAL: return "本地文本";
        case LW_V6_SOURCE_PUBLIC_WORK: return "公开作品";
    }
    return "阅读";
}

static void show_read_page(void)
{
    reset_content();
    view.reading = true;
    (void)button(view.header, "书架", 0, 5, 99, 44, ACTION_SHELF, false, true);
    view.title = text_label(view.header, view.book.title, 119, 1, 690, C_INK);
    char type[90];
    (void)snprintf(type, sizeof(type), "%s  ·  %s", source_name(view.book.source), view.book.category);
    (void)text_label(view.header, type, 119, 26, 660, C_SOFT);
    (void)button(view.header, "关闭", 842, 5, 102, 44, ACTION_CLOSE, false, true);

    lv_obj_t *scroll = surface(view.stage, 2, 3, 938, 419, C_PAPER, 0);
    view.scroller = scroll;
    lv_obj_add_flag(scroll, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_scroll_dir(scroll, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(scroll, LV_SCROLLBAR_MODE_ACTIVE);
    lv_obj_set_style_pad_bottom(scroll, 16, LV_PART_MAIN);
    lv_obj_add_event_cb(scroll, read_swipe, LV_EVENT_ALL, NULL);

    lv_obj_t *body = text_label(scroll, "", 32, 21, 870, C_INK);
    lv_obj_remove_flag(body, LV_OBJ_FLAG_CLICKABLE);
    lv_label_set_long_mode(body, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_line_space(body, 7, LV_PART_MAIN);
    lv_label_set_text_static(body, view.page_text[view.page_slot]);

    const uint32_t page = view.page.page;
    const uint32_t count = view.page.page_count;
    const bool have_bookmark = view.progress.bookmark != LW_V6_LIBRARY_NO_BOOKMARK &&
                               view.progress.bookmark < count;
    (void)button(view.footer, "上一页", 0, 1, 90, 44, ACTION_PREV, false, page > 0);
    (void)button(view.footer, "上一章", 101, 1, 92, 44, ACTION_CHAPTER_PREV, false,
                 page > 0 && view.page.chapter_count > 1);
    view.jump_button = button(view.footer, "到书签", 204, 1, 94, 44, ACTION_JUMP, false,
                 have_bookmark && view.progress.bookmark != page);
    char position[55];
    (void)snprintf(position, sizeof(position), "第 %lu / %lu 页",
                   (unsigned long)(page + 1u), (unsigned long)count);
    lv_obj_t *number = text_label(view.footer, position, 0, 0, 0, C_SOFT);
    lv_obj_center(number);
    view.mark_button = button(view.footer, "书签", 654, 1, 90, 44, ACTION_MARK,
                 have_bookmark && view.progress.bookmark == page, true);
    (void)button(view.footer, "下一章", 755, 1, 88, 44, ACTION_CHAPTER_NEXT, false,
                 page + 1u < count && view.page.chapter_count > 1);
    (void)button(view.footer, "下一页", 854, 1, 90, 44, ACTION_NEXT, false, page + 1u < count);
}

static void save_position(void)
{
    if (!prepare_job(JOB_SAVE) || !launch_job()) {
        show_status("阅读位置尚未写入 TF 卡");
    }
}

static void display_page(const lw_v6_library_page_t *page)
{
    view.page = *page;
    view.progress.page = page->page;
    view.page_slot = 1u - view.page_slot;
    memcpy(view.page_text[view.page_slot], page->text, page->length + 1u);
    show_read_page();
}

static void request_shelf(lw_v6_library_shelf_t shelf, uint32_t row)
{
    if (phase_get() != WORKER_IDLE && job.type != JOB_FONT) return;
    view.shelf = shelf;
    view.shelf_at = row;
    view.loaded = false;
    view.needs_shelf = true;
    view.list = (shelf_page_t){0};
    show_status("");
    show_shelf();
}

static void handle_action(lv_event_t *event)
{
    perform_action((reader_action_t)(uintptr_t)lv_event_get_user_data(event));
}

static void perform_action(reader_action_t action)
{
    if (!view.overlay) return;
    if (action == ACTION_CLOSE) {
        lw_v6_reader_close();
        return;
    }
    if (action == ACTION_SHELF) {
        if (phase_get() == WORKER_IDLE || job.type == JOB_SAVE || job.type == JOB_FONT) {
            show_status("");
            show_shelf();
        }
        return;
    }
    if (phase_get() != WORKER_IDLE) {
        if (job.type == JOB_FONT) view.queued_action = action;
        return;
    }

    if ((unsigned)action >= ACTION_BOOK) {
        const unsigned index = (unsigned)action - ACTION_BOOK;
        if (view.reading || index >= view.list.count || !view.list.available[index]) return;
        view.book = view.list.books[index];
        if (prepare_job(JOB_OPEN) && launch_job()) show_status("正在打开正文");
        else show_status("阅读服务暂时不可用");
        return;
    }
    if (!view.reading) {
        if (action >= ACTION_PUBLIC && action <= ACTION_LOCAL) {
            request_shelf((lw_v6_library_shelf_t)(action - ACTION_PUBLIC), 0);
        } else if (action == ACTION_PREV && view.shelf_at >= BOOKS_PER_SHELF_PAGE) {
            request_shelf(view.shelf, view.shelf_at - BOOKS_PER_SHELF_PAGE);
        } else if (action == ACTION_NEXT &&
                   view.shelf_at + BOOKS_PER_SHELF_PAGE < lw_v6_library_count(view.library, view.shelf)) {
            request_shelf(view.shelf, view.shelf_at + BOOKS_PER_SHELF_PAGE);
        }
        return;
    }

    if (action == ACTION_PREV && view.page.page > 0) {
        (void)turn_to(view.page.page - 1u);
    } else if (action == ACTION_NEXT) {
        (void)turn_to(view.page.page + 1u);
    } else if (action == ACTION_JUMP && view.progress.bookmark != LW_V6_LIBRARY_NO_BOOKMARK) {
        (void)turn_to(view.progress.bookmark);
    } else if (action == ACTION_MARK) {
        view.progress.bookmark = view.progress.bookmark == view.page.page ?
            LW_V6_LIBRARY_NO_BOOKMARK : view.page.page;
        const bool marked = view.progress.bookmark == view.page.page;
        paint_reader_button(view.mark_button, ACTION_MARK, marked);
        lv_obj_add_state(view.jump_button, LV_STATE_DISABLED);
        save_position();
    } else if ((action == ACTION_CHAPTER_PREV || action == ACTION_CHAPTER_NEXT) &&
               prepare_job(JOB_CHAPTER)) {
        job.at = view.page.page;
        job.forward = action == ACTION_CHAPTER_NEXT;
        if (!launch_job()) show_status("阅读服务暂时不可用");
    }
}

static const char *fault_note(lw_v6_library_status_t status)
{
    switch (status) {
        case LW_V6_LIB_MISSING: return "TF 卡上缺少正文或目录";
        case LW_V6_LIB_IO: return "TF 卡暂时无法读取";
        case LW_V6_LIB_LIMIT: return "这份阅读资源超过设备限制";
        case LW_V6_LIB_OUT_OF_RANGE: return "已经到达边界";
        case LW_V6_LIB_CORRUPT: return "正文或索引校验失败";
        default: return "这份阅读资源暂时不可用";
    }
}

static void finish_job(void)
{
    const job_type_t type = job.type;
    phase_set(WORKER_IDLE);
    if (type == JOB_FONT) {
        lw_v6_reader_font_data_t *new_font = job.result.font;
        if (atlas.users && strcmp(atlas.root, job.library.root) == 0 && new_font) {
            atlas.loaded = new_font;
            refresh_fonts();
        } else {
            lw_v6_reader_font_free(new_font);
        }
        job.result.font = NULL;
        if (view.overlay && view.queued_action) {
            const reader_action_t pending_action = view.queued_action;
            view.queued_action = 0;
            perform_action(pending_action);
        }
        return;
    }
    if (!view.overlay || job.view_epoch != view.epoch) return;
    if (type == JOB_SHELF) {
        view.loaded = true;
        view.list = job.result.shelf_page;
        show_shelf();
        if (job.status != LW_V6_LIB_OK && job.status != LW_V6_LIB_MISSING) {
            show_status(fault_note(job.status));
        } else {
            show_status("");
        }
    } else if (type == JOB_OPEN || type == JOB_PAGE || type == JOB_CHAPTER) {
        if (job.status == LW_V6_LIB_OK) {
            if (type == JOB_OPEN) view.progress = job.progress;
            display_page(&job.result.page);
            show_status(type == JOB_OPEN && job.saved != LW_V6_LIB_OK && job.saved != LW_V6_LIB_MISSING ?
                        "旧阅读位置无法校验" : "");
            if (type != JOB_OPEN) save_position();
        } else {
            show_status(fault_note(job.status));
        }
    } else if (type == JOB_SAVE && view.reading) {
        show_status(job.status == LW_V6_LIB_OK ? "" : "阅读位置尚未写入 TF 卡");
    }
}

static void reader_poll(lv_timer_t *timer)
{
    if (phase_get() == WORKER_DONE) finish_job();
    if (phase_get() != WORKER_IDLE) return;
    if (view.overlay && view.needs_shelf && prepare_job(JOB_SHELF)) {
        view.needs_shelf = false;
        job.at = view.shelf_at;
        if (!launch_job()) show_status("阅读服务暂时不可用");
        return;
    }
    if (atlas.users && !atlas.attempted && prepare_job(JOB_FONT)) {
        atlas.attempted = true;
        (void)launch_job();
        return;
    }
    if (!atlas.users && !view.overlay) {
        lw_v6_reader_font_free(atlas.loaded);
        atlas.loaded = NULL;
        atlas.root[0] = '\0';
        atlas.attempted = false;
        poll_timer = NULL;
        lv_timer_delete(timer);
    }
}

static void overlay_deleted(lv_event_t *event)
{
    (void)event;
    view.overlay = NULL;
    view.library = NULL;
    view.header = view.title = view.stage = view.footer = NULL;
    view.status = view.status_container = view.scroller = NULL;
    view.mark_button = view.jump_button = NULL;
    view.needs_shelf = false;
    view.reading = false;
}

bool lw_v6_reader_open(lv_obj_t *parent, const lw_v6_library_t *library)
{
    if (!parent || !library || !library->root[0]) return false;
    if (view.overlay) return view.library == library;
    const uint32_t epoch = view.epoch + 1u;
    memset(&view, 0, sizeof(view));
    view.epoch = epoch;
    view.library = library;
    view.progress.bookmark = LW_V6_LIBRARY_NO_BOOKMARK;
    view.overlay = surface(parent, 0, 0, 1024, 600, C_PARCHMENT, 0);
    lv_obj_add_flag(view.overlay, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(view.overlay, overlay_deleted, LV_EVENT_DELETE, NULL);
    if (!lw_v6_reader_hold(view.overlay, library)) {
        lw_v6_reader_close();
        return false;
    }
    view.header = surface(view.overlay, 40, 21, 944, 54, C_PARCHMENT, 0);
    view.stage = surface(view.overlay, 40, 89, 944, 428, C_PAPER, 1);
    view.footer = surface(view.overlay, 40, 536, 944, 46, C_PARCHMENT, 0);
    view.status_container = surface(view.overlay, 272, 467, 480, 39, C_CARD, 1);
    view.status = text_label(view.status_container, "", 10, 5, 442, C_ACCENT);
    lv_obj_set_style_text_align(view.status, LV_TEXT_ALIGN_CENTER, LV_PART_MAIN);
    show_status("");
    view.needs_shelf = true;
    show_shelf();
    return true;
}

void lw_v6_reader_close(void)
{
    if (view.overlay) lv_obj_delete(view.overlay);
}

bool lw_v6_reader_active(void)
{
    return view.overlay != NULL;
}

lv_obj_t *lw_v6_reader_preview(lv_obj_t *parent, const lw_v6_library_t *library,
                               const lw_v6_library_entry_t *entry,
                               const lw_v6_library_page_t *page)
{
    if (!parent || !library || !entry || !page || !page->length ||
        page->length > LW_V6_LIBRARY_PAGE_BYTES || page->text[page->length] != '\0' ||
        page->book_id != entry->id || page->revision != entry->revision) return NULL;
    lv_obj_t *card = surface(parent, 0, 0, 506, 216, C_PAPER, 1);
    if (!lw_v6_reader_hold(card, library)) {
        lv_obj_delete(card);
        return NULL;
    }
    (void)text_label(card, entry->title, 15, 11, 474, C_INK);
    char metadata[82];
    (void)snprintf(metadata, sizeof(metadata), "%s  ·  第 %lu 页", source_name(entry->source),
                   (unsigned long)(page->page + 1u));
    (void)text_label(card, metadata, 15, 40, 474, C_SOFT);
    lv_obj_t *body = text_label(card, page->text, 15, 74, 473, C_INK);
    lv_obj_set_height(body, 125);
    lv_label_set_long_mode(body, LV_LABEL_LONG_WRAP);
    lv_obj_set_style_text_line_space(body, 4, LV_PART_MAIN);
    return card;
}
