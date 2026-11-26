/* Native LVGL OS simulator and pointer-based acceptance. SPDX-License-Identifier: MIT */
#include "lw_os.h"
#include "pixel_pack.h"
#include "lw_shell.h"
#include "lw_app_state.h"
#include "lw_os_design.h"
#include "lw_visual_assets.h"
#include "lw_ambience.h"
#include "lw_skin.h"
#include "lw_ui_content.h"
#include "lw_ui_clock.h"
#include "lw/lw_almanac.h"
#include "host_display.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "host_runtime.h"
unsigned lw_clock_settings_host_test(const char *out);
const char *host_platform_dir(void);
static char settings_path[512]; static uint32_t clock_ms; static unsigned checks,failures;
static char rpg_path[512]; static unsigned reward_calls;
static bool rpg_load(void *ctx,uint8_t bytes[LW_RPG_SAVE_BYTES])
{ (void)ctx; FILE *f=fopen(rpg_path,"rb"); if (!f) return false; size_t n=fread(bytes,1,LW_RPG_SAVE_BYTES,f); bool extra=fgetc(f)!=EOF; fclose(f); return n==LW_RPG_SAVE_BYTES && !extra; }
static bool rpg_save(void *ctx,const uint8_t bytes[LW_RPG_SAVE_BYTES])
{
    (void)ctx; char temp[540]; snprintf(temp,sizeof(temp),"%s.tmp",rpg_path); FILE *f=fopen(temp,"wb"); if (!f) return false;
    bool ok=fwrite(bytes,1,LW_RPG_SAVE_BYTES,f)==LW_RPG_SAVE_BYTES; if (fclose(f)) ok=false;
    return ok && host_replace_file(temp,rpg_path);
}
static void rpg_reward(void *ctx,uint32_t id) { (void)ctx; if (id==9001) reward_calls++; }
static uint32_t fake_clock(void) { return clock_ms; }
static unsigned brightness_calls,volume_calls;
static bool brightness(void *c,unsigned n) { (void)c;brightness_calls++; return n>=10 && n<=100; }
static bool reject_volume;
static bool volume(void *c,unsigned n,bool muted) { (void)c; (void)muted;volume_calls++; return n<=100 && !reject_volume; }
static bool load(void *c,uint8_t bytes[LW_SYS_PREF_BYTES])
{ (void)c; FILE *f=fopen(settings_path,"rb"); if (!f) return false; size_t n=fread(bytes,1,LW_SYS_PREF_BYTES,f); bool extra=fgetc(f)!=EOF; fclose(f); return n==LW_SYS_PREF_BYTES && !extra; }
static bool store(void *c,const uint8_t bytes[LW_SYS_PREF_BYTES])
{
    (void)c; char temp[540]; snprintf(temp,sizeof(temp),"%s.tmp",settings_path); FILE *f=fopen(temp,"wb"); if (!f) return false;
    bool ok=fwrite(bytes,1,LW_SYS_PREF_BYTES,f)==LW_SYS_PREF_BYTES; if (fclose(f)) ok=false;
    return ok && host_replace_file(temp,settings_path);
}
#define CHECK(name,condition) do { checks++; if (!(condition)) { failures++; printf("FAIL: %s (line %d)\n",name,__LINE__); } } while(0)
static void advance(unsigned ms)
{ for (unsigned i=0;i<ms;i+=20) { clock_ms+=20; lv_timer_handler(); } }
static unsigned objects(lv_obj_t *o)
{ unsigned n=1; for (unsigned i=0;i<lv_obj_get_child_count(o);i++) n+=objects(lv_obj_get_child(o,(int)i)); return n; }
static int timers(void)
{ int n=0; for (lv_timer_t *t=lv_timer_get_next(NULL);t;t=lv_timer_get_next(t)) n++; return n; }
static bool tap(lw_os_control_t id)
{
    if((id==OC_WORLD || id==OC_ALBUM || id==OC_MEMORIES || id==OC_MUSIC || id==OC_GAMES || id==OC_SETTINGS) && !lw_os_dock_expanded() && lw_os_overlay()==OS_OVER_NONE){
        lw_host_pointer_t *p=lw_host_pointer();p->x=512;p->y=585;p->pressed=1;advance(80);p->pressed=0;advance(420);
        CHECK("real bottom-edge touch reveals navigation",lw_os_dock_expanded());
    }
    lv_obj_t *o=lw_os_control(id); if (!o) { CHECK("control exists",false); return false; }
    lv_obj_update_layout(lw_os_root()); lv_area_t a; lv_obj_get_coords(o,&a);
    CHECK("touch center within screen",a.x1>=0 && a.y1>=0 && a.x2<1024 && a.y2<600);
    lw_host_pointer_t *pointer=lw_host_pointer(); pointer->x=(a.x1+a.x2)/2; pointer->y=(a.y1+a.y2)/2;
    pointer->pressed=1; advance(80); pointer->pressed=0; advance(260); return true;
}
static void drag(lw_os_control_t id,unsigned percent)
{
    lv_obj_t *o=lw_os_control(id); CHECK("draggable control exists",o!=NULL); if (!o) return;
    lv_area_t a; lv_obj_get_coords(o,&a); lw_host_pointer_t *p=lw_host_pointer();
    p->x=(a.x1+a.x2)/2; p->y=a.y2; p->pressed=1; advance(60);
    int end=a.y2-(int)((a.y2-a.y1)*percent/100);
    for (int i=1;i<=10;i++) { p->y=a.y2+(end-a.y2)*i/10; advance(20); }
    p->pressed=0; advance(100);
}
static void shot(const char *out,const char *name)
{ char file[600]; snprintf(file,sizeof(file),"%s/%s.bmp",out,name); advance(340); CHECK("real framebuffer screenshot",lw_host_screenshot_bmp(file)==0); }
static lv_obj_t *text_object(lv_obj_t *o,const char *text)
{
    if (lv_obj_has_flag(o,LV_OBJ_FLAG_HIDDEN)) return NULL;
    if (lv_obj_check_type(o,&lv_label_class) && !strcmp(lv_label_get_text(o),text)) return o;
    for (int i=(int)lv_obj_get_child_count(o)-1;i>=0;i--) { lv_obj_t *found=text_object(lv_obj_get_child(o,i),text); if (found) return found; }
    return NULL;
}
static void tap_text(const char *text)
{
    lv_obj_update_layout(lw_os_root()); lv_obj_t *o=text_object(lw_os_root(),text);
    CHECK(text,o!=NULL); if (!o) return;
    lv_area_t a; lv_obj_get_coords(o,&a); lw_host_pointer_t *p=lw_host_pointer();
    CHECK("legacy text touch inside viewport",a.x1>=0 && a.y1>=0 && a.x2<1024 && a.y2<600);
    p->x=(a.x1+a.x2)/2; p->y=(a.y1+a.y2)/2; p->pressed=1; advance(80); p->pressed=0; advance(300);
}
static void almanac_tests(const char *out, lw_day_t *clock)
{
    if (!tap(OC_ALMANAC)) return;
    CHECK("desktop touch opens the almanac",lw_os_page()==OS_ALMANAC);
    if (lw_os_page()!=OS_ALMANAC) return;
    CHECK("first walk shows the save action",lw_os_control(OC_ALMANAC_CLAIM)!=NULL);
    tap(OC_ALMANAC_TRAIL1);
    shot(out,"v425-almanac-walk");
    CHECK("the device clock can advance to night",lw_day_set_manual(clock,2026,11,24,21,30,480,lv_tick_get()));
    advance(1200);
    shot(out,"v425-almanac-night");
    if (!tap(OC_ALMANAC_CLAIM)) return;
    CHECK("one walk adds exactly one keepsake",lw_os_almanac_count()==1);
    CHECK("the same day cannot be claimed twice",lw_os_control(OC_ALMANAC_CLAIM)==NULL);
    shot(out,"v425-almanac-keepsake");
    tap(OC_ALMANAC_COLLECTION);
    CHECK("the collection displays the keepsake count",text_object(lw_os_root(),"1 / 12 件")!=NULL);
    shot(out,"v425-almanac-collection");

    lw_almanac_t persisted;
    lw_almanac_load(&persisted);
    CHECK("a fresh load restores the keepsake from disk",persisted.total==1 && persisted.collection!=0);
    tap(OC_HOME);
    tap(OC_MEMORIES);
    tap_text("纪念日");
    tap_text("微光手札");
    CHECK("memories touch opens the same almanac",lw_os_page()==OS_ALMANAC && lw_os_almanac_count()==1);
    tap(OC_ALMANAC_WALK);
    CHECK("returning on the same day keeps the claim closed",lw_os_control(OC_ALMANAC_CLAIM)==NULL);
    CHECK("the device clock can advance to the next day",lw_day_set_manual(clock,2026,11,25,9,0,480,lv_tick_get()));
    advance(1200);
    CHECK("the next day opens another walk",lw_os_control(OC_ALMANAC_CLAIM)!=NULL && lw_os_almanac_count()==1);
    for (unsigned i=0;i<5;i++) {
        lw_date_t date=lw_date_add_days((lw_date_t){2026,11,25},(int)i*3);
        CHECK("a later nonconsecutive date is accepted",
              lw_day_set_manual(clock,date.year,date.month,date.day,9,0,480,lv_tick_get()));
        advance(1200);
        tap(OC_ALMANAC_CLAIM);
    }
    CHECK("gaps between walks preserve the entire collection",lw_os_almanac_count()==6);
    tap(OC_ALMANAC_COLLECTION);
    CHECK("the latest entries fill the first history page",lw_os_control(OC_ALMANAC_NEWER)==NULL &&
          text_object(lw_os_root(),"2026 / 11 / 24")==NULL);
    tap(OC_ALMANAC_OLDER);
    CHECK("the older page shows the first day's keepsake",text_object(lw_os_root(),"2026 / 11 / 24")!=NULL);
    tap(OC_ALMANAC_NEWER);
    CHECK("returning shows the most recent day",text_object(lw_os_root(),"2026 / 12 / 07")!=NULL);
    tap(OC_HOME);
}
static unsigned text_count(lv_obj_t *o,const char *text)
{
    unsigned n=lv_obj_check_type(o,&lv_label_class) && !strcmp(lv_label_get_text(o),text) ? 1 : 0;
    for (unsigned i=0;i<lv_obj_get_child_count(o);i++) n+=text_count(lv_obj_get_child(o,(int)i),text);
    return n;
}
static lv_obj_t *find_class(lv_obj_t *o,const lv_obj_class_t *class_type)
{ if (lv_obj_check_type(o,class_type)) return o; for (unsigned i=0;i<lv_obj_get_child_count(o);i++) { lv_obj_t *r=find_class(lv_obj_get_child(o,(int)i),class_type); if (r) return r; } return NULL; }
static bool disjoint(lv_obj_t *a,lv_obj_t *b)
{ lv_area_t x,y; if (!a || !b) return false; lv_obj_get_coords(a,&x); lv_obj_get_coords(b,&y); return x.y2<y.y1 || y.y2<x.y1 || x.x2<y.x1 || y.x2<x.x1; }
static void rpg_tile(int x,int y)
{
    lw_host_pointer_t *p=lw_host_pointer(); p->x=64+x*56+28; p->y=310+y*22;
    p->pressed=1; advance(80); p->pressed=0; advance(2600);
}
typedef struct { lv_image_dsc_t image; uint8_t pixels[96*64*2]; } fixture_photo_t;
static unsigned photo_live,photo_peak; static char photo_root[512];
static unsigned desktop_objects; static int desktop_timers;
static unsigned legacy_anim_baseline;
static void fixture_path(char path[600],unsigned index) { snprintf(path,600,"%s/ui-test-photo-%u.raw",photo_root,index); }
static void write_photo(unsigned index)
{
    char path[600]; fixture_path(path,index); FILE *f=fopen(path,"wb"); CHECK("create local technical photo fixture",f!=NULL); if (!f) return;
    for (unsigned i=0;i<96*64;i++) { uint16_t pixel=(uint16_t)((((i%96)/8+(i/96)/8)&1) ? 0xebbd : 0xb6b6); fwrite(&pixel,2,1,f); } fclose(f);
}
static const char *photo_title(void *c,unsigned i) { (void)c; return i ? "缺失照片" : "接口测试图"; }
static bool photo_load(void *c,unsigned i,lw_album_picture_t *out)
{
    (void)c; char path[600]; fixture_path(path,i); FILE *f=fopen(path,"rb"); if (!f) return false;
    fixture_photo_t *p=calloc(1,sizeof(*p)); if (!p) { fclose(f); return false; }
    bool ok=fread(p->pixels,1,sizeof(p->pixels),f)==sizeof(p->pixels); fclose(f); if (!ok) { free(p); return false; }
    p->image.header.magic=LV_IMAGE_HEADER_MAGIC; p->image.header.w=96; p->image.header.h=64; p->image.header.cf=LV_COLOR_FORMAT_RGB565; p->image.header.stride=192;
    p->image.data_size=sizeof(p->pixels); p->image.data=p->pixels; out->image=&p->image; out->token=p;
    photo_live++; if (photo_live>photo_peak) photo_peak=photo_live; return true;
}
static void photo_release(void *c,lw_album_picture_t *p) { (void)c; if (p->token) { free(p->token); photo_live--; } }
static void swipe_points(int x1,int y1,int x2,int y2)
{
    lw_host_pointer_t *p=lw_host_pointer(); p->x=x1; p->y=y1; p->pressed=1; advance(60);
    for (int i=1;i<=10;i++) { p->x=x1+(x2-x1)*i/10; p->y=y1+(y2-y1)*i/10; advance(20); }
    p->pressed=0; advance(340);
}
static bool in_room(lv_obj_t *o)
{ if (!o) return false; lv_area_t a; lv_obj_get_coords(o,&a); return a.x1>=32 && a.x2<736 && a.y1>=104 && a.y2<456; }
static void capture_now(const char *,const char *);
static void quick_text_press(const char *text)
{lv_obj_update_layout(lw_os_root());lv_obj_t *o=text_object(lv_screen_active(),text);CHECK("animated book touch target exists",o!=NULL);if(!o)return;lv_area_t a;lv_obj_get_coords(o,&a);lw_host_pointer_t *p=lw_host_pointer();p->x=(a.x1+a.x2)/2;p->y=(a.y1+a.y2)/2;p->pressed=1;advance(60);p->pressed=0;advance(20);}
static void experience_tests(lw_system_t *system,const char *out)
{
    lw_os_open(OS_DESKTOP); advance(400);
    tap(OC_WINDOW); CHECK("window furniture opens real theme selector",lw_os_page()==OS_THEMES); tap(OC_CANCEL); CHECK("desktop theme cancellation returns to desktop",lw_os_page()==OS_DESKTOP);
    tap(OC_SOFA); CHECK("sofa furniture opens living interactions",lw_os_page()==OS_WORLD); tap(OC_HOME);
    tap(OC_ROOM_PHOTO); CHECK("room photo frame opens actual album",lw_os_page()==OS_ALBUM); tap(OC_HOME);
    tap(OC_ANNIVERSARY); CHECK("desktop anniversary opens real card",lw_os_page()==OS_MEMORIES); tap(OC_HOME);
    if(!lw_os_dock_expanded())tap(OC_DOCK_TOGGLE);
    lv_obj_t *dock=lw_os_control(OC_ALBUM); lv_area_t a; lv_obj_get_coords(dock,&a); lw_host_pointer_t *p=lw_host_pointer();
    p->x=(a.x1+a.x2)/2; p->y=(a.y1+a.y2)/2; p->pressed=1; advance(80);
    CHECK("Dock has a real pressed offset",lv_obj_get_style_translate_y(dock,0)==2); shot(out,"22-dock-pressed"); p->pressed=0; advance(400); tap(OC_HOME);
    lw_os_capabilities_t missing={0}; lw_os_capabilities(&missing); tap(OC_CONTROL);
    CHECK("missing brightness is disabled",lv_obj_has_state(lw_os_control(OC_BRIGHTNESS),LV_STATE_DISABLED));
    CHECK("missing volume is disabled",lv_obj_has_state(lw_os_control(OC_VOLUME),LV_STATE_DISABLED)); CHECK("missing wifi is disabled",lv_obj_has_state(lw_os_control(OC_WIFI),LV_STATE_DISABLED));
    unsigned brightness_before=system->prefs.brightness; drag(OC_BRIGHTNESS,30); CHECK("disabled service cannot pretend to change",system->prefs.brightness==brightness_before); shot(out,"23-services-unavailable"); tap(OC_CLOSE);
    lw_os_open(OS_MUSIC); advance(400); unsigned stored_volume=lw_app_state()->music_volume; lv_obj_t *volume_plus=text_object(lw_os_root(),"+"); CHECK("music also disables unavailable volume",volume_plus && lv_obj_has_state(lv_obj_get_parent(volume_plus),LV_STATE_DISABLED)); tap_text("+"); CHECK("unavailable music volume never changes preference",lw_app_state()->music_volume==stored_volume);
    lw_os_open(OS_DESKTOP); lw_os_capabilities(NULL); advance(400);
    tap(OC_CONTROL); tap(OC_DND); CHECK("DND state is shared and visible",system->prefs.dnd && text_object(lw_os_root(),"已开启")); shot(out,"24-dnd"); tap(OC_DND); tap(OC_MUTE); CHECK("mute is shared",system->prefs.muted); tap(OC_MUTE); tap(OC_LOCK);
    lv_obj_t *locked=lv_obj_get_child(lw_os_root(),-1); unsigned locked_objects=objects(lw_os_root());
    for (unsigned i=0;i<100;i++) lw_os_show(OS_OVER_LOCK);
    CHECK("100 lock refreshes reuse one instance",objects(lw_os_root())==locked_objects && lv_obj_get_child(lw_os_root(),-1)==locked);
    lw_os_capabilities(&missing); CHECK("backend capability update cannot remove lock screen",system->locked && lw_os_overlay()==OS_OVER_LOCK && lv_obj_get_child(lw_os_root(),-1)==locked); lw_os_capabilities(NULL);
    swipe_points(600,430,600,398); CHECK("short unlock gesture cancels",system->locked && lw_os_overlay()==OS_OVER_LOCK);
    swipe_points(600,430,600,286); CHECK("upward gesture actually unlocks",!system->locked && lw_os_overlay()==OS_OVER_NONE);
    tap(OC_SETTINGS); tap(OC_PERSONAL); tap(OC_MOTION); shot(out,"25-motion-settings");
    tap(OC_MOTION_REDUCED); CHECK("reduce motion setting applies",lw_os_motion_get()==LW_MOTION_REDUCED);
    lw_os_open(OS_SETTINGS); advance(20); lv_obj_t *content=lv_obj_get_parent(lw_os_control(OC_NETWORK)); CHECK("reduced mode has no spatial page movement",lv_obj_get_style_translate_x(content,0)==0);
    advance(200); tap(OC_PERSONAL); tap(OC_MOTION); tap(OC_MOTION_OFF); advance(600); CHECK("motion off saves existing preference",!lw_app_state()->settings.animations && lw_os_motion_get()==LW_MOTION_OFF);
    CHECK("no settled animation objects while off",lv_anim_count_running()==0);
    lw_os_open(OS_WORLD); advance(100); CHECK("off page creates no transitions",lv_anim_count_running()==0);
    lw_os_open(OS_SETTINGS); tap(OC_PERSONAL); tap(OC_MOTION); tap(OC_MOTION_FULL); CHECK("full motion restores",lw_app_state()->settings.animations && lw_os_motion_get()==LW_MOTION_FULL); tap(OC_SETTINGS_BACK); CHECK("secondary settings return path exists",lw_os_control(OC_MOTION)!=NULL); tap(OC_HOME);
    snprintf(photo_root,sizeof(photo_root),"%s",host_platform_dir()); char path[600]; fixture_path(path,1); remove(path); write_photo(0);
    lw_album_source_t source={NULL,2,photo_title,photo_load,photo_release}; CHECK("inject source with album closed",lw_album_set_source(&source)); tap(OC_ALBUM); tap_text("接口测试图"); CHECK("actual file photo acquires exactly one picture",photo_live==1 && lw_album_live_pictures()==1); shot(out,"26-album-local-photo");
    swipe_points(720,300,380,300); CHECK("real photo swipe exposes missing-file error",photo_live==0 && text_object(lw_os_root(),"照片读取失败")!=NULL); shot(out,"27-album-load-error"); write_photo(1); tap_text("重试"); CHECK("retry actually reloads fixed file",photo_live==1 && !text_object(lw_os_root(),"照片读取失败"));
    tap_text("上一张"); CHECK("image switching never holds two decoded photos",photo_peak==1); tap_text("关闭"); CHECK("full-screen close releases source",photo_live==0 && lw_album_live_pictures()==0); tap(OC_HOME); CHECK("clear fixture source while closed",lw_album_set_source(NULL));
    static const lw_memory_t fixture_story={{2026,10,25},"接口测试故事","这是明确标记的测试内容。",""}; CHECK("inject explicit story data",lw_memories_set_source(&fixture_story,1)); tap(OC_MEMORIES); tap_text("时间线");quick_text_press("接口测试故事");
    for(unsigned i=0;i<8;i++){char n[64];snprintf(n,sizeof(n),"v43-book-open-%02u",i);capture_now(out,n);advance(80);}shot(out,"28-story-detail");quick_text_press("收起");
    for(unsigned i=0;i<5;i++){char n[64];snprintf(n,sizeof(n),"v43-book-close-%02u",i);capture_now(out,n);advance(80);}tap(OC_HOME); CHECK("story source can be detached",lw_memories_set_source(NULL,0));
    tap(OC_MUSIC); tap_text("播放"); CHECK("music explicitly identifies simulated playback",text_object(lw_os_root(),"模拟播放中 · 没有真实声音输出")!=NULL);
    lv_obj_t *seek=find_class(lw_os_root(),&lv_slider_class); CHECK("music has a real seek control",seek!=NULL);
    if (seek) { lv_obj_get_coords(seek,&a); p->x=a.x1+2; p->y=(a.y1+a.y2)/2; p->pressed=1; advance(60); p->x=a.x1+(a.x2-a.x1)*3/4; advance(100); p->pressed=0; advance(100); CHECK("pointer seek changes simulated track position",lv_slider_get_value(seek)>=70 && lv_slider_get_value(seek)<=80); }
    shot(out,"29-music-simulated"); unsigned original_volume=system->prefs.volume; reject_volume=true; tap_text("+"); CHECK("backend failure rolls music preference back",system->prefs.volume==original_volume && lw_app_state()->music_volume==original_volume); reject_volume=false; tap_text("+"); CHECK("successful music volume is shared with OS",system->prefs.volume==lw_app_state()->music_volume && system->prefs.volume>original_volume); tap_text("暂停"); tap(OC_HOME);
    tap(OC_GAMES); static const char *const games[]={"2048","贪吃蛇","打砖块"};
    for (unsigned i=0;i<3;i++) {
        tap_text(games[i]); tap_text("暂停"); CHECK("game actually enters paused state",lw_arcade_is_paused()); uint32_t steps=lw_arcade_steps(); advance(1200); CHECK("paused game never advances its algorithm",lw_arcade_steps()==steps); if (i==1) shot(out,"30-game-pause"); tap_text("继续游戏"); CHECK("game resumes",!lw_arcade_is_paused()); tap_text("返回游戏中心");
    }
    tap_text("2048"); tap_text("返回桌面"); CHECK("game exits through OS home route",lw_os_page()==OS_DESKTOP);
    tap(OC_WORLD); tap(OC_RPG); advance(600); CHECK("both RPG character objects remain inside room",in_room(lw_os_rpg_actor(0)) && in_room(lw_os_rpg_actor(1)));
    p->x=64+7*56+28; p->y=310+5*22; p->pressed=1; advance(60); p->pressed=0; advance(40); shot(out,"31-rpg-move-feedback"); advance(1200); CHECK("animated RPG still reaches logical target",lw_os_rpg_state()->actors[0].pos.x==7 && lw_os_rpg_state()->actors[0].pos.y==5); tap(OC_HOME);
    advance(600); unsigned base_objects=objects(lw_os_root()); int base_timers=timers(); unsigned base_anims=lv_anim_count_running();
    for (unsigned i=0;i<100;i++) { lw_os_show(OS_OVER_CONTROL); advance(20); lv_obj_send_event(lw_os_control(OC_CLOSE),LV_EVENT_CLICKED,NULL); advance(20); }
    lw_os_show(OS_OVER_NONE); advance(600); CHECK("rapid close/reopen releases retired overlays and animations",objects(lw_os_root())==base_objects && timers()==base_timers && lv_anim_count_running()==base_anims);
    for (unsigned mode=0;mode<3;mode++) {
        lw_os_motion_mode((lw_motion_mode_t)mode); lw_app_state()->settings.animations=mode!=LW_MOTION_OFF;
        bool stable=true;
        for (unsigned n=0;n<20;n++) { lw_os_open(OS_WORLD); advance(80); lw_os_open(OS_SETTINGS); advance(80); lw_os_open(OS_RPG); advance(80); lw_os_open(OS_PET); advance(180); if (mode!=LW_MOTION_FULL && lv_anim_count_running()!=0) stable=false; lw_os_open(OS_DESKTOP); advance(360); if (objects(lw_os_root())!=base_objects || timers()!=base_timers || lv_anim_count_running()!=base_anims) stable=false; }
        CHECK("20 page cycles are stable in each motion mode",stable);
    }
    lw_os_motion_mode(LW_MOTION_FULL); lw_app_state()->settings.animations=true;
    desktop_objects=objects(lw_os_root()); desktop_timers=timers();
}
static void capture_now(const char *out,const char *name)
{ char path[600]; snprintf(path,sizeof(path),"%s/%s.bmp",out,name); lv_refr_now(NULL); CHECK("V4 real animation framebuffer",lw_host_screenshot_bmp(path)==0); }
/* V4.5: the canvas is no longer a constant 256 or 320. A pack may carry a
 * geometry trailer that bakes the proportion correction into the pixels and
 * crops the frame to its content box (tools/lwp_prescale.py), which shrinks the
 * decoded canvas while leaving the artwork identical. Asking "is this the
 * formal art?" must therefore compare against the registered asset spec, not
 * against a hard-coded square. Both dimensions are checked because baked
 * canvases are not square (male is 137x239, daily is 276x252). */
