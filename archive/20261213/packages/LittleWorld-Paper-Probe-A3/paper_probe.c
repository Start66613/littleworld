/* Native isolated host probe. MIT. Pointer helpers from tests/host/test_v6_library_view.c. */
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


static unsigned long long flushed;
static unsigned calls, full, largest;
static void count_flush(lv_event_t *e)
{
    const lv_area_t *a=lv_event_get_param(e);
    const unsigned area=(unsigned)(a->x2-a->x1+1)*(unsigned)(a->y2-a->y1+1);
    flushed+=area;
    ++calls;
    if (area>=1024u*600u) ++full;
    if (area>largest) largest=area;
}
static unsigned nodes(lv_obj_t *o)
{
    unsigned n=1;
    for (uint32_t i=0;i<lv_obj_get_child_count(o);++i) n+=nodes(lv_obj_get_child(o,(int)i));
    return n;
}
static unsigned ntimers(void)
{
    unsigned n=0;
    for (lv_timer_t *t=lv_timer_get_next(NULL);t;t=lv_timer_get_next(t)) ++n;
    return n;
}
static void report(lv_obj_t *root,const char *label)
{
    printf("%s objects=%u timers=%u animations=%u flushes=%u total=%llu largest=%u full=%u\n",
        label,nodes(root),ntimers(),(unsigned)lv_anim_count_running(),calls,flushed,largest,full);
    fflush(stdout);
    largest=calls=full=0;
    flushed=0;
}
static void held(lv_obj_t *root,int x,int y,const char *prefix,const char *label)
{
    char file[384];
    const int n=snprintf(file,sizeof(file),"%s-%s.bmp",prefix,label);
    CHECK(n>0 && n<(int)sizeof(file));
    pin(x,y,true);
    pump(130);
    CHECK(lw_host_screenshot_bmp(file)==0);
    report(root,label);
    pin(x,y,false);
    pump(180);
}
static void hit(lv_obj_t *root,const char *word)
{
    lv_obj_t *caption = find_text(root,word);
    CHECK(caption);
    lv_obj_t *target=lv_obj_get_parent(caption);
    lv_area_t h,l;
    lv_obj_get_coords(target,&h);
    lv_obj_get_coords(caption,&l);
    CHECK(h.x1>=0 && h.y1>=0 && h.x2<1024 && h.y2<600 && lv_area_get_height(&h)>=44 && lv_area_get_width(&h)>=44);
    CHECK(l.x1>=h.x1 && l.y1>=h.y1 && l.x2<=h.x2 && l.y2<=h.y2);
    printf("HIT %s %d %d %d %d label=(%d %d %d %d) disabled=%d\n",word,(int)h.x1,(int)h.y1,
        (int)lv_area_get_width(&h),(int)lv_area_get_height(&h),
        (int)l.x1,(int)l.y1,(int)lv_area_get_width(&l),(int)lv_area_get_height(&l),
        (int)lv_obj_has_state(target,LV_STATE_DISABLED));
}
int main(int argc,char **argv)
{
    CHECK(argc==3 || argc==4);
    const char *out=argv[2];
    const int loops=argc==4?atoi(argv[3]):2;
    char marker[384];
    CHECK(snprintf(marker,sizeof(marker),"%s/reader-fixture-only",argv[1])<(int)sizeof(marker));
    FILE *f=fopen(marker,"rb");
    CHECK(f);
    fclose(f);
    lw_v6_library_t lib;
    CHECK(lw_v6_library_init(&lib,argv[1]));
    CHECK(lw_v6_library_count(&lib,LW_V6_SHELF_PUBLIC)==15);
    lw_v6_library_entry_t book;
    CHECK(lw_v6_library_entry(&lib,LW_V6_SHELF_PUBLIC,0,&book)==LW_V6_LIB_OK);
    CHECK(!book.model_public && book.id==0x1ef000u && strcmp(book.title,"窗边的小邮局")==0);
    lw_v6_library_page_t p[5];
    for (int i=0;i<5;++i) {
        CHECK(lw_v6_library_read(&lib,&book,(uint32_t)i,&p[i])==LW_V6_LIB_OK);
        CHECK(p[i].page_count==5 && p[i].chapter_count==3 && p[i].page_crc32);
    }
    lw_v6_library_user_progress_t progress={0,LW_V6_LIBRARY_NO_BOOKMARK};
    CHECK(lw_v6_library_user_save(&lib,&book,p[0].page_count,&progress)==LW_V6_LIB_OK);
    lv_display_t *d=lw_host_display_init();
    CHECK(d);
    lv_display_add_event_cb(d,count_flush,LV_EVENT_FLUSH_START,NULL);
    lv_obj_t *root=lv_screen_active();
    lv_obj_set_style_bg_color(root,lv_color_hex(0x9c755a),0);
    CHECK(lw_v6_reader_open(root,&lib));
    CHECK(wait_for(root,book.title,4000));
    pump(180);
    lv_font_glyph_dsc_t glyph;
    CHECK(lv_font_get_glyph_dsc(lw_v6_reader_font(),&glyph,0x67b6u,0));
    CHECK(glyph.format==LV_FONT_GLYPH_FORMAT_A2 && !glyph.is_placeholder);
    CHECK(lv_font_get_glyph_dsc(lw_v6_reader_font(),&glyph,0x9b31u,0) && glyph.box_w>0);
    LV_FONT_DECLARE(lw_font_device_22);
    const uint32_t letters[]={0x95fbu,0x7ae0u,0x680fu,0x9875u,0x67b6u};
    for(unsigned i=0;i<sizeof(letters)/sizeof(letters[0]);++i){
        const bool fallback=lv_font_get_glyph_dsc(&lw_font_device_22,&glyph,letters[i],0) && !glyph.is_placeholder;
        CHECK(lv_font_get_glyph_dsc(lw_v6_reader_font(),&glyph,letters[i],0) && !glyph.is_placeholder);
        printf("GLYPH U+%04lx test-atlas=1 fallback=%u\n",(unsigned long)letters[i],(unsigned)fallback);
    }
    capture(out,"01-shelf");
    hit(root,"公开藏书");hit(root,"新闻");hit(root,"本地藏书");hit(root,"关闭");
    hit(root,book.title);hit(root,"上一屏");hit(root,"下一屏");
    report(root,"shelf");
    held(root,218,125,out,"02-hold-title");
    CHECK(wait_for(root,p[0].text,2600));
    capture(out,"03-first");
    hit(root,"书架");hit(root,"关闭");hit(root,"上一页");hit(root,"上一章");
    hit(root,"到书签");hit(root,"书签");hit(root,"下一章");hit(root,"下一页");
    report(root,"turn-open");
    const unsigned initial_nodes=nodes(root), initial_timers=ntimers();
    held(root,84,553,out,"04-disabled");
    CHECK(find_text(root,p[0].text));
    report(root,"disabled-release");
    held(root,937,553,out,"05-hold-next");
    CHECK(wait_for(root,p[1].text,2600));
    capture(out,"06-second");
    report(root,"turn-next");
    CHECK(lw_v6_library_user_load(&lib,&book,&progress)==LW_V6_LIB_OK);
    CHECK(progress.page==1 && progress.bookmark==LW_V6_LIBRARY_NO_BOOKMARK);
    tap(730,553);pump(120);
    CHECK(lw_v6_library_user_load(&lib,&book,&progress)==LW_V6_LIB_OK);
    CHECK(progress.page==1 && progress.bookmark==1);
    capture(out,"07-bookmarked");
    report(root,"bookmark");
    held(root,730,553,out,"08-hold-mark");
    CHECK(lw_v6_library_user_load(&lib,&book,&progress)==LW_V6_LIB_OK);
    CHECK(progress.bookmark==LW_V6_LIBRARY_NO_BOOKMARK);
    tap(730,553);
    CHECK(lw_v6_library_user_load(&lib,&book,&progress)==LW_V6_LIB_OK);
    CHECK(progress.bookmark==1);
    report(root,"bookmark-reset");
    held(root,83,553,out,"09-hold-prev");
    CHECK(wait_for(root,p[0].text,2600));
    report(root,"turn-prev");
    drag_up();CHECK(wait_for(root,p[1].text,2600));
    report(root,"swipe-next");
    tap(839,553);CHECK(wait_for(root,p[2].text,2600));
    capture(out,"10-chapter-two");
    report(root,"chapter-next");
    tap(839,553);CHECK(wait_for(root,p[4].text,2600));
    capture(out,"11-last");
    tap(937,553);CHECK(find_text(root,p[4].text));
    tap(190,553);CHECK(wait_for(root,p[2].text,2600));
    tap(289,553);CHECK(wait_for(root,p[1].text,2600));
    CHECK(lw_v6_library_user_load(&lib,&book,&progress)==LW_V6_LIB_OK);
    CHECK(progress.page==1 && progress.bookmark==1);
    tap(933,46);CHECK(!lw_v6_reader_active());pump(140);
    CHECK(lw_v6_library_init(&lib,argv[1]));
    CHECK(lw_v6_reader_open(root,&lib));CHECK(wait_for(root,book.title,4000));pump(160);
    tap(218,125);CHECK(wait_for(root,p[1].text,2600));
    capture(out,"12-reopened");
    report(root,"reopen-bookmark");
    for (int i=0;i<loops;++i) {
        tap(84,553);CHECK(wait_for(root,p[0].text,2600));
        tap(937,553);CHECK(wait_for(root,p[1].text,2600));
        CHECK(nodes(root)==initial_nodes && ntimers()==initial_timers && lv_anim_count_running()==0);
        CHECK(lw_v6_library_user_load(&lib,&book,&progress)==LW_V6_LIB_OK);
        CHECK(progress.page==1 && progress.bookmark==1);
    }
    printf("Repeated %d button page turns with stable object, timer, animation, bookmark and progress counts.\n",2*loops);
    report(root,"repeat");
    tap(86,46);CHECK(wait_for(root,book.title,3000));CHECK(find_text(root,"上一屏"));
    tap(929,553);CHECK(wait_for(root,"回家的路",2600));
    capture(out,"13-screen-two");
    tap(222,127);CHECK(wait_for(root,"藏在窗台背后的另一座微型城市和它的第一个冬天",2600));
    capture(out,"13b-long-open");tap(85,46);CHECK(wait_for(root,"回家的路",2600));
    tap(221,265);CHECK(wait_for(root,"TF 卡上缺少正文或目录",2600));
    capture(out,"14-missing");
    tap(96,553);CHECK(wait_for(root,book.title,3000));
    tap(218,188);CHECK(wait_for(root,"阁楼里的云",2600));CHECK(find_text(root,"下一页"));
    capture(out,"14b-long-page");
    drag_up();
    CHECK(find_text(root,"第 1 / 2 页"));
    pump(550);drag_up();CHECK(wait_for(root,"第 2 / 2 页",2600));
    tap(86,46);CHECK(wait_for(root,book.title,2600));
    tap(371,46);CHECK(wait_for(root,"本栏暂无可读内容",3000));
    capture(out,"15-empty");
    tap(510,46);CHECK(wait_for(root,"本栏暂无可读内容",3000));
    tap(245,46);CHECK(wait_for(root,book.title,3000));
    tap(933,46);CHECK(!lw_v6_reader_active());pump(200);
    lv_obj_t *preview=lw_v6_reader_preview(root,&lib,&book,&p[1]);
    CHECK(preview);
    lv_obj_center(preview);
    CHECK(wait_for(root,p[1].text,2600));pump(240);capture(out,"16-preview");
    lv_obj_delete(preview);pump(180);
    report(root,"end");
    puts("PASS: isolated original fixture, native LVGL taps/holds, swipe, chapters, bookmark toggle/jump/reopen, two shelf screens, missing file, empty tabs and preview.");
    return 0;
}