static const lv_image_dsc_t *sprite_image(lv_obj_t *o,unsigned width,unsigned height)
{
    if (lv_obj_check_type(o,&lv_image_class)) {
        const void *src=lv_image_get_src(o);
        if (src && lv_image_src_get_type(src)==LV_IMAGE_SRC_VARIABLE) {
            const lv_image_dsc_t *d=src; if (d->header.w==width && d->header.h==height) return d;
        }
    }
    for (unsigned i=0;i<lv_obj_get_child_count(o);i++) { const lv_image_dsc_t *d=sprite_image(lv_obj_get_child(o,(int)i),width,height); if (d) return d; }
    return NULL;
}
/* Canvas of the registered asset, or 0 when the asset is absent. */
static unsigned asset_canvas(const char *asset_id,unsigned *height)
{
    const lw_asset_spec_t *spec=lw_assets_find(asset_id);
    if (!spec) { if (height) *height=0; return 0; }
    if (height) *height=spec->height;
    return spec->width;
}
/* First image in the tree whose source canvas is the canvas of `asset_id`.
 * Resolving the size through the asset table is what makes this survive baking:
 * a baked pack decodes to 137x239 instead of 256x256 while drawing the same
 * character, so a hard-coded 256 would report "no formal art" for correct art. */
static const lv_image_dsc_t *asset_image(lv_obj_t *o,const char *asset_id)
{
    unsigned h=0; const unsigned w=asset_canvas(asset_id,&h);
    return w ? sprite_image(o,w,h) : NULL;
}
static uint32_t pixel_hash(const lv_image_dsc_t *d)
{ uint32_t h=2166136261u; if (!d) return 0; for (unsigned i=0;i<d->data_size;i++) h=(h^d->data[i])*16777619u; return h; }
static void polish_v42_tests(const char *out)
{
    lw_os_open(OS_DESKTOP); advance(600); unsigned base=objects(lw_os_root()); int tb=timers();
    lv_area_t group;lv_obj_get_coords(lw_os_control(OC_CONTROL),&group);CHECK("status icons are a bounded right-aligned group",group.x1==900 && group.x2<=1012);
    if (lw_assets_find("v42.couple.seated")) {
        lw_os_open(OS_PET); advance(500); if (lw_app_state()->pet.sleeping) tap_text("叫醒");
        const lv_image_dsc_t *d=asset_image(lw_shell_content(),"v42.couple.seated");
        CHECK("joint interaction keeps native 320 canvas",d!=NULL);
        uint32_t h=pixel_hash(d); advance(380); CHECK("joint idle really changes decoded frames",pixel_hash(asset_image(lw_shell_content(),"v42.couple.seated"))!=h);
        for (unsigned i=0;i<8;i++) {char n[64];snprintf(n,sizeof(n),"v42-daily-idle-%02u",i);capture_now(out,n);advance(160);}
        lw_os_show(OS_OVER_CONTROL); advance(400); h=pixel_hash(asset_image(lw_shell_content(),"v42.couple.seated")); advance(700);
        CHECK("covered daily room suspends frame advancement",pixel_hash(asset_image(lw_shell_content(),"v42.couple.seated"))==h); lw_os_show(OS_OVER_NONE); advance(400);
        tap_text("打招呼");
        for (unsigned i=0;i<10;i++) { char n[64]; snprintf(n,sizeof(n),"v42-daily-wave-%02u",i); capture_now(out,n); advance(120); }
        advance(500); capture_now(out,"v42-daily-restored");
        tap_text("休息"); CHECK("daily rest uses existing saved pet state",lw_app_state()->pet.sleeping); capture_now(out,"v42-daily-sleep");
        h=pixel_hash(asset_image(lw_shell_content(),"v42.couple.seated")); tap_text("打招呼"); advance(700);
        CHECK("a greeting never wakes sleeping residents",lw_app_state()->pet.sleeping && pixel_hash(asset_image(lw_shell_content(),"v42.couple.seated"))==h);
        tap_text("叫醒"); CHECK("wake restores existing pet state",!lw_app_state()->pet.sleeping);
        if(lw_assets_find("v42.dogbed.look")){
            capture_now(out,"component-dog-look");
            for(unsigned i=0;i<8;i++){char n[64];snprintf(n,sizeof(n),"component-dog-idle-%02u",i);capture_now(out,n);advance(125);}
            tap_text("休息");capture_now(out,"component-dog-sleep");tap_text("叫醒");tap_text("玩耍");capture_now(out,"component-dog-empty");advance(2300);capture_now(out,"component-dog-return");
        }
        lw_os_motion_mode(LW_MOTION_OFF); advance(400); h=pixel_hash(asset_image(lw_shell_content(),"v42.couple.seated")); advance(700);
        CHECK("motion off freezes daily scene frames",pixel_hash(asset_image(lw_shell_content(),"v42.couple.seated"))==h);
        lw_os_motion_mode(LW_MOTION_FULL); lw_os_open(OS_DESKTOP); advance(600);
        CHECK("daily scene exit releases objects and timers",objects(lw_os_root())==base && timers()==tb);
    }
    lw_os_open(OS_RPG); advance(500);
    lv_obj_t *actor=lw_os_rpg_actor(0); const lv_image_dsc_t *d=actor ? asset_image(actor,"male.walk_right") : NULL;
    if (lw_assets_find("male.walk_right")) CHECK("RPG renders formal native 256 actor",d!=NULL);
    rpg_tile(7,5);
    lw_host_pointer_t *p=lw_host_pointer(); p->x=64+10*56+28; p->y=310+5*22; p->pressed=1; advance(60); p->pressed=0;
    for (unsigned i=0;i<12;i++) { char n[64]; snprintf(n,sizeof(n),"v42-rpg-walk-%02u",i); capture_now(out,n); advance(80); }
    advance(700); CHECK("new room movement reaches surveyed clear floor",lw_os_rpg_state()->actors[0].pos.x==10 && lw_os_rpg_state()->actors[0].pos.y==5);
    rpg_tile(13,4); CHECK("writing desk footprint rejects movement",lw_os_rpg_state()->actors[0].pos.x==10 && lw_os_rpg_state()->actors[0].pos.y==5);
    for (unsigned i=0;i<12;i++) {tap_text("任务本");tap_text("回到房间");}
    lw_rpg_state_t old=*lw_os_rpg_state(); old.actors[0].pos=(lw_rpg_tile_t){1,1};old.actors[1].pos=(lw_rpg_tile_t){2,1};
    uint8_t old_bytes[LW_RPG_SAVE_BYTES]; CHECK("old-layout fixture uses frozen save encoder",lw_rpg_save_encode(&old,old_bytes,sizeof(old_bytes))==LW_RPG_SAVE_BYTES);
    unsigned rewards=reward_calls; int progress=lw_rpg_quest_progress(&old);
    lw_os_open(OS_DESKTOP); advance(600); CHECK("repeated illustrated journals release page leases",objects(lw_os_root())==base && timers()==tb);
    CHECK("write isolated local legacy-position fixture",rpg_save(NULL,old_bytes)); lw_os_open(OS_RPG); advance(500);
    const lw_rpg_state_t *restored=lw_os_rpg_state(); CHECK("old positions relocate without losing quest or duplicating reward",lw_rpg_quest_progress(restored)==progress && reward_calls==rewards && lw_rpg_walkable(restored->world->room,restored->actors[0].pos.x,restored->actors[0].pos.y) && lw_rpg_walkable(restored->world->room,restored->actors[1].pos.x,restored->actors[1].pos.y));
    lw_os_open(OS_DESKTOP); advance(600);
    /* Interrupt the real deferred Dock exit before its destination is created. */
    lv_obj_send_event(lw_os_control(OC_ALBUM),LV_EVENT_CLICKED,NULL); advance(20); lw_os_show(OS_OVER_LOCK); advance(400); tap(OC_UNLOCK); advance(500);
    CHECK("lock interrupts pending page navigation cleanly",lw_os_page()==OS_DESKTOP && lw_os_overlay()==OS_OVER_NONE);
    lw_os_boot(); advance(100); p->x=500;p->y=300;p->pressed=1;advance(60);p->pressed=0;advance(500);
    CHECK("boot can be skipped without orphaned timeline",!lw_os_boot_active() && objects(lw_os_root())==base && timers()==tb);
    desktop_objects=objects(lw_os_root()); desktop_timers=timers();
}
static void scene_v43_tests(const char *out)
{
    static const unsigned minute[]={0,299,300,539,540,1019,1020,1139,1140,1379,1380,1439};
    static const lw_day_phase_t phases[]={LW_DEEP_NIGHT,LW_DEEP_NIGHT,LW_DAWN,LW_DAWN,LW_DAY,LW_DAY,LW_DUSK,LW_DUSK,LW_NIGHT,LW_NIGHT,LW_DEEP_NIGHT,LW_DEEP_NIGHT};
    for(unsigned i=0;i<12;i++){CHECK("time preview accepts local day minute",lw_ambience_preview((int)minute[i]));CHECK("phase boundary matches five-part local day",lw_ambience_phase()==phases[i]);}
    CHECK("invalid time cannot corrupt phase",!lw_ambience_preview(1440) && !lw_ambience_preview(-2));lw_ambience_preview(-1);
    lw_os_open(OS_DESKTOP);advance(600);unsigned base=objects(lw_os_root());int tb=timers();
    advance(5100);CHECK("idle home really retracts navigation",!lw_os_dock_expanded());capture_now(out,"v43-dock-hidden");
    swipe_points(512,590,512,510);CHECK("bottom upward swipe reveals navigation without click reversal",lw_os_dock_expanded());
    lw_os_scene_focus(true);advance(400);
    lw_host_pointer_t *p=lw_host_pointer();p->x=512;p->y=585;p->pressed=1;advance(60);p->pressed=0;
    for(unsigned i=0;i<8;i++){char n[64];snprintf(n,sizeof(n),"v43-dock-open-%02u",i);capture_now(out,n);advance(60);}
    CHECK("bottom handle opens real touch navigation",lw_os_dock_expanded());tap(OC_SETTINGS);tap(OC_TIME);capture_now(out,"v43-time-settings");
    static const char *const names[]={"dawn","day","dusk","night","deep-night"};
    unsigned slept=lw_app_state()->pet.sleeping;lw_date_t anniversary=lw_app_state()->anniversary;
    for(unsigned i=0;i<5;i++){
        tap((lw_os_control_t)(OC_DAWN+i));tap(OC_HOME);advance(700);char n[64];snprintf(n,sizeof(n),"v43-home-%s",names[i]);capture_now(out,n);
        lw_os_open(OS_PET);advance(600);snprintf(n,sizeof(n),"v43-daily-%s",names[i]);capture_now(out,n);
        CHECK("daily room has no redundant title or mood words",!text_object(lw_os_root(),"小屋日常") && !text_object(lw_os_root(),"开心") && !text_object(lw_os_root(),"睡觉"));
        tap(OC_SETTINGS);tap(OC_TIME);
    }
    CHECK("atmosphere preview leaves relationship date and pet save state intact",lw_app_state()->pet.sleeping==slept && !memcmp(&anniversary,&lw_app_state()->anniversary,sizeof(anniversary)));
    tap(OC_TIME_AUTO);CHECK("automatic ambience uses actual host clock",lw_ambience_clock_valid());tap(OC_HOME);advance(600);
    CHECK("time previews release page objects and timers",objects(lw_os_root())==base && timers()==tb);
    for(unsigned mode=0;mode<3;mode++){
        lw_os_motion_mode((lw_motion_mode_t)mode);lw_app_state()->settings.animations=mode!=LW_MOTION_OFF;lw_os_open(OS_DESKTOP);advance(5400);CHECK("dock retraction works in each motion mode",!lw_os_dock_expanded());tap(OC_ALBUM);tap(OC_HOME);advance(600);
    }
    lw_os_motion_mode(LW_MOTION_FULL);lw_app_state()->settings.animations=true;lw_os_open(OS_DESKTOP);advance(600);desktop_objects=objects(lw_os_root());desktop_timers=timers();
}
static void motion_v4_tests(const char *out,bool characters)
{
    lw_os_open(OS_DESKTOP); advance(600); unsigned base=objects(lw_os_root()); int timer_base=timers();
    if (!characters) CHECK("missing role art has a visible explanation",text_object(lw_os_root(),"角色资源未安装 · 场景与应用可用")!=NULL);
    CHECK("envelope and room photo have disjoint touch regions",disjoint(lw_os_control(OC_ENVELOPE),lw_os_control(OC_ROOM_PHOTO)));
    if (lw_visual_assets_available()) CHECK("resource path cannot be replaced under live widgets",!lw_visual_assets_configure("untrusted-change"));
    lw_os_boot(); CHECK("boot timeline actually starts",lw_os_boot_active());
    for (unsigned i=0;i<11;i++) { char name[64]; snprintf(name,sizeof(name),"v4-boot-%02u",i); capture_now(out,name); advance(200); }
    CHECK("boot ends and releases its overlay",!lw_os_boot_active() && objects(lw_os_root())==base && timers()==timer_base);
    tap(OC_SETTINGS); tap(OC_PERSONAL); tap(OC_WIDGETS); tap(OC_HOME); CHECK("hidden widgets really remove anniversary and letter targets",!lw_os_control(OC_ANNIVERSARY) && !lw_os_control(OC_ENVELOPE));
    tap(OC_SETTINGS); tap(OC_PERSONAL); tap(OC_WIDGETS); tap(OC_HOME); CHECK("restored widgets are interactive again",lw_os_control(OC_ANNIVERSARY) && lw_os_control(OC_ENVELOPE));
    lw_host_pointer_t *p=lw_host_pointer(); p->x=900; p->y=20; p->pressed=1; advance(60);
    int last=-600;
    for (unsigned i=0;i<4;i++) { p->y=70+(int)i*90; advance(40); lv_obj_t *panel=lw_os_control_panel(); CHECK("top pull creates a real panel during the press",panel!=NULL); if (panel) { int y=lv_obj_get_style_translate_y(panel,0); CHECK("control center follows increasing pointer position",y>last && y<0); last=y; } char name[64]; snprintf(name,sizeof(name),"v4-pull-%02u",i); capture_now(out,name); }
    p->pressed=0; advance(500); CHECK("released pull snaps fully open",lw_os_overlay()==OS_OVER_CONTROL && lw_os_control_panel() && lv_obj_get_style_translate_y(lw_os_control_panel(),0)==0); capture_now(out,"v4-pull-open");
    p->x=650; p->y=116; p->pressed=1; advance(60); p->y=72; advance(60); capture_now(out,"v4-push-mid"); p->y=20; advance(80); p->pressed=0; advance(500); CHECK("upward header gesture closes panel",lw_os_overlay()==OS_OVER_NONE); capture_now(out,"v4-push-closed");
    swipe_points(900,20,900,78); advance(400); CHECK("short top pull cancels without a stuck overlay",lw_os_overlay()==OS_OVER_NONE);
    p->x=310; p->y=462; p->pressed=1; advance(900); p->pressed=0; advance(300); CHECK("long press on room floor preserves desktop editing",lw_os_overlay()==OS_OVER_EDIT); tap(OC_CLOSE); advance(400);
    for (unsigned theme=0;theme<3;theme++) {
        lw_os_open(OS_THEMES); tap((lw_os_control_t)(OC_THEME0+theme)); tap(OC_APPLY); lw_os_open(OS_DESKTOP); advance(600); char name[64]; snprintf(name,sizeof(name),"v4-theme-%u",theme); capture_now(out,name);
    }
    lw_os_show(OS_OVER_LETTER); for (unsigned i=0;i<5;i++) { char name[64]; snprintf(name,sizeof(name),"v4-letter-%02u",i); capture_now(out,name); advance(160); } tap(OC_CLOSE); advance(400); capture_now(out,"v4-letter-closed");
    if (characters) {
        CHECK("male idle is the Codex art provider",lw_assets_find("male.idle")!=NULL);
        CHECK("male blink has its own reviewed frame clip",lw_assets_find("male.blink")!=NULL);
        bool saw_blink=false; for (unsigned n=0;n<260;n++) { advance(20); const char *clip=lw_os_actor_clip(0); if (clip && strstr(clip,".blink")) saw_blink=true; }
        CHECK("desktop idle really schedules eye blinking",saw_blink);
        CHECK("both reviewed wave resources are available",lw_assets_find("male.wave") && lw_assets_find("qianqian.wave"));
        lw_os_open(OS_WORLD); advance(400); tap(OC_GREET); unsigned wait=0;
        while (lw_os_duo_state()->phase!=LW_DUO_ACT && wait<6000) { advance(40); wait+=40; }
        CHECK("duo approaches and enters greeting",lw_os_duo_state()->phase==LW_DUO_ACT);
        CHECK("both actors actually select wave clips",lw_os_actor_clip(0) && strstr(lw_os_actor_clip(0),".wave") && lw_os_actor_clip(1) && strstr(lw_os_actor_clip(1),".wave"));
        for (unsigned i=0;i<8;i++) { char name[64]; snprintf(name,sizeof(name),"v4-greet-%02u",i); capture_now(out,name); advance(160); }
        advance(800); CHECK("greeting naturally returns to idle clips",lw_os_duo_state()->phase==LW_DUO_FREE && lw_os_actor_clip(0) && strstr(lw_os_actor_clip(0),".idle"));
        capture_now(out,"v4-greet-restored");
    }
    tap(OC_CONTROL); tap(OC_LOCK); advance(400); capture_now(out,"v4-lock-00");
    p->x=600; p->y=430; p->pressed=1; advance(60); p->y=340; advance(80); capture_now(out,"v4-unlock-00"); p->y=250; advance(80); p->pressed=0; advance(60); capture_now(out,"v4-unlock-01"); advance(400); capture_now(out,"v4-unlock-02"); CHECK("unlock reveals the working page",lw_os_overlay()==OS_OVER_NONE);
    lw_os_open(OS_DESKTOP); advance(600);
    for (unsigned mode=0;mode<3;mode++) {
        lw_app_state()->settings.animations=mode!=LW_MOTION_OFF; lw_os_motion_mode((lw_motion_mode_t)mode); lw_os_open(OS_DESKTOP); advance(600); base=objects(lw_os_root()); timer_base=timers(); bool stable=true;
        for (unsigned n=0;n<20;n++) { lw_os_boot(); advance(2300); lw_os_show(OS_OVER_CONTROL); advance(120); lw_os_show(OS_OVER_LOCK); advance(120); tap(OC_UNLOCK); advance(500); if (objects(lw_os_root())!=base || timers()!=timer_base || lw_os_boot_active()) stable=false; }
        CHECK("boot/lock/control lifecycle stays bounded in each motion mode",stable);
        if (mode==LW_MOTION_OFF) { CHECK("off mode creates no decorative animations",lv_anim_count_running()==0); if (characters) { uint16_t frame=lw_os_actor_frame(0); advance(700); CHECK("idle stays still when motion is disabled",lw_os_actor_frame(0)==frame); } }
    }
    lw_app_state()->settings.animations=true; lw_os_motion_mode(LW_MOTION_FULL); lw_os_open(OS_DESKTOP); advance(600);
    lw_visual_stats_t visual=lw_visual_assets_stats(); CHECK("a four-card pool bounds what the session keeps resident",visual.peak_bytes<=4u*1228800u+3u*76800u); if (lw_visual_assets_available()) CHECK("full scene is reused rather than decoded on every page",visual.hits>visual.reads);
    desktop_objects=objects(lw_os_root()); desktop_timers=timers();
}
int lw_os_host_run(const char *pack_path,const char *out)
{
    const char *visual_path=getenv("LW_VISUAL_ASSETS"); lw_visual_assets_configure(visual_path ? visual_path : "assets/visual-v4/runtime"); lw_visual_aux_configure(getenv("LW_POLISH_ASSETS") ? getenv("LW_POLISH_ASSETS") : "assets/visual-v4-2/runtime");
    setvbuf(stdout,NULL,_IONBF,0); snprintf(settings_path,sizeof(settings_path),"%s/os-settings.dat",host_platform_dir());
    if (out) {
        lw_almanac_t saved;
        lw_almanac_load(&saved);
        if (!lw_almanac_reset(&saved)) return 2;
    }
    /* The ambient standby screen locks after 30 s without a touch. This suite
     * simulates far more than that in most scenarios, so it is disarmed here and
     * exercised explicitly by one check near the end - otherwise the harness
     * keeps discovering itself behind the lock overlay. */
    lw_os_ambient_autolock(false);
    snprintf(rpg_path,sizeof(rpg_path),"%s/rpg-save.dat",host_platform_dir()); if (out) remove(rpg_path);
    lw_rpg_view_host_t rpg_host={NULL,rpg_load,rpg_save,rpg_reward}; lw_os_rpg_storage(&rpg_host);
    lw_system_backend_t backend={0}; backend.simulated=true; backend.network_available=true; backend.brightness=brightness; backend.volume=volume; backend.load=out ? NULL : load; backend.store=store;
    lw_system_t system; lw_system_init(&system,&backend);
    lw_pixel_pack_t *pack=lw_pixel_pack_open(pack_path); if (pack_path && !pack) fprintf(stderr,"Character pack unavailable: running complete OS with labelled no-art fallback.\n");
    if (pack) { const char *male=getenv("LW_MALE_PACK"); if (!male) { const char *newer="assets/visual-v4-2/runtime/male.lwp"; FILE *test=fopen(newer,"rb"); if (test) {fclose(test);male=newer;}else male="assets/visual-v4/runtime/male.lwp"; } FILE *f=fopen(male,"rb"); if (f) { fclose(f); if (!lw_pixel_pack_attach_male(pack,male)) fprintf(stderr,"Male pack rejected; labelled fallback retained.\n"); } }
    if (pack) { const char *extra="assets/visual-v4/runtime/qianqian-wave.lwp"; FILE *f=fopen(extra,"rb"); if (f) { fclose(f); if (!lw_pixel_pack_attach_qianqian_clips(pack,extra)) fprintf(stderr,"Qianqian extra clips rejected; original motions retained.\n"); } }
    if (pack) { const char *path=getenv("LW_POLISH_PACK"); if (!path){FILE *f=fopen("assets/visual-v4-3/runtime/daily.lwp","rb");if(f){fclose(f);path="assets/visual-v4-3/runtime/daily.lwp";}else path="assets/visual-v4-2/runtime/polish.lwp";} FILE *f=fopen(path,"rb"); if (f) { fclose(f); if (!lw_pixel_pack_attach_polish(pack,path)) fprintf(stderr,"Optional interaction pack rejected; formal RPG art remains available.\n"); } }
    if (pack) { const char *path=getenv("LW_UI_PACK"); if (!path) path="assets/visual-v4-2/runtime/ui.lwp"; FILE *f=fopen(path,"rb"); if (f) { fclose(f); if (!lw_pixel_pack_attach_ui(pack,path)) fprintf(stderr,"Optional UI kit rejected; native controls retained.\n"); } }
    bool real_male=pack && !lw_pixel_pack_art(pack)[0].placeholder;
    if(pack){const char *path=getenv("LW_SKIN_PACK");if(!path)path="assets/visual-v4-3/runtime/skin.lwp";FILE *f=fopen(path,"rb");if(f){fclose(f);if(!lw_pixel_pack_attach_skin(pack,path))fprintf(stderr,"Component atlas rejected; native controls retained.\n");}}
    unsigned expected_leases=pack ? 2 : 0;
    unsigned role_leases=expected_leases;
    int base_timers=timers(); size_t base_bytes=lw_assets_stats().live_bytes;
    if (out) { clock_ms=lv_tick_get(); lv_tick_set_cb(fake_clock); }
    if (out) { advance(400); legacy_anim_baseline=lv_anim_count_running(); }
    if (!lw_os_start(&system,lw_pixel_pack_art(pack))) { lw_pixel_pack_close(pack); return 2; }
    if (out) advance(2300);
    if(out && lw_assets_find("v43skin.atlas")){CHECK("shared skin atlas is acquired once for multiple components",lw_skin_references()>=4 && lw_assets_stats().live_leases==role_leases+1);CHECK("scene navigation starts collapsed",!lw_os_dock_expanded());}
    if (!out) { printf("Little World OS V2 ready: " LW_HOST_PLATFORM " simulated services; --legacy restores the stable desktop.\n"); int result=lw_host_run_window(); lw_os_stop(); return lw_pixel_pack_close(pack) ? result : 2; }
    double start=host_wall_ms(), cpu_start=host_cpu_ms();
    shot(out,"01-desktop"); CHECK("OS desktop active",lw_os_page()==OS_DESKTOP);
    unsigned bc=brightness_calls,vc=volume_calls;tap(OC_CONTROL); CHECK("control overlay opens",lw_os_overlay()==OS_OVER_CONTROL);CHECK("decorative slider construction never calls device setters",brightness_calls==bc && volume_calls==vc);shot(out,"02-control-center");
    drag(OC_BRIGHTNESS,65); drag(OC_VOLUME,40); CHECK("brightness drag updates service",system.prefs.brightness>=65 && system.prefs.brightness<=72); CHECK("volume drag updates shared state",system.prefs.volume>=37 && system.prefs.volume<=43);
    unsigned remembered=system.prefs.volume;
    tap(OC_WIFI); advance(800); CHECK("asynchronous mock scan",system.network_count==3 && system.wifi==LW_WIFI_IDLE); shot(out,"03-wifi-list");
    tap(OC_AP0); CHECK("secure network opens real password input",lw_os_overlay()==OS_OVER_PASSWORD && lw_os_control(OC_PASSWORD)); shot(out,"08-wifi-password");
    if (!lw_os_control(OC_PASSWORD)) { lw_os_stop(); lw_pixel_pack_close(pack); return 1; }
    lv_obj_t *keyboard=lw_os_control(OC_KEYBOARD); CHECK("onscreen keyboard exists",keyboard!=NULL);
    if (keyboard) {
        lv_area_t keys; lv_obj_get_coords(keyboard,&keys); CHECK("keyboard stays inside screen",keys.y1>=0 && keys.y2<600 && keys.x1>=0 && keys.x2<1024);
        lw_host_pointer_t *pointer=lw_host_pointer(); pointer->x=keys.x1+82; pointer->y=keys.y1+28; pointer->pressed=1; advance(80); pointer->pressed=0; advance(120);
        CHECK("real keyboard pointer enters a character",strlen(lv_textarea_get_text(lw_os_control(OC_PASSWORD)))==1);
    }
    lv_textarea_set_text(lw_os_control(OC_PASSWORD),"short"); tap(OC_CONNECT); CHECK("short password rejected",system.wifi!=LW_WIFI_CONNECTING && system.wifi!=LW_WIFI_CONNECTED);
    lv_textarea_set_text(lw_os_control(OC_PASSWORD),"wrongpass"); tap(OC_CONNECT); advance(1200); CHECK("authentication failure is visible",system.wifi==LW_WIFI_FAILED && lw_os_overlay()==OS_OVER_PASSWORD);
    lv_textarea_set_text(lw_os_control(OC_PASSWORD),"demo-only"); tap(OC_CONNECT); advance(1200); CHECK("successful mock connection returns to list",system.wifi==LW_WIFI_CONNECTED && lw_os_overlay()==OS_OVER_WIFI);
    tap(OC_FORGET); CHECK("forget removes selected connection",!system.ssid[0] && system.wifi==LW_WIFI_IDLE);
    tap(OC_BACK); CHECK("network back returns control center",lw_os_overlay()==OS_OVER_CONTROL); tap(OC_CLOSE);
    tap(OC_SETTINGS); CHECK("Dock opens settings",lw_os_page()==OS_SETTINGS); shot(out,"04-settings");
    tap(OC_SOUND); CHECK("settings reads the same volume",lw_os_control(OC_VOLUME) && lv_slider_get_value(lw_os_control(OC_VOLUME))==(int)remembered);
    tap(OC_PERSONAL); tap(OC_THEMES); tap(OC_THEME1); CHECK("theme preview does not persist",system.prefs.theme==0); shot(out,"05-themes");
    tap(OC_CANCEL); CHECK("theme cancellation restores saved palette",system.prefs.theme==0 && lw_os_page()==OS_SETTINGS);
    tap(OC_THEMES); tap(OC_THEME1); tap(OC_APPLY); CHECK("theme confirmation commits",system.prefs.theme==1 && system.prefs.wallpaper==1);
    tap(OC_HOME); shot(out,"09-moonlight-desktop"); tap(OC_CONTROL); tap(OC_LOCK); CHECK("lock is an overlay",system.locked && lw_os_overlay()==OS_OVER_LOCK); shot(out,"06-lockscreen"); tap(OC_UNLOCK); CHECK("unlock restores existing desktop",!system.locked && lw_os_page()==OS_DESKTOP);
    lw_os_show(OS_OVER_LOCK); advance(400);
    CHECK("lock clock/date have separate bounds",disjoint(lw_os_control(OC_LOCK_CLOCK),lw_os_control(OC_LOCK_DATE)));
    CHECK("lock date/anniversary have separate bounds",disjoint(lw_os_control(OC_LOCK_DATE),lw_os_control(OC_LOCK_LOVE)));
    CHECK("lock anniversary/unlock have separate bounds",disjoint(lw_os_control(OC_LOCK_LOVE),lw_os_control(OC_UNLOCK)));
    tap(OC_UNLOCK);
    tap(OC_SETTINGS); tap(OC_PERSONAL); tap(OC_THEMES); tap(OC_THEME0); tap(OC_APPLY); tap(OC_HOME); tap(OC_WORLD); shot(out,"07-pixel-world");
    tap(OC_GREET); advance(5000); tap(OC_HOME);
    tap(OC_ENVELOPE); shot(out,"10-envelope"); tap(OC_CLOSE);
    tap(OC_WORLD); tap(OC_PET); CHECK("real pet app mounted",lw_shell_current() && !strcmp(lw_shell_current()->id,"pet")); shot(out,"11-pet-idle");
    unsigned fullness=lw_app_state()->pet.fullness; tap_text("喂食"); CHECK("existing pet action changes model",lw_app_state()->pet.fullness>=fullness); shot(out,"12-pet-interaction");
    tap(OC_ALBUM); CHECK("Dock mounts real album",lw_shell_current() && !strcmp(lw_shell_current()->id,"album")); CHECK("real empty album is explicit",text_object(lw_os_root(),"这里，等你的第一张照片")!=NULL); shot(out,"21-album-empty"); tap_text("查看示例"); tap_text("海边"); CHECK("album viewer really opens",text_object(lw_os_root(),"下一张")!=NULL); shot(out,"13-album-viewer"); tap_text("下一张"); tap_text("关闭");
    tap(OC_MUSIC); unsigned titles=text_count(lw_os_root(),"傍晚的风（DEMO）"); tap_text("下一首"); CHECK("music navigation updates real current title",text_count(lw_os_root(),"傍晚的风（DEMO）")==titles+1); shot(out,"14-music");
    tap(OC_MEMORIES); tap_text("纪念日"); shot(out,"15-anniversary"); tap_text("时间线"); CHECK("real timeline navigates",text_object(lw_os_root(),"时间线")!=NULL);
    tap(OC_GAMES); tap_text("2048"); CHECK("2048 enters inside OS",text_object(lw_os_root(),"返回游戏中心")!=NULL); shot(out,"16-2048"); tap_text("返回游戏中心");
    tap_text("贪吃蛇"); tap_text("返回游戏中心"); tap_text("打砖块"); tap_text("返回游戏中心");
    lw_shell_open("pet"); advance(400); CHECK("legacy route delegated to active OS",lw_os_page()==OS_PET && lw_shell_content()!=NULL); lw_shell_home(); advance(400); CHECK("legacy home returns OS desktop",lw_os_page()==OS_DESKTOP);
    tap(OC_WORLD); tap(OC_RPG); CHECK("RPG enters from real OS",lw_os_page()==OS_RPG && lw_os_rpg_state()!=NULL); shot(out,"17-rpg-room");
    tap_text("任务本"); shot(out,"18-rpg-journal"); tap_text("回到房间");
    rpg_tile(2,2); CHECK("blocked furniture rejects touch move",lw_os_rpg_state()->actors[0].pos.x==6 && lw_os_rpg_state()->actors[0].pos.y==5);
    lw_host_pointer_t *prop=lw_host_pointer(); prop->x=362;prop->y=320;prop->pressed=1;advance(80);prop->pressed=0;advance(2600);
    CHECK("actual photo box hit region approaches adjacent floor",lw_rpg_hotspot_near(lw_os_rpg_state())==0 && !lw_rpg_walkable(lw_os_rpg_state()->world->room,5,3));
    CHECK("actual furniture touch opens dialogue on arrival",lw_os_rpg_state()->dialogue_active); shot(out,"19-rpg-dialogue");
    unsigned tick_before=lw_os_rpg_state()->tick_ms; advance(1000); CHECK("dialogue suspends game clock",lw_os_rpg_state()->tick_ms==tick_before);
    tap_text("下一句"); tap_text("下一句"); CHECK("photo dialogue commits quest item",lw_rpg_quest_progress(lw_os_rpg_state())==1);
    tap(OC_CONTROL); tick_before=lw_os_rpg_state()->tick_ms; advance(1000); CHECK("OS overlay suspends RPG",lw_os_rpg_state()->tick_ms==tick_before); tap(OC_CLOSE);
    rpg_tile(12,4); tap_text("查看身边物品"); tap_text("下一句"); tap_text("下一句"); CHECK("second quest item",lw_rpg_quest_progress(lw_os_rpg_state())==2);
    rpg_tile(4,3); tap_text("查看身边物品"); tap_text("下一句"); CHECK("quest completes with one reward",lw_rpg_quest_is_complete(lw_os_rpg_state()) && reward_calls==1);
    for (unsigned i=0;i<8;i++) {char n[64];snprintf(n,sizeof(n),"v42-rpg-reward-%02u",i);capture_now(out,n);advance(100);}
    shot(out,"20-rpg-reward"); tap_text("收好奖励");
    tap(OC_HOME); tap(OC_WORLD); tap(OC_RPG); CHECK("RPG progress reloads from separate save",lw_rpg_quest_progress(lw_os_rpg_state())==3 && reward_calls==1); tap(OC_HOME);
    experience_tests(&system,out);
    motion_v4_tests(out,pack!=NULL);
    polish_v42_tests(out);
    scene_v43_tests(out);
    unsigned before=objects(lw_os_root()); int timer_before=timers(); bool clean=true;expected_leases=lw_assets_stats().live_leases;
    for (int i=0;i<100;i++) { lw_os_show(OS_OVER_CONTROL); advance(60); lw_os_show(OS_OVER_WIFI); advance(60); lw_os_show(OS_OVER_NONE); advance(60); if (objects(lw_os_root())!=before || timers()!=timer_before || lw_assets_stats().live_leases!=expected_leases) clean=false; }
    CHECK("100 overlay cycles preserve page objects timers and leases",clean);
    clean=true;
    for (int i=0;i<100;i++) {
        static const lw_os_page_t pages[]={OS_SETTINGS,OS_WORLD,OS_ALBUM,OS_MEMORIES,OS_MUSIC,OS_GAMES,OS_PET,OS_RPG};
        for (unsigned j=0;j<sizeof(pages)/sizeof(pages[0]);j++) { lw_os_open(pages[j]); advance(80); }
        lw_os_open(OS_DESKTOP); advance(300);
        if (timers()!=timer_before || objects(lw_os_root())!=before || lw_assets_stats().live_leases!=expected_leases) clean=false;
    }
    CHECK("100 page cycles release replaced views",clean);
    lw_os_open(OS_SETTINGS); tap(OC_DISPLAY); CHECK("brightness shared with settings",lw_os_control(OC_BRIGHTNESS) && lv_slider_get_value(lw_os_control(OC_BRIGHTNESS))==system.prefs.brightness);
    CHECK("safe minimum",lw_system_brightness(&system,0) && system.prefs.brightness==10); lw_system_brightness(&system,70); lw_system_save(&system);
    backend.load=load; lw_system_t reloaded; lw_system_init(&reloaded,&backend); CHECK("restart restores independent OS preferences",reloaded.prefs.volume==system.prefs.volume && reloaded.prefs.brightness==70 && reloaded.prefs.theme==system.prefs.theme);
    uint8_t encoded[LW_SYS_PREF_BYTES]; lw_system_encode(&system.prefs,encoded); encoded[5]^=1; lw_preferences_t invalid; CHECK("corrupt preferences rejected",!lw_system_decode(&invalid,encoded));
    /* Ambient standby, exercised instead of assumed: with the timer armed and no
     * touch for 31 simulated seconds the idle screen must take over; tapping the
     * unlock control must hand the desktop back and return the timer to zero. */
    lw_os_open(OS_DESKTOP); advance(400);
    lw_os_ambient_autolock(true);
    advance(31000);
    CHECK("30 s idle arms the ambient lock screen",lw_os_overlay()==OS_OVER_LOCK);
    CHECK("ambient lock screen offers a way back",lw_os_control(OC_UNLOCK)!=NULL);
    tap(OC_UNLOCK); advance(700);
    CHECK("unlocking leaves the ambient screen",lw_os_overlay()==OS_OVER_NONE);
    lw_os_ambient_autolock(false);
    unsigned common_checks=checks;
    double new_start=host_wall_ms(), new_cpu_start=host_cpu_ms();
    lw_day_t almanac_clock;
    lw_day_init(&almanac_clock,NULL);
    CHECK("almanac starts with a fixed afternoon time",lw_day_set_manual(&almanac_clock,2026,11,24,15,4,480,lv_tick_get()));
    lw_ui_clock_attach(&almanac_clock);
    advance(1200);
    almanac_tests(out,&almanac_clock);
    lw_ui_clock_attach(NULL);
    CHECK("manual date and time editor",lw_clock_settings_host_test(out)==0);
    unsigned feature_checks=checks-common_checks;
    double feature_wall=host_wall_ms()-new_start, feature_cpu=host_cpu_ms()-new_cpu_start;
    size_t peak=lw_assets_stats().peak_bytes; lw_os_stop(); CHECK("OS stop releases frame memory",lw_assets_stats().live_bytes==base_bytes && lw_assets_stats().live_leases==0); CHECK("OS stop releases timers",timers()==base_timers); CHECK("stable shell restored",lw_shell_current() && !strcmp(lw_shell_current()->id,"home"));
    CHECK("all shared skin pieces release their single atlas lease",lw_skin_references()==0);(void)role_leases;
    CHECK("wallpaper animation context released",lw_os_scene_live_bytes()==0); CHECK("photo source released at OS stop",photo_live==0);
    lw_visual_stats_t visual=lw_visual_assets_stats(); CHECK("all visual scene references and bytes released",visual.refs==0 && visual.live_bytes==0);
    advance(400); CHECK("animation count returns to the restored legacy breathing baseline",lv_anim_count_running()==legacy_anim_baseline);
    lw_file_cache_stats_t cache=lw_pixel_pack_cache_stats(pack);
    CHECK("real frame file cache stays bounded",cache.peak_bytes<=cache.budget_bytes);
    CHECK("private pack uses real read-ahead",!pack || (cache.prefetched>0 && cache.hits>0));
    CHECK("pack release joins read-ahead worker",lw_pixel_pack_close(pack));
    double elapsed=host_wall_ms()-start-feature_wall, cpu_elapsed=host_cpu_ms()-cpu_start-feature_cpu;
    size_t working_set=host_peak_working_set_bytes();
    char report[600]; snprintf(report,sizeof(report),"%s/runtime.json",out); FILE *f=fopen(report,"wb");
    if (f) { fprintf(f,"{\n\"checks\":%u,\n\"failures\":%u,\n\"feature_checks\":%u,\n\"overlay_cycles\":100,\n\"page_cycles\":100,\n\"pixel_peak_bytes\":%zu,\n\"working_set_peak_bytes\":%zu,\n\"wall_ms\":%.3f,\n\"process_cpu_ms\":%.3f,\n\"feature_wall_ms\":%.3f,\n\"feature_process_cpu_ms\":%.3f,\n\"virtual_clock_unthrottled\":true,\n\"network\":\"" LW_HOST_PLATFORM " simulated services\",\n\"art\":\"%s\",\n\"board_tested\":false\n}\n",checks,failures,feature_checks,peak,working_set,elapsed,cpu_elapsed,feature_wall,feature_cpu,expected_leases ? (real_male ? "original qianqian + Codex male; reviewed breathing blink and wave frames" : "original qianqian and TEST A fallback") : "no character pack; labelled fallback"); fclose(f); } else failures++;
    snprintf(report,sizeof(report),"%s/storage.json",out); f=fopen(report,"wb");
    if (f) { fprintf(f,"{\"implementation\":\"actual " LW_HOST_PLATFORM " filesystem and worker thread\",\"budget_bytes\":%zu,\"peak_cache_bytes\":%zu,\"metadata_bytes\":%zu,\"hits\":%u,\"misses\":%u,\"file_reads\":%u,\"prefetched\":%u,\"evictions\":%u,\"read_failures\":%u,\"lvgl_pixel_peak_bytes\":%zu,\"tf_hardware_tested\":false}\n",cache.budget_bytes,cache.peak_bytes,cache.metadata_bytes,cache.hits,cache.misses,cache.reads,cache.prefetched,cache.evictions,cache.failures,peak); fclose(f); } else failures++;
    snprintf(report,sizeof(report),"%s/experience.json",out); f=fopen(report,"wb");
    if (f) { fprintf(f,"{\"desktop_objects\":%u,\"OS_active_timers\":%d,\"restored_legacy_animation_baseline\":%u,\"animations_after_stop\":%u,\"photo_peak_live\":%u,\"photo_live_after_stop\":%u,\"photo_fixture_bytes\":12288,\"scene_context_live_bytes_after_stop\":%zu,\"lock_reuse_cycles\":100,\"rapid_overlay_cycles\":100,\"page_cycles_per_motion_mode\":20,\"media_is_technical_fixture\":true}\n",desktop_objects,desktop_timers,legacy_anim_baseline,lv_anim_count_running(),photo_peak,photo_live,lw_os_scene_live_bytes()); fclose(f); } else failures++;
    snprintf(report,sizeof(report),"%s/visual.json",out); f=fopen(report,"wb"); if (f) { fprintf(f,"{\"live_bytes_after_stop\":%zu,\"peak_scene_bytes\":%zu,\"refs_after_stop\":%u,\"reads\":%u,\"cache_hits\":%u,\"load_failures\":%u,\"full_scene_limit\":1,\"thumbnail_limit\":3,\"hardware_tested\":false}\n",visual.live_bytes,visual.peak_bytes,visual.refs,visual.reads,visual.hits,visual.failures); fclose(f); }
    printf("OS V2: %u checks, %u failures; 100 overlay cycles; peak pixels %zu B.\n",checks,failures,peak);
    printf("File cache: peak %zu / %zu B; hits %u; prefetched %u; evictions %u.\n",cache.peak_bytes,cache.budget_bytes,cache.hits,cache.prefetched,cache.evictions);
    return failures ? 1 : 0;
}
