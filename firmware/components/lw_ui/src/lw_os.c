/* Little World OS: real LVGL controls over a shared service model. SPDX-License-Identifier: MIT */
#include "lw_os.h"
#include "lw_storage.h"
#include "lw_os_design.h"
#include "lw_theme.h"
#include "lw_apps.h"
#include "lw_shell.h"
#include "lw_app_state.h"
#include "lw_almanac_view.h"
#include "lw_clock_settings.h"
#include "lw_ui_content.h"
#include "lw_ui_clock.h"
#include "lw_visual_assets.h"
#include "lw_polish.h"
#include "lw_ambience.h"
#include "lw_skin.h"
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
LV_FONT_DECLARE(lw_font_88);
typedef struct {
    lw_system_t *system; const lw_actor_art_t *art;
    lv_obj_t *root,*previous,*content,*mount,*over,*closing,*foreground,*toast,*clock,*net_icon,*volume_icon,*mute_badge;
    lv_obj_t *base_controls[OC_COUNT],*over_controls[OC_COUNT];
    lw_duo_t duo; lw_sprite_t *sprites[2]; const lw_clip_t *clips[2]; lv_obj_t *shadows[2];
    const lw_app_t *legacy;
    lw_rpg_view_t *rpg;
    lw_almanac_view_t almanac;
    bool refresh_widgets;
    lv_obj_t *journal_status;
    lw_os_page_t page; lw_os_overlay_t overlay;
    lv_timer_t *timer; uint32_t last_tick,last_revision,toast_ms,last_clock; lw_wifi_status_t last_wifi;
    unsigned preview_theme,preview_wallpaper,selected_ap,section;
    int pending,navigation; uint32_t navigation_ms; bool building_overlay; uint8_t last_legacy_volume; unsigned front_actor;
    int lock_press_y; bool lock_dragging,lock_ready;
    unsigned painted_wallpaper; bool painted;
    lw_os_page_t theme_return;
    bool caps_refresh_on_unlock;
    lv_obj_t *control_panel,*boot;
    /* Title block of the splash; kept so boot_finish() can animate it instead
     * of rebuilding it after the page is ready. */
    lv_obj_t *boot_logo;
    lw_sprite_t *lock_sprites[2];
    lw_sprite_t *lock_couple;
    lv_obj_t *lock_photo_area,*lock_photo_caption,*lock_hint;
    lv_obj_t *lock_photo_img;
    unsigned lock_photo_idx; uint32_t lock_photo_ms,ambient_idle;
    unsigned story_step; bool story_offered,story_replay;
    lw_sprite_t *story_couple;
    lw_sprite_t *boot_sprites[2];
    int pull_last_y,pull_velocity; uint32_t pull_last_tick;
    int pull_start,pull_distance; bool pull_active,pull_opening,pull_moved,reverse_page;
    uint32_t suppress_control_until,boot_ms,lock_ms;
    lv_obj_t *dock,*dock_handle,*light;uint32_t dock_idle;bool dock_expanded;lw_day_phase_t phase;
    /* Tick gap accounting for lw_os_tick_stats(); see lw_os.h. */
    uint32_t tick_calls,tick_last,tick_max_gap,tick_gap_sum;
    /* Boot overlay evidence for lw_os_boot_stats(); see lw_os.h. */
    uint32_t boot_frames,boot_started_tick,boot_visible_ms,boot_elapsed_ms; bool boot_skipped;
} os_t;
static os_t *s;
/* First-frame budget of the last build; see lw_os_frame_stats() in lw_os.h. */
static lw_file_cache_t *s_cache;
void lw_os_bind_cache(struct lw_file_cache *cache) { s_cache=cache; }

/* Ambient standby: after 30 s without a touch the desk ornament turns into its
 * lock-screen face. Armed by default; the host harness disarms it (it simulates
 * thousands of idle seconds) and exercises the timer in one explicit check. */
static bool s_autolock = true;
void lw_os_ambient_autolock(bool on)
{
    s_autolock = on;
    if (!on && s) s->ambient_idle = 0;
}
bool lw_os_ambient_autolock_enabled(void) { return s_autolock; }
static lw_os_frame_stats_t s_frames;
/* Tick at lw_os_start() entry; the first flush measures the black-screen wait
 * against it. */
static uint32_t s_start_tick;
static void first_flush(lv_event_t *e)
{
    (void)e;
    if (!s_frames.first_frame_ms) s_frames.first_frame_ms=lv_tick_get()-s_start_tick;
}
/* Per-frame timing. sched reports the gap between 20 ms timer ticks, which
 * stays at 20 ms even while a single frame costs a second; these two events
 * bracket one lv_refr_now()/flush so a slow frame can be counted and its cost
 * kept. Printing happens in the tick, never inside the render. */
static uint32_t s_frame_start;
static uint32_t s_reported_slow;
static void render_start_cb(lv_event_t *e)
{
    (void)e;
    s_frame_start=lv_tick_get();
}
static void render_ready_cb(lv_event_t *e)
{
    (void)e;
    if (!s_frame_start) return;
    const uint32_t spent=lv_tick_get()-s_frame_start;
    s_frame_start=0;
    if (spent<50) return;
    s_frames.frame_slow++;
    s_frames.frame_last_ms=spent;
}
static lw_os_capabilities_t capabilities; static bool explicit_capabilities;
/* Boot warm-up: which card to read next, and when. See warm_pump(). */
static unsigned s_warm_step;
static uint32_t s_warm_at;
static unsigned s_warm_rounds;
static bool s_warm_cc_done;
bool lw_os_volume_available(void) { return !s || capabilities.volume!=LW_SERVICE_UNAVAILABLE; }
static void render(void);
static void refresh(void); static void show_overlay(lw_os_overlay_t);
static void clock_fields(unsigned *hour, unsigned *minute, char *qualifier, size_t cap, bool *demo);
static void derive_capabilities(const lw_system_t *system)
{ lw_service_state_t ready=system->backend.simulated ? LW_SERVICE_SIMULATED : LW_SERVICE_READY; capabilities=(lw_os_capabilities_t){system->backend.brightness ? ready : LW_SERVICE_UNAVAILABLE,system->backend.volume ? ready : LW_SERVICE_UNAVAILABLE,system->backend.network_available ? ready : LW_SERVICE_UNAVAILABLE,LW_SERVICE_UNAVAILABLE,LW_SERVICE_UNAVAILABLE}; }
void lw_os_capabilities(const lw_os_capabilities_t *value)
{
    explicit_capabilities=value!=NULL; if (value) capabilities=*value; else if (s) derive_capabilities(s->system);
    if (s) {
        if (s->system->locked) { s->caps_refresh_on_unlock=true; refresh(); }
        else { lw_os_overlay_t prior=s->overlay; render(); if (prior!=OS_OVER_NONE) show_overlay(prior); }
    }
}
static const char *service_text(lw_service_state_t state)
{ return state==LW_SERVICE_READY ? "设备服务已就绪" : state==LW_SERVICE_SIMULATED ? "模拟调节 · 无硬件输出" : "设备服务尚未接入"; }
static lw_rpg_view_host_t rpg_storage;
void lw_os_rpg_storage(const lw_rpg_view_host_t *host) { if (!s) { memset(&rpg_storage,0,sizeof(rpg_storage)); if (host) rpg_storage=*host; } }
const lw_rpg_state_t *lw_os_rpg_state(void) { return s ? lw_rpg_view_state(s->rpg) : NULL; }
bool lw_os_rpg_has_art(void) { return s && lw_rpg_view_has_art(s->rpg); }
lv_obj_t *lw_os_rpg_actor(unsigned i) { return s ? lw_rpg_view_actor(s->rpg,i) : NULL; }
void lw_os_rpg_perf(lw_rpg_perf_t *out) { if (s && s->rpg) lw_rpg_view_perf(out); else if (out) memset(out,0,sizeof(*out)); }
void lw_os_rpg_perf_reset(void) { lw_rpg_view_perf_reset(); }
static const char *const section_names[]={"网络","显示与亮度","声音","个性化","日期与时间","存储","关于设备"};
static const lw_os_palette_t *palette(void) { return lw_os_palette(s->page==OS_THEMES ? s->preview_theme : s->system->prefs.theme); }
static void render(void); static void show_overlay(lw_os_overlay_t); static void refresh(void);
static void pull_touch(lv_event_t *);
static void bind_pull(lv_obj_t *o)
{ lv_obj_add_flag(o,LV_OBJ_FLAG_CLICKABLE|LV_OBJ_FLAG_PRESS_LOCK); lv_obj_add_event_cb(o,pull_touch,LV_EVENT_PRESSED,NULL); lv_obj_add_event_cb(o,pull_touch,LV_EVENT_PRESSING,NULL); lv_obj_add_event_cb(o,pull_touch,LV_EVENT_RELEASED,NULL); lv_obj_add_event_cb(o,pull_touch,LV_EVENT_PRESS_LOST,NULL); }
static void route_app(const char *id)
{
    static const char *const names[]={"home","pet","album","memories","music","arcade","settings"};
    static const int routes[]={OC_HOME,OC_PET,OC_ALBUM,OC_MEMORIES,OC_MUSIC,OC_GAMES,OC_SETTINGS};
    if (!s || !id) return;
    for (unsigned i=0;i<sizeof(routes)/sizeof(routes[0]);i++) if (!strcmp(id,names[i])) { s->pending=routes[i]; return; }
}
static void route_refresh(void) { if (s) s->pending=OC_REFRESH; }
static lv_obj_t *route_content(void) { return s ? s->mount : NULL; }
static const lw_app_t *route_current(void) { return s ? s->legacy : NULL; }
static const lw_shell_host_t shell_host={route_app,route_refresh,route_content,route_current};
static void event_action(lv_event_t *event)
{ if (s) { int id=(int)(intptr_t)lv_event_get_user_data(event); if (id==OC_CONTROL && (int32_t)(s->suppress_control_until-lv_tick_get())>0) return; s->pending=id; } }
static void register_control(lv_obj_t *o,lw_os_control_t id)
{ (s->building_overlay ? s->over_controls : s->base_controls)[id]=o; }
static bool available(lw_os_control_t id)
{
    if (id==OC_BRIGHTNESS) return capabilities.brightness!=LW_SERVICE_UNAVAILABLE;
    if (id==OC_VOLUME || id==OC_MUTE) return capabilities.volume!=LW_SERVICE_UNAVAILABLE;
    if (id==OC_WIFI || id==OC_WIFI_TOGGLE || id==OC_SCAN || id==OC_CONNECT) return capabilities.wifi!=LW_SERVICE_UNAVAILABLE;
    return true;
}
static lv_obj_t *button(lv_obj_t *parent,const char *name,int x,int y,int w,int h,lw_os_control_t id,bool primary)
{
    const lw_os_palette_t *c=palette(); lv_obj_t *o=lw_os_box(parent,x,y,w,h,primary ? 0xb87686 : 0xf0dec5,10,primary ? 230 : 192);
    lv_obj_set_style_border_width(o,1,0);lv_obj_set_style_border_color(o,lv_color_hex(0xc3a28c),0);lv_obj_set_style_border_opa(o,90,0);
    lv_obj_add_flag(o,LV_OBJ_FLAG_CLICKABLE); lv_obj_set_style_bg_opa(o,200,LV_STATE_PRESSED);
    lv_obj_t *text=lw_os_label(o,name,&lw_font_18,0,0,w,primary ? 0xffffff : c->text); lv_obj_set_style_text_align(text,LV_TEXT_ALIGN_CENTER,0); lv_obj_center(text);
    lw_os_motion_touch(o); lv_obj_set_style_border_width(o,1,LV_STATE_PRESSED); lv_obj_set_style_border_color(o,lv_color_hex(c->accent),LV_STATE_PRESSED);
    if (!available(id)) { lv_obj_add_state(o,LV_STATE_DISABLED); lv_obj_set_style_opa(o,110,LV_STATE_DISABLED); }
    lv_obj_add_event_cb(o,event_action,LV_EVENT_CLICKED,(void *)(intptr_t)id); register_control(o,id); return o;
}
static lv_obj_t *icon_button(lv_obj_t *parent,lw_os_icon_t icon,int x,int y,int size,lw_os_control_t id)
{
    lv_obj_t *o=button(parent,"",x,y,size,size,id,false); lw_os_icon(o,icon,(size-28)/2,(size-28)/2,28,palette()->text); return o;
}
static lv_obj_t *surface(lv_obj_t *parent,int x,int y,int w,int h,int radius)
{
    lv_obj_t *o=lw_os_box(parent,x,y,w,h,0xffefd8,radius>16 ? 16 : radius,238);
    lv_obj_set_style_border_color(o,lv_color_hex(palette()->line),0); lv_obj_set_style_border_width(o,1,0);
    lv_obj_set_style_shadow_color(o,lv_color_hex(0x715445),0); lv_obj_set_style_shadow_width(o,10,0); lv_obj_set_style_shadow_opa(o,14,0); lv_obj_set_style_shadow_offset_y(o,3,0); return o;
}
static const char *wifi_text(void)
{
    switch (s->system->wifi) {
    case LW_WIFI_OFF:return "无线网络已关闭";
    case LW_WIFI_SCANNING:return "正在寻找附近网络…";
    case LW_WIFI_CONNECTING:return "正在连接…";
    case LW_WIFI_CONNECTED:
        if (s->system->ip[0]) {
            static char lease[56];
            snprintf(lease, sizeof(lease), "%s \u00b7 %s", s->system->ssid, s->system->ip);
            return lease;
        }
        return s->system->ssid;
    case LW_WIFI_FAILED:return "连接失败，请检查密码";
    case LW_WIFI_UNSUPPORTED:return "无线驱动尚未接入";
    default:return "选择一个网络";
    }
}
static void clear_overlay(void)
{
    if (s->closing) { lv_obj_delete(s->closing); s->closing=NULL; }
    if (s->over) lv_obj_delete(s->over);
    s->over=NULL; s->overlay=OS_OVER_NONE;
    s->control_panel=NULL; s->lock_sprites[0]=s->lock_sprites[1]=NULL;
    s->lock_couple=NULL; s->lock_photo_area=s->lock_photo_caption=s->lock_hint=s->lock_photo_img=NULL; s->story_couple=NULL;
    lw_rpg_view_suspend(s->rpg,false);
    memset(s->over_controls,0,sizeof(s->over_controls)); s->building_overlay=false;
}
static void fade(void *object,int32_t value) { lv_obj_set_style_opa(object,(lv_opa_t)value,0); }
static void faded(lv_anim_t *anim) { if (s && s->closing==anim->var) s->closing=NULL; lv_obj_delete(anim->var); }
static void dismiss_overlay(void)
{
    if (!s->over) return;
    if (lw_os_motion_get()!=LW_MOTION_FULL) { clear_overlay(); return; }
    if (s->closing) lv_obj_delete(s->closing);
    s->closing=s->over;
    if (s->overlay!=OS_OVER_CONTROL && s->overlay!=OS_OVER_LOCK && lv_obj_get_child_count(s->over)) lw_os_motion(lv_obj_get_child(s->over,-1),LW_MOVE_DISMISS);
    lv_anim_t anim; lv_anim_init(&anim); lv_anim_set_var(&anim,s->over); lv_anim_set_exec_cb(&anim,fade);
    lv_anim_set_values(&anim,255,0); lv_anim_set_duration(&anim,180); lv_anim_set_completed_cb(&anim,faded); lv_anim_start(&anim);
    if (s->overlay==OS_OVER_CONTROL && s->control_panel) lw_os_motion_slide(s->control_panel,lv_obj_get_style_translate_y(s->control_panel,0),-542,210,0,false);
    if (s->overlay==OS_OVER_LOCK) lw_os_motion_slide(s->over,lv_obj_get_style_translate_y(s->over,0),-600,240,0,false);
    s->over=NULL; s->overlay=OS_OVER_NONE; memset(s->over_controls,0,sizeof(s->over_controls));
    s->control_panel=NULL; s->lock_sprites[0]=s->lock_sprites[1]=NULL;
    s->lock_couple=NULL; s->lock_photo_area=s->lock_photo_caption=s->lock_hint=s->lock_photo_img=NULL; s->story_couple=NULL;
    lw_rpg_view_suspend(s->rpg,false);
}
static void slider_event(lv_event_t *event)
{
    lv_obj_t *o=lv_event_get_target_obj(event); int kind=(int)(intptr_t)lv_event_get_user_data(event);
    bool ok=kind==OC_BRIGHTNESS ? lw_system_brightness(s->system,lv_slider_get_value(o)) : lw_system_volume(s->system,lv_slider_get_value(o));
    if (!ok) lw_os_notify("设备服务暂不可用");
    if (lv_event_get_code(event)==LV_EVENT_RELEASED) { if (!lw_system_save(s->system)) lw_os_notify("设置未保存，请重试"); }
    refresh();
}
static lv_obj_t *slider(lv_obj_t *parent,int x,int y,int w,int h,lw_os_control_t id)
{
    lv_obj_t *o=lv_slider_create(parent); lv_obj_set_pos(o,x,y); lv_obj_set_size(o,w,h); lv_slider_set_range(o,id==OC_BRIGHTNESS ? 10 : 0,100);
    lv_obj_set_style_bg_color(o,lv_color_hex(palette()->line),LV_PART_MAIN); lv_obj_set_style_bg_opa(o,255,LV_PART_MAIN);
    lv_obj_set_style_bg_color(o,lv_color_hex(palette()->accent),LV_PART_INDICATOR); lv_obj_set_style_bg_color(o,lv_color_hex(palette()->surface),LV_PART_KNOB);
    lv_obj_set_style_pad_all(o,7,LV_PART_KNOB); lv_obj_set_style_radius(o,16,LV_PART_MAIN); lv_obj_set_style_radius(o,16,LV_PART_INDICATOR);
    lv_obj_set_ext_click_area(o,16); lv_obj_add_event_cb(o,slider_event,LV_EVENT_VALUE_CHANGED,(void *)(intptr_t)id); lv_obj_add_event_cb(o,slider_event,LV_EVENT_RELEASED,(void *)(intptr_t)id);
    lv_obj_set_style_border_width(o,2,LV_PART_KNOB); lv_obj_set_style_border_color(o,lv_color_hex(palette()->accent),LV_PART_KNOB);
    if (!available(id)) { lv_obj_add_state(o,LV_STATE_DISABLED); lv_obj_set_style_opa(o,95,0); }
    register_control(o,id); return o;
}
static void gesture(lv_event_t *event)
{
    if (!s) return;
    if (lv_event_get_code(event)==LV_EVENT_LONG_PRESSED && s->page==OS_DESKTOP && s->overlay==OS_OVER_NONE) s->pending=OC_EDITOR;
    else if (lv_event_get_code(event)==LV_EVENT_GESTURE) {
        if (s->pull_active || (int32_t)(s->suppress_control_until-lv_tick_get())>0) return;
        lv_indev_t *indev=lv_indev_active(); lv_point_t point; if (!indev) return; lv_indev_get_point(indev,&point);
        if (point.x>740 && lv_indev_get_gesture_dir(indev)==LV_DIR_BOTTOM) s->pending=OC_CONTROL;
    }
}
static void build_status(void)
{
    const lw_os_palette_t *c=palette();
    lv_obj_t *bar=lw_os_box(s->root,0,0,1024,44,0xfff0dc,0,0); bind_pull(bar);
    lw_skin_place(s->root,SK_TIME,18,0);lw_skin_place(s->root,SK_STATUS_GROUP,816,7);
    s->clock=lw_os_label(s->root,"",&lw_font_18,44,12,300,0x654c4c);
    lv_obj_t *entry=button(s->root,"",900,2,112,44,OC_CONTROL,false);lv_obj_set_style_bg_opa(entry,0,0);lv_obj_set_style_border_width(entry,0,0);
    s->net_icon=lw_os_icon(entry,OS_I_WIFI,8,8,24,c->text); s->volume_icon=lw_os_icon(entry,OS_I_VOLUME,48,8,24,c->text);
    s->mute_badge=lw_os_label(entry,"静",&lw_font_18,50,8,28,c->muted);
    lw_os_icon(entry,OS_I_HEART,88,8,24,0xa57577);
    lv_obj_add_flag(entry,LV_OBJ_FLAG_GESTURE_BUBBLE); lv_obj_add_event_cb(entry,gesture,LV_EVENT_GESTURE,NULL);
    bind_pull(entry);
}
static void dock_set(bool open)
{
    if(!s || !s->dock || s->dock_expanded==open) return;
    s->dock_expanded=open;s->dock_idle=0;
    lw_os_motion_slide(s->dock,lv_obj_get_style_translate_y(s->dock,0),open ? 0 : 94,300,0,open);
    lv_obj_set_style_opa(s->dock_handle,open ? 0 : 240,0);
    if(open)lv_obj_remove_flag(s->dock_handle,LV_OBJ_FLAG_CLICKABLE);else lv_obj_add_flag(s->dock_handle,LV_OBJ_FLAG_CLICKABLE);
}
bool lw_os_dock_expanded(void){return s && s->dock_expanded;}
void lw_os_scene_focus(bool focused){if(s && s->dock)dock_set(!focused);}
static void dock_touch(lv_event_t *e)
{
    if(!s)return;
    if(lv_event_get_code(e)==LV_EVENT_CLICKED)dock_set(!s->dock_expanded);
    else if(lv_event_get_code(e)==LV_EVENT_GESTURE){lv_indev_t *i=lv_indev_active();if(i && lv_indev_get_gesture_dir(i)==LV_DIR_TOP){dock_set(true);lv_indev_wait_release(i);}}
}
static void build_dock(void)
{
    const lw_os_palette_t *c=palette(); lv_obj_t *dock=surface(s->root,256,515,512,75,0);s->dock=dock;s->dock_expanded=true;s->dock_idle=0;
    if(lw_skin_place(dock,SK_DOCK,0,0)){lv_obj_set_style_bg_opa(dock,0,0);lv_obj_set_style_border_width(dock,0,0);lv_obj_set_style_shadow_width(dock,0,0);}
    static const lw_os_icon_t icons[]={OS_I_HOME,OS_I_ALBUM,OS_I_HEART,OS_I_MUSIC,OS_I_GAME,OS_I_SETTINGS};
    static const char *const names[]={"小世界","相册","回忆","音乐","一起玩","设置"};
    static const lw_os_control_t ids[]={OC_WORLD,OC_ALBUM,OC_MEMORIES,OC_MUSIC,OC_GAMES,OC_SETTINGS};
    for (int i=0;i<6;i++) {
        lv_obj_t *item=button(dock,"",14+i*82,0,76,52,ids[i],false);lv_obj_set_style_bg_opa(item,0,0);lv_obj_set_style_border_width(item,0,0);
        lw_os_icon(item,icons[i],30,3,16,0x75595c);
        lw_os_label(item,names[i],&lw_font_18,0,21,76,0x654c4c);lv_obj_set_style_text_align(lv_obj_get_child(item,-1),LV_TEXT_ALIGN_CENTER,0);
        if (((s->page==OS_DESKTOP || s->page==OS_WORLD || s->page==OS_PET || s->page==OS_RPG) && i==0)||(s->page==OS_SETTINGS && i==5)||(s->page>=OS_ALBUM && s->page<=OS_GAMES && (int)s->page-OS_ALBUM+1==i)) lw_os_box(item,28,43,20,2,c->accent,1,200);
    }
    s->dock_handle=lw_os_box(s->root,452,556,120,44,0,0,0);lv_obj_add_flag(s->dock_handle,LV_OBJ_FLAG_GESTURE_BUBBLE);
    if(lw_skin_place(s->dock_handle,SK_COLLAPSED,28,0)){lv_obj_t *arrow=lw_os_icon(s->dock_handle,OS_I_BACK,47,10,20,0x8f6c64);lv_obj_set_style_transform_pivot_x(arrow,10,0);lv_obj_set_style_transform_pivot_y(arrow,10,0);lv_obj_set_style_transform_rotation(arrow,900,0);}else lw_os_box(s->dock_handle,34,34,52,4,0x956f69,2,180);
    lv_obj_add_event_cb(s->dock_handle,dock_touch,LV_EVENT_CLICKED,NULL);lv_obj_add_event_cb(s->dock_handle,dock_touch,LV_EVENT_GESTURE,NULL);register_control(s->dock_handle,OC_DOCK_TOGGLE);
    if(s->page==OS_DESKTOP || s->page==OS_WORLD || s->page==OS_PET || s->page==OS_RPG){dock_set(false);lw_os_motion_cancel(dock);lv_obj_set_style_translate_y(dock,94,0);}else lv_obj_set_style_opa(s->dock_handle,0,0);
}
static const lw_clip_t *art_clip(unsigned actor,const char *name)
{ for (unsigned j=0;j<s->art[actor].count;j++) if (!strcmp(s->art[actor].clips[j].name,name)) return &s->art[actor].clips[j].clip; return NULL; }
static void select_actor(lv_event_t *event)
{
    unsigned i=(unsigned)(uintptr_t)lv_event_get_user_data(event); lw_duo_touch(&s->duo,i);
    lw_os_notify(i ? "千千：今天也想和你待在一起。" : "他：今天也一起待着吧。");
}
static void actors(void)
{
    if (!s->art) return;
    for (unsigned i=0;i<2;i++) {
        s->shadows[i]=lw_os_box(s->content,0,0,76,12,0x67505a,LV_RADIUS_CIRCLE,32);
        s->sprites[i]=lw_sprite_create(s->content,0,0,288);
        if (!s->sprites[i]) continue;
        lw_sprite_set_pixel_mode(s->sprites[i]); lw_sprite_set_external_clock(s->sprites[i],true);
        s->clips[i]=art_clip(i,"idle"); if (s->clips[i]) lw_sprite_play(s->sprites[i],s->clips[i]);
        lv_obj_t *hit=lw_os_box(s->content,(int)s->duo.actors[i].x-62,(int)s->duo.actors[i].y-238,124,242,0,0,0);
        lv_obj_add_flag(hit,LV_OBJ_FLAG_CLICKABLE); lv_obj_add_event_cb(hit,select_actor,LV_EVENT_CLICKED,(void *)(uintptr_t)i);
        /* The sprite's own position is updated below; the hit box follows it in tick. */
        lv_obj_set_user_data(lw_sprite_object(s->sprites[i]),hit);
        lw_os_motion_stagger(lw_sprite_object(s->sprites[i]),i*2);
    }
}
/* paint=false still advances the duo state machine but touches no widget.
 *
 * The boot overlay is an opaque 1024x600 box over the desktop, so while it is up
 * the two 288-scale sprite transforms and their shadows were being blended on
 * every intro frame for nothing: on the board the overlay only managed 5 frames
 * in 2047 ms, and each of those frames also paid for two invisible sprite
 * redraws. Skipping only the widget writes keeps the simulation identical, so
 * the actors are exactly where they would have been when the overlay is
 * deleted - skipping lw_duo_tick() as well changed 35 of 156 reference
 * screenshots, which is how this distinction was caught. */
static void update_actors_paint(uint32_t dt, bool paint)
{
    if (!s->art || !s->sprites[0] || !s->sprites[1]) return;
#ifdef CONFIG_LW_DIAG_STATIC_UI
    /* Diagnostic build C: no actor motion, no sprite seek, no per-frame image
     * buffer swap. The desktop stays a still frame so a comparison run can
     * attribute the flicker to the render/refresh path instead of the content. */
    (void)dt;
    return;
#else
    if (!s->system->locked) lw_duo_tick(&s->duo,dt);
    static const char *const dirs[]={"down","down_left","left","up_left","up","up_right","right","down_right"};
    for (unsigned i=0;i<2;i++) {
        lw_actor_t *a=&s->duo.actors[i]; char clipname[40];
        if (a->motion==LW_ACTOR_WALK) snprintf(clipname,sizeof(clipname),"walk_%s",dirs[a->facing]);
        else { static const char *const names[]={"idle","walk","touch","wave","sit","letter","window","celebrate","sleep_idle"}; snprintf(clipname,sizeof(clipname),"%s",names[a->motion<=LW_ACTOR_SLEEP ? a->motion : LW_ACTOR_IDLE]); }
        unsigned blink_period=lw_os_motion_get()==LW_MOTION_REDUCED ? 8000 : 5000;
        bool blink=a->motion==LW_ACTOR_IDLE && lw_os_motion_get()!=LW_MOTION_OFF && a->animation_ms%blink_period>=blink_period-500 && art_clip(i,"blink");
        if (blink) snprintf(clipname,sizeof(clipname),"blink");
        const lw_clip_t *clip=art_clip(i,clipname); if (!clip) clip=art_clip(i,"idle");
        if (!paint) continue;
        if (clip && clip!=s->clips[i] && lw_sprite_play(s->sprites[i],clip)) s->clips[i]=clip;
        if (clip) { uint32_t time=s->duo.phase==LW_DUO_ACT ? s->duo.interaction_ms : a->animation_ms; if (blink) time=a->animation_ms%blink_period-(blink_period-500); else if (lw_os_motion_get()==LW_MOTION_OFF && a->motion==LW_ACTOR_IDLE) time=0; else if (lw_os_motion_get()==LW_MOTION_REDUCED && a->motion==LW_ACTOR_IDLE) time/=2; lw_sprite_seek(s->sprites[i],time); }
        int x=(int)lroundf(a->x),y=(int)lroundf(a->y); lw_sprite_set_anchor(s->sprites[i],x,y);
        bool lying=a->motion==LW_ACTOR_SLEEP; int shadow_width=lying ? 180 : 76;
        lv_obj_set_pos(s->shadows[i],x-shadow_width/2,y-5); lv_obj_set_width(s->shadows[i],shadow_width);
        lv_obj_t *hit=lv_obj_get_user_data(lw_sprite_object(s->sprites[i]));
        if (hit) { lv_obj_set_pos(hit,x-(lying ? 126 : 62),y-(lying ? 112 : 238)); lv_obj_set_size(hit,lying ? 252 : 124,lying ? 112 : 242); }
    }
    unsigned near=s->duo.actors[0].y>s->duo.actors[1].y ? 0 : 1;
    if (!paint) return;
    /* Stacking only matters where the two characters overlap. A real reorder
     * invalidates their parent, which on this page is the whole wallpaper, so
     * swapping them while they stand apart costs a full 1024x600 repaint to fix
     * an ordering that cannot be seen. */
    lv_area_t fa, ba;
    bool overlap=false;
    if (lw_sprite_object(s->sprites[0]) && lw_sprite_object(s->sprites[1])) {
        lv_obj_get_coords(lw_sprite_object(s->sprites[0]),&fa);
        lv_obj_get_coords(lw_sprite_object(s->sprites[1]),&ba);
        overlap = fa.x1 <= ba.x2 && ba.x1 <= fa.x2 && fa.y1 <= ba.y2 && ba.y1 <= fa.y2;
    }
    if (overlap && s->front_actor!=near) { lv_obj_move_to_index(lw_sprite_object(s->sprites[1-near]),-1); lv_obj_move_to_index(lw_sprite_object(s->sprites[near]),-1); s->front_actor=near; }
    if (s->foreground) lv_obj_move_foreground(s->foreground);
#endif /* CONFIG_LW_DIAG_STATIC_UI */
}
static void update_actors(uint32_t dt) { update_actors_paint(dt, true); }
/* One small chip: icon on the left, word on the right, no border box around
 * the whole row.  Built by hand instead of through button() because that
 * helper centres its label across the full width, which leaves no room for an
 * icon. */
static lv_obj_t *entry_chip(lv_obj_t *parent,int x,int y,int w,int h,const char *name,
                            lw_os_icon_t icon,lw_os_control_t id)
{
    const lw_os_palette_t *c=palette();
    lv_obj_t *o=lw_os_box(parent,x,y,w,h,0xf0dec5,20,168);
    lv_obj_set_style_border_width(o,1,0);lv_obj_set_style_border_color(o,lv_color_hex(0xc3a28c),0);lv_obj_set_style_border_opa(o,80,0);
    lv_obj_add_flag(o,LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_opa(o,220,LV_STATE_PRESSED);
    lw_os_icon(o,icon,12,y<0 ? 0 : 20,24,c->deep);
    lw_os_label(o,name,&lw_font_18,44,21,w-52,c->text);
    lw_os_motion_touch(o);
    lv_obj_add_event_cb(o,event_action,LV_EVENT_CLICKED,(void *)(intptr_t)id);
    register_control(o,id);
    return o;
}
/* The journal and adventure are destinations alongside the everyday apps. */
static void desktop_entries(void)
{
    static const lw_os_control_t ids[]={OC_MEMORIES,OC_PET,OC_MUSIC,OC_GAMES};
    static const char *const names[]={"回忆","陪伴","音乐","一起玩"};
    static const lw_os_icon_t icons[]={OS_I_ALBUM,OS_I_HEART,OS_I_MUSIC,OS_I_GAME};
    const int y=486, h=64;
    for (unsigned i=0;i<4;i++) entry_chip(s->content,32+(int)i*121,y,116,h,names[i],icons[i],ids[i]);

    lv_obj_t *journal=button(s->content,"",518,y,198,h,OC_ALMANAC,false);
    lv_obj_set_style_radius(journal,18,0);
    lv_obj_set_style_bg_color(journal,lv_color_hex(0x385e59),0);
    lv_obj_set_style_bg_opa(journal,242,0);
    lw_os_icon(journal,OS_I_LEAF,150,20,26,0xf0e6c9);
    lw_os_label(journal,"微光手札",&lw_font_22,16,8,135,0xfff9ed);
    s->journal_status=lw_os_label(journal,"今日散步",&lw_font_18,18,36,132,0xede6d4);

    lv_obj_t *hero=lw_os_box(s->content,728,y,264,h,0xb87686,20,220);
    lv_obj_set_style_border_width(hero,1,0);lv_obj_set_style_border_color(hero,lv_color_hex(0xd9a0ad),0);lv_obj_set_style_border_opa(hero,140,0);
    lv_obj_add_flag(hero,LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_opa(hero,255,LV_STATE_PRESSED);
    lw_os_icon(hero,OS_I_PLAY,212,20,24,0xfff4f6);
    lw_os_label(hero,"小冒险",&lw_font_22,20,8,186,0xfff7f8);
    lw_os_label(hero,"和倩倩一起出门",&lw_font_18,22,36,186,0xf7dbe1);
    lw_os_motion_touch(hero);
    lv_obj_add_event_cb(hero,event_action,LV_EVENT_CLICKED,(void *)(intptr_t)OC_RPG);
    register_control(hero,OC_RPG);
}
static void build_desktop(bool world)
{
    const lw_os_palette_t *c=palette();
    bool illustrated=lw_visual_assets_available();
    if (illustrated) {
        if (s->system->prefs.widgets) {
        int days=lw_days_between(lw_app_state()->anniversary,lw_today())+1;
        lv_obj_t *card=button(s->content,"",398,72,240,72,OC_ANNIVERSARY,false);lv_obj_set_style_bg_color(card,lv_color_hex(0xffefd0),0);lv_obj_set_style_bg_opa(card,220,0);
        lw_os_box(card,106,-4,28,10,0xc9a991,2,180);lw_os_label(card,"一起走过",&lw_font_18,18,10,100,0x896457);
        char days_text[40];snprintf(days_text,sizeof(days_text),"%d 天",days<1 ? 1 : days);lw_os_label(card,days_text,&lw_font_28,105,26,128,0x865a63);
        lw_skin_button(card,SK_CC_TILE,SK_CC_SELECTED,SK_CC_PRESSED);
        lv_obj_t *letter=button(s->content,"",890,70,84,66,OC_ENVELOPE,false);lv_obj_set_style_bg_opa(letter,160,0);lw_os_icon(letter,OS_I_MAIL,28,5,28,0x97666c);lw_os_label(letter,"读信",&lw_font_18,24,36,54,0x75595c);lw_skin_button(letter,SK_CC_TILE,SK_CC_SELECTED,SK_CC_PRESSED);
        }
        if (world) { button(s->content,"见面打招呼",28,412,196,52,OC_GREET,true); button(s->content,"一起读封信",28,346,196,52,OC_LETTER,false); button(s->content,"一起休息",28,280,196,52,OC_REST,false); button(s->content,"照顾宠物",760,412,212,52,OC_PET,false); button(s->content,"小冒险",760,346,212,52,OC_RPG,true); }
        lv_obj_t *furniture=button(s->content,"",22,128,230,136,OC_WINDOW,false); lv_obj_set_style_bg_opa(furniture,0,0); lv_obj_set_style_bg_opa(furniture,25,LV_STATE_PRESSED);
        furniture=button(s->content,"",20,281,260,166,OC_SOFA,false); lv_obj_set_style_bg_opa(furniture,0,0); lv_obj_set_style_bg_opa(furniture,25,LV_STATE_PRESSED); if (world) lv_obj_remove_flag(furniture,LV_OBJ_FLAG_CLICKABLE);
        furniture=button(s->content,"",700,80,90,100,OC_ROOM_PHOTO,false); lv_obj_set_style_bg_opa(furniture,0,0); lv_obj_set_style_bg_opa(furniture,25,LV_STATE_PRESSED);
        actors();
        if (!s->art) { lv_obj_t *empty=surface(s->content,360,400,340,72,16); lw_os_label(empty,"角色资源未安装 · 场景与应用可用",&lw_font_18,16,12,308,c->text); }
        if (!world) desktop_entries();
        lv_obj_add_flag(s->content,LV_OBJ_FLAG_CLICKABLE); lv_obj_add_event_cb(s->content,gesture,LV_EVENT_LONG_PRESSED,NULL); return;
    }
    lw_os_label(s->content,world ? "两个人的日常。" : "我们的小世界",&lw_font_28,48,world ? 76 : 86,280,c->text);
    lw_os_label(s->content,world ? "像素生活 · 原生 1×" : "把平凡，慢慢过成喜欢的日子。",&lw_font_18,48,world ? 122 : 137,272,c->muted);
    int days=lw_days_between(lw_app_state()->anniversary,lw_today())+1; char number[32]; snprintf(number,sizeof(number),"%d",days<1 ? 1 : days);
    if (!world && s->system->prefs.widgets) {
        lv_obj_t *anniversary=button(s->content,"",44,216,264,118,OC_ANNIVERSARY,false); lv_obj_set_style_bg_opa(anniversary,125,0);
        lw_os_label(anniversary,"在一起的",&lw_font_18,18,12,220,c->muted);
        lw_os_label(anniversary,number,&lw_font_44,18,42,180,c->deep); lw_os_label(anniversary,"天",&lw_font_22,204,65,40,c->muted);
        lw_os_label(s->content,"点开纪念卡片，慢慢收藏。",&lw_font_18,48,340,280,c->muted);
        lv_obj_t *letter=button(s->content,"",44,382,264,72,OC_ENVELOPE,false); lv_obj_set_style_bg_opa(letter,160,0); lv_obj_set_style_radius(letter,22,0);
        lw_os_icon(letter,OS_I_MAIL,16,16,40,c->accent); lw_os_label(letter,"今日的小信封",&lw_font_18,70,14,180,c->text); lw_os_label(letter,"留一点惊喜给今天",&lw_font_18,70,42,180,c->muted);
    }
    if (world) {
        button(s->content,"见面打招呼",48,200,232,50,OC_GREET,true); button(s->content,"一起读封信",48,266,232,50,OC_LETTER,false); button(s->content,"一起休息",48,332,232,50,OC_REST,false);
        button(s->content,"照顾宠物",48,398,110,50,OC_PET,false); button(s->content,"小冒险",172,398,108,50,OC_RPG,true);
    }
    lw_os_label(s->content,s->art ? "场景资源未安装 · 应用可用" : "角色资源未安装 · 场景与应用可用",&lw_font_18,565,424,420,c->muted);
    /* Furniture targets are created first so character hit areas stay above them. */
    lv_obj_t *furniture=button(s->content,"",518,106,224,184,OC_WINDOW,false); lv_obj_set_style_bg_opa(furniture,0,0); lv_obj_set_style_bg_opa(furniture,25,LV_STATE_PRESSED);
    furniture=button(s->content,"",378,276,174,96,OC_SOFA,false); lv_obj_set_style_bg_opa(furniture,0,0); lv_obj_set_style_bg_opa(furniture,25,LV_STATE_PRESSED);
    furniture=button(s->content,"",824,112,76,76,OC_ROOM_PHOTO,false); lv_obj_set_style_bg_opa(furniture,0,0); lv_obj_set_style_bg_opa(furniture,25,LV_STATE_PRESSED);
    actors();
    s->foreground=lw_os_foreground(s->content,s->system->prefs.wallpaper);
    if (!world) desktop_entries();
    lv_obj_add_flag(s->content,LV_OBJ_FLAG_CLICKABLE); lv_obj_add_event_cb(s->content,gesture,LV_EVENT_LONG_PRESSED,NULL);
}
static void build_settings(void)
{
    const lw_os_palette_t *c=palette(); lw_os_label(s->content,"设置",&lw_font_28,48,70,250,c->text);
    lw_os_label(s->content,"让小世界更像你。",&lw_font_18,48,112,250,c->muted);
    lw_os_box(s->content,28,145,276,332,c->soft,18,190);
    static const lw_os_control_t controls[]={OC_NETWORK,OC_DISPLAY,OC_SOUND,OC_PERSONAL,OC_TIME,OC_STORAGE,OC_ABOUT};
    static const lw_os_icon_t icons[]={OS_I_WIFI,OS_I_SUN,OS_I_VOLUME,OS_I_LEAF,OS_I_MOON,OS_I_ALBUM,OS_I_HEART};
    for (unsigned i=0;i<7;i++) {
        lv_obj_t *row=button(s->content,"",36,153+(int)i*46,260,44,controls[i],false); lv_obj_set_style_bg_opa(row,i==s->section ? 255 : 0,0);
        lw_os_icon(row,icons[i],14,7,28,i==s->section ? c->deep : c->muted); lw_os_label(row,section_names[i],&lw_font_18,56,9,184,c->text);
    }
    lv_obj_t *panel=surface(s->content,328,80,648,392,26);
    lw_polish_paper(panel,false);
    if (s->section<7) { lv_obj_t *stamp=lw_os_box(panel,464,15,154,72,0,0,0);lw_visual_scene_image(stamp,s->system->prefs.theme,154,72,true); }
    lw_os_label(panel,s->section<7 ? section_names[s->section] : s->section==8 ? "动态与反馈" : "开发者选项",&lw_font_22,28,24,520,c->text);
    if (s->section>=7) icon_button(panel,OS_I_BACK,560,16,48,OC_SETTINGS_BACK);
    if (s->section==0) {
        lw_os_label(panel,"连接，也保留离线的自在。",&lw_font_18,28,70,570,c->muted);
        lw_os_label(panel,"Wi-Fi",&lw_font_22,28,128,300,c->text);
        register_control(lw_os_label(panel,wifi_text(),&lw_font_18,28,167,570,c->muted),OC_WIFI_STATUS);
        button(panel,"选择网络",28,232,260,52,OC_WIFI,true); button(panel,s->system->wifi_enabled ? "关闭 Wi-Fi" : "开启 Wi-Fi",310,232,298,52,OC_WIFI_TOGGLE,false);
        lw_os_label(panel,service_text(capabilities.wifi),&lw_font_18,28,324,570,c->muted);
    } else if (s->section==1 || s->section==2) {
        bool display=s->section==1; lw_os_label(panel,display ? "屏幕亮度" : "系统与音乐音量",&lw_font_18,28,96,450,c->muted);
        slider(panel,40,166,450,14,display ? OC_BRIGHTNESS : OC_VOLUME);
        register_control(lw_os_label(panel,"",&lw_font_28,515,143,98,c->text),display ? OC_BRIGHT_VALUE : OC_VOLUME_VALUE);
        button(panel,display ? "壁纸与主题" : s->system->prefs.muted ? "取消静音" : "静音",28,234,286,54,display ? OC_THEMES : OC_MUTE,true);
        button(panel,display ? "查看锁屏" : "勿扰模式",334,234,274,54,display ? OC_LOCK : OC_DND,false);
        lw_os_label(panel,display ? service_text(capabilities.brightness) : service_text(capabilities.volume),&lw_font_18,28,328,580,c->muted);
    } else if (s->section==3) {
        lw_os_label(panel,"喜欢的颜色，让每天都不一样。",&lw_font_18,28,86,570,c->muted);
        button(panel,"壁纸与主题",28,146,580,58,OC_THEMES,true); button(panel,s->system->prefs.widgets ? "桌面小组件：已显示" : "桌面小组件：已隐藏",28,222,580,58,OC_WIDGETS,false);
        button(panel,"动态与反馈",28,298,580,52,OC_MOTION,false);
    } else if (s->section==4) {
        lw_os_label(panel,"跟着窗外，慢慢过一天。",&lw_font_22,28,94,580,c->text);
        lw_os_label(panel,"桌面与手札共用日期和时间。",&lw_font_18,28,140,580,c->muted);
        static const char *const times[]={"恢复实时","清晨","白天","黄昏","夜晚","深夜"};
        for(unsigned i=0;i<6;i++)button(panel,times[i],28+(int)(i%3)*194,200+(int)(i/3)*64,180,48,(lw_os_control_t)(OC_TIME_AUTO+i),i==0);
        if (lw_clock_settings_available())
            button(panel,"手动设置日期与时间",28,330,280,48,OC_TIME_MANUAL,false);
        else
            lw_os_label(panel,"场景氛围预览仅本次生效。",&lw_font_18,28,338,580,c->muted);
    } else if (s->section==5) {
        lw_os_icon(panel,OS_I_ALBUM,28,100,58,c->accent);
        lw_os_label(panel,capabilities.storage==LW_SERVICE_READY ? "资源服务已就绪" : "存储卡尚未挂载",&lw_font_22,108,111,480,c->text);
        lw_os_label(panel,"本轮不扫描私人照片目录。\n真实存储挂载继续由设备后端提供。\n场景按需读取 RGB565，角色使用受限逐帧缓存。",&lw_font_18,28,208,580,c->muted);
    } else if (s->section==8) {
        lw_os_label(panel,"让动作慢一点，也可以安静一点。",&lw_font_18,28,82,580,c->muted);
        static const char *const names[]={"完整动效","减少动态","关闭动效"};
        for (unsigned i=0;i<3;i++) {
            lv_obj_t *o=button(panel,names[i],28,132+(int)i*62,580,50,(lw_os_control_t)(OC_MOTION_FULL+i),lw_os_motion_get()==(lw_motion_mode_t)i);
            if (lw_os_motion_get()==(lw_motion_mode_t)i) lw_os_icon(o,OS_I_CHECK,528,10,28,0xffffff);
        }
        lw_os_label(panel,"关闭动效会保存；减少动态仅本次生效。",&lw_font_18,28,337,580,c->muted);
    } else {
        lw_os_label(panel,s->section==6 ? LW_RELEASE_NAME : "开发验证",&lw_font_28,28,100,580,c->text);
        lw_os_label(panel,s->section==6 ? "7 英寸 · 1024 × 600\nESP32-P4 / LVGL 9.5\n微光手札 · 本地收藏" : "所有网络与音量为 Windows Mock。\n真实硬件能力由服务适配层独立报告。\n设备诊断由后端提供。",&lw_font_18,28,165,580,c->muted);
        if (s->section==6) button(panel,"开发者选项",28,300,280,50,OC_DEVELOPER,false);
    }
}
static void build_themes(void)
{
    const lw_os_palette_t *c=palette(); lw_os_label(s->content,"让小世界，换一种心情。",&lw_font_28,48,72,800,c->text);
    lw_os_label(s->content,"调整便签与图标的配色；房间光线继续跟随现实时间。",&lw_font_18,48,116,860,c->muted);
    static const char *const desc[]={"樱花奶油 · 柔和晨光","月光微紫 · 温暖星夜","草莓夕照 · 温柔晚霞"};
    for (unsigned i=0;i<3;i++) {
        const lw_os_palette_t *t=lw_os_palette(i); lv_obj_t *tile=button(s->content,"",48+(int)i*312,169,296,248,(lw_os_control_t)(OC_THEME0+i),false);
        lv_obj_set_style_bg_color(tile,lv_color_hex(t->surface),0); lv_obj_set_style_clip_corner(tile,true,0);
        lw_os_wallpaper(tile,i,0,0,296,166); lw_os_label(tile,t->name,&lw_font_22,18,178,260,t->text); lw_os_label(tile,desc[i],&lw_font_18,18,212,260,t->muted);
        lv_obj_set_style_border_width(tile,i==s->preview_theme ? 3 : 1,0); lv_obj_set_style_border_color(tile,lv_color_hex(i==s->preview_theme ? c->accent : c->line),0);
        if (i==s->preview_theme) { lv_obj_t *check=lw_os_box(tile,246,12,34,34,c->accent,17,255); lw_os_icon(check,OS_I_CHECK,4,4,26,0xffffff); }
    }
    lw_os_label(s->content,"即时预览 · 确认后保存",&lw_font_18,48,444,430,c->muted);
    button(s->content,"取消",618,433,140,50,OC_CANCEL,false); button(s->content,"使用这个主题",776,433,200,50,OC_APPLY,true);
}
static void build_legacy(void)
{
    static const char *const ids[]={"album","memories","music","arcade"};
    const lw_app_t *app=lw_app_find(s->page==OS_PET ? "pet" : ids[s->page-OS_ALBUM]);
    s->mount=lw_os_box(s->content,0,52,1024,s->page==OS_PET ? 548 : 440,palette()->bg,0,255);
    if (app) { s->legacy=app; app->create(s->mount,app); }
}
/* Building a screen invalidates on every widget setter, and lv_obj_invalidate()
 * walks the whole object tree five times per call (once for each layer, looking
 * for blurred widgets). A page or overlay is a few hundred objects and a couple
 * of thousand setters, so the walk dominates: the control centre's four setters
 * per nine-slice piece measured 109 + 95 + 61 ms, all of it invalidate walks.
 * Freezing invalidation for the duration of the build and redrawing the screen
 * once at the end is the same picture for a fraction of the work. */
static lv_display_t *s_frozen;
static void freeze_begin(void)
{
    if (s_frozen) return;
    lv_display_t *disp=lv_display_get_default();
    if (!disp || !lv_display_is_invalidation_enabled(disp)) return;
    lv_display_enable_invalidation(disp,false); s_frozen=disp;
}
static void freeze_end(void)
{
    if (!s_frozen) return;
    lv_display_t *disp=s_frozen; s_frozen=NULL;
    lv_display_enable_invalidation(disp,true);
    lv_obj_t *active=lv_display_get_screen_active(disp);
    if (active) lv_obj_invalidate(active);
}
static void render(void)
{
    /* Section marks for lw_os_frame_stats(). Keep them cheap: four lv_tick_get()
     * calls per rebuild is nothing next to the work being measured. */
    const uint32_t render_started=lv_tick_get();
    uint32_t render_mark=render_started;
    freeze_begin();
    if (s->legacy && s->legacy->destroy) s->legacy->destroy();
    s->legacy=NULL; s->mount=NULL; s->rpg=NULL; s->journal_status=NULL; s->foreground=NULL; s->closing=NULL; s->pull_active=s->pull_moved=false;
    s->sprites[0]=s->sprites[1]=NULL; s->clips[0]=s->clips[1]=NULL; s->toast=NULL; s->front_actor=2; s->control_panel=NULL;s->dock=s->dock_handle=s->light=NULL; s->lock_sprites[0]=s->lock_sprites[1]=NULL; s->lock_couple=NULL; s->lock_photo_area=s->lock_photo_caption=s->lock_hint=s->lock_photo_img=NULL; s->story_couple=NULL;
    /* s->boot and its sprites are children of the top layer, not of s->root:
     * lv_obj_clean(s->root) cannot touch them, and on the first build the
     * splash is already on the panel while this runs. Clearing the pointers
     * here used to be how the old root-parented overlay was forgotten. */
    lw_almanac_view_detach(&s->almanac);
    lv_obj_clean(s->root); memset(s->base_controls,0,sizeof(s->base_controls)); memset(s->over_controls,0,sizeof(s->over_controls)); s->over=NULL; s->overlay=OS_OVER_NONE;
    unsigned wallpaper=s->page==OS_THEMES ? s->preview_wallpaper : s->system->prefs.wallpaper;
    s->phase=lw_ambience_phase();if(s->page==OS_DESKTOP || s->page==OS_WORLD || s->page==OS_PET)wallpaper=lw_ambience_wallpaper();
    const lw_os_palette_t *c=palette();
    lw_palette_t app_palette={c->bg,c->lower,c->surface,c->soft,c->text,c->muted,c->line,c->accent,c->deep,c->accent,c->deep,0x8fab9a,0xcfa873,c->line,0xffffff};
    lw_theme_session_palette(&app_palette);
    if (s->page==OS_ALMANAC) {
        lw_os_box(s->root,0,0,1024,600,0xf7f0e2,0,LV_OPA_COVER);
    } else {
        lv_obj_t *wall=lw_os_wallpaper(s->root,wallpaper,0,0,1024,600);
        if (s->painted && s->painted_wallpaper!=wallpaper) lw_os_wallpaper_change(wall,s->painted_wallpaper);
        s->painted=true; s->painted_wallpaper=wallpaper;
        s->light=lw_ambience_layer(s->root,0,0);
    }
    s->content=lw_os_box(s->root,0,0,1024,600,0,0,0);
    { uint32_t now=lv_tick_get(); s_frames.wall_ms=now-render_mark; render_mark=now; }
    if (s->page==OS_DESKTOP || s->page==OS_WORLD) build_desktop(s->page==OS_WORLD);
    else if (s->page==OS_ALMANAC) lw_almanac_view_open(&s->almanac,s->content,s->phase);
    else {
        lw_os_box(s->content,0,48,1024,446,palette()->bg,0,252);
        if (s->page==OS_SETTINGS) build_settings(); else if (s->page==OS_THEMES) build_themes();
        else if (s->page==OS_RPG) { s->rpg=lw_rpg_view_create(s->content,&rpg_storage,s->system->prefs.theme,s->art); if (!s->rpg) lw_os_notify("冒险房间暂不可用"); }
        else build_legacy();
    }
    { uint32_t now=lv_tick_get(); s_frames.page_ms=now-render_mark; render_mark=now; }
    build_status(); { uint32_t now=lv_tick_get(); s_frames.status_ms=now-render_mark; render_mark=now; }
    build_dock(); if (s->page!=OS_DESKTOP){lv_obj_t *back=icon_button(s->root,OS_I_BACK,840,2,44,OC_HOME);lv_obj_set_style_bg_opa(back,0,0);lv_obj_set_style_border_width(back,0,0);}
    { uint32_t now=lv_tick_get(); s_frames.dock_ms=now-render_mark; render_mark=now; }
    s->refresh_widgets=true;
    refresh(); update_actors(0); lw_os_motion(s->content,s->page==OS_THEMES ? LW_MOVE_THEME : s->reverse_page ? LW_MOVE_RETURN : LW_MOVE_PAGE); s->reverse_page=false;
    freeze_end();
    { uint32_t now=lv_tick_get(); s_frames.tail_ms=now-render_mark; s_frames.last_total_ms=now-render_started; s_frames.renders++; }
}
static void build_control(void)
{
    const lw_os_palette_t *c=palette(); lv_obj_t *p=surface(s->over,484,56,500,486,32);
    if(lw_skin_panel(p,SK_CC_PANEL,500,486,16)){lv_obj_set_style_bg_opa(p,0,0);lv_obj_set_style_border_width(p,0,0);lv_obj_set_style_shadow_width(p,0,0);}
    s->control_panel=p; lv_obj_t *handle=lw_os_box(p,174,5,152,4,c->line,2,255); (void)handle;
    lv_obj_t *drag_header=lw_os_box(p,0,0,420,76,0,0,0); bind_pull(drag_header);
    lw_os_label(p,"控制中心",&lw_font_28,24,14,360,c->text); icon_button(p,OS_I_CLOSE,430,14,46,OC_CLOSE);
    lw_os_label(p,s->system->backend.simulated ? "Windows 模拟 · 状态与设置同步" : "设备服务 · 按可用能力显示",&lw_font_18,24,53,450,c->muted);
    lv_obj_t *wifi=button(p,"",24,78,286,92,OC_WIFI,false); lw_os_icon(wifi,OS_I_WIFI,17,23,44,c->accent);
    lw_os_label(wifi,"Wi-Fi",&lw_font_22,78,14,190,c->text); register_control(lw_os_label(wifi,wifi_text(),&lw_font_18,78,50,194,c->muted),OC_WIFI_STATUS);
    lv_obj_t *moon=icon_button(p,OS_I_MOON,326,78,66,OC_DND); lv_obj_set_size(moon,66,92); lw_os_label(moon,s->system->prefs.dnd ? "已开启" : "勿扰",&lw_font_18,7,55,60,c->muted);
    if (s->system->prefs.dnd) lv_obj_set_style_bg_color(moon,lv_color_hex(c->line),0);
    lv_obj_t *lock=icon_button(p,OS_I_LOCK,408,78,66,OC_LOCK); lv_obj_set_size(lock,66,92); lw_os_label(lock,"锁屏",&lw_font_18,13,55,54,c->muted);
    for (unsigned i=0;i<2;i++) {
        lv_obj_t *tile=lw_os_box(p,24+(int)i*124,188,108,196,c->soft,24,255);
        if(lw_skin_panel(tile,SK_CC_PANEL,108,196,10))lv_obj_set_style_bg_opa(tile,0,0);
        lw_os_icon(tile,i ? OS_I_VOLUME : OS_I_SUN,42,12,24,c->deep);
        lv_obj_t *sl=slider(tile,44,58,20,100,i ? OC_VOLUME : OC_BRIGHTNESS);lw_skin_slider(sl);
        register_control(lw_os_label(tile,"",&lw_font_18,0,169,108,c->text),i ? OC_VOLUME_VALUE : OC_BRIGHT_VALUE);
        lv_obj_set_style_text_align(lv_obj_get_child(tile,-1),LV_TEXT_ALIGN_CENTER,0);
    }
    lv_obj_t *music=button(p,"",272,188,202,112,OC_MUSIC,false);
    lw_os_icon(music,OS_I_MUSIC,16,18,32,c->deep); lw_os_label(music,"音乐盒",&lw_font_18,58,22,126,c->text);
    lw_os_label(music,capabilities.audio==LW_SERVICE_READY ? "打开播放页面" : "声音尚未接入",&lw_font_18,32,66,158,c->muted);
    button(p,s->system->prefs.muted ? "取消静音" : "静音",272,316,94,68,OC_MUTE,false);
    button(p,"换个主题",380,316,94,68,OC_THEMES,false);
    button(p,"打开设置",24,404,286,58,OC_SETTINGS,true); button(p,"回桌面",326,404,148,58,OC_HOME,false);
    static const lw_os_control_t skinned[]={OC_WIFI,OC_DND,OC_LOCK,OC_MUSIC,OC_MUTE,OC_THEMES,OC_SETTINGS,OC_HOME};
    for(unsigned i=0;i<8;i++){lv_obj_t *o=s->over_controls[skinned[i]];if(o)lw_skin_button(o,SK_CC_TILE,SK_CC_SELECTED,SK_CC_PRESSED);}
    lw_skin_select(moon,s->system->prefs.dnd);lw_skin_select(s->over_controls[OC_MUTE],s->system->prefs.muted);
    /* A4 (CLOUD_AUDIT, FINAL §20.2/§20.3 route 1): the panel slides in as one
     * batch; children appear with it, without individual stagger animations.
     * Board measurement (measured-by-user, FINAL §20.2) traced the slow
     * control-centre frames to the burst of ~17 entrance animations each
     * invalidating its own area, not to any single draw. Dropping the
     * per-child stagger keeps the panel slide and dim unchanged. static. */
    if (!s->pull_active) { lw_os_motion_slide(p,-542,0,320,0,true); lw_os_motion_dim(s->over,0,105,280); }
}
static void pull_touch(lv_event_t *e)
{
    if (!s || s->system->locked || s->boot) return;
    lv_indev_t *input=lv_indev_active(); if (!input) return; lv_point_t point; lv_indev_get_point(input,&point);
    lv_event_code_t code=lv_event_get_code(e);
    if (code==LV_EVENT_PRESSED) {
        if (s->overlay!=OS_OVER_NONE && s->overlay!=OS_OVER_CONTROL) return;
        s->pull_active=true; s->pull_opening=s->overlay==OS_OVER_NONE; s->pull_start=s->pull_last_y=point.y; s->pull_last_tick=lv_tick_get(); s->pull_velocity=0; s->pull_distance=0; s->pull_moved=false;
    } else if (code==LV_EVENT_PRESSING && s->pull_active) {
        uint32_t now=lv_tick_get(),elapsed=now-s->pull_last_tick;
        if (elapsed && point.y!=s->pull_last_y) s->pull_velocity=(point.y-s->pull_last_y)*1000/(int)elapsed;
        else if (elapsed>90) s->pull_velocity=0;
        if (point.y!=s->pull_last_y) {s->pull_last_y=point.y;s->pull_last_tick=now;}
        int distance=point.y-s->pull_start; if (abs(distance)<6 && !s->pull_moved) return; s->pull_moved=true; s->pull_distance=distance;
        if (s->pull_opening && s->overlay!=OS_OVER_CONTROL) show_overlay(OS_OVER_CONTROL);
        if (s->control_panel) { lw_os_motion_cancel(s->control_panel); int y=s->pull_opening ? distance-542 : distance; if (y>0) y=y/5; if (y < -542) y=-542; lv_obj_set_style_translate_y(s->control_panel,y,0); lv_obj_set_style_bg_opa(s->over,(lv_opa_t)(105*(542+y)/542),0); }
    } else if ((code==LV_EVENT_RELEASED || code==LV_EVENT_PRESS_LOST) && s->pull_active) {
        bool open=s->pull_opening ? (s->pull_distance>112 || (s->pull_distance>44 && s->pull_velocity>650)) : !(s->pull_distance<-72 || (s->pull_distance<-28 && s->pull_velocity<-650));
        if (s->pull_moved) s->suppress_control_until=lv_tick_get()+180;
        s->pull_active=false;
        if (s->pull_moved && s->control_panel) { if (open) { lw_os_motion_slide(s->control_panel,lv_obj_get_style_translate_y(s->control_panel,0),0,260,0,true); lw_os_motion_dim(s->over,lv_obj_get_style_bg_opa(s->over,0),105,260); } else dismiss_overlay(); }
    }
}
static void build_wifi(void)
{
    const lw_os_palette_t *c=palette(); lv_obj_t *p=surface(s->over,268,62,488,472,30);
    icon_button(p,OS_I_BACK,16,16,44,OC_BACK); lw_os_label(p,"Wi-Fi",&lw_font_28,76,23,300,c->text); icon_button(p,OS_I_CLOSE,426,16,44,OC_CLOSE);
    register_control(lw_os_label(p,wifi_text(),&lw_font_18,28,84,430,c->muted),OC_WIFI_STATUS);
    button(p,s->system->wifi_enabled ? "已开启" : "已关闭",330,77,130,44,OC_WIFI_TOGGLE,s->system->wifi_enabled);
    if (s->system->backend.simulated) lw_os_label(p,"模拟网络 · 不会连接你的真实路由器",&lw_font_18,28,137,430,c->muted);
    else if (s->system->wifi_enabled && s->system->network_count) { char count[48]; snprintf(count,sizeof(count),"附近的网络 · 共 %u 个",s->system->network_count); lw_os_label(p,count,&lw_font_18,28,137,430,c->muted); }
    else lw_os_label(p,"附近的网络",&lw_font_18,28,137,430,c->muted);
    for (unsigned i=0;s->system->wifi_enabled && i<s->system->network_count && i<3;i++) {
        lv_obj_t *row=button(p,"",20,178+(int)i*67,448,58,(lw_os_control_t)(OC_AP0+i),false); lv_obj_set_style_bg_opa(row,0,0);
        lw_os_icon(row,OS_I_WIFI,12,14,28,c->accent); lw_os_label(row,s->system->networks[i].ssid,&lw_font_22,56,7,284,c->text);
        bool connected=s->system->wifi==LW_WIFI_CONNECTED && !strcmp(s->system->ssid,s->system->networks[i].ssid);
        const char *strength=s->system->networks[i].rssi>=-55 ? "强" : s->system->networks[i].rssi>=-70 ? "中" : "弱";
        char signal[64]; snprintf(signal,sizeof(signal),"%s%d dBm · 信号%s%s",connected ? "已连接 · " : "",(int)s->system->networks[i].rssi,strength,s->system->networks[i].secured ? " · 加密" : " · 开放");
        lw_os_label(row,signal,&lw_font_18,56,34,290,c->muted);
        if (connected) lw_os_icon(row,OS_I_CHECK,393,14,30,c->deep);
        lw_os_box(row,56,57,376,1,c->line,0,255);
    }
    /* Empty and transient states get words, not a blank panel. These are
     * build-time labels: the panel is rebuilt on every wifi state change
     * (see the tick handler), so they track scanning/connecting/failed
     * without any per-second rewrite. */
    if (!s->system->wifi_enabled) lw_os_label(p,"Wi-Fi 已关闭，开启后会扫描附近网络。",&lw_font_18,28,216,430,c->muted);
    else if (s->system->network_count==0 && s->system->wifi==LW_WIFI_SCANNING) lw_os_label(p,"正在扫描附近网络…",&lw_font_18,28,216,430,c->muted);
    else if (s->system->network_count==0) lw_os_label(p,"还没有发现网络，点下方「重新扫描」试试。",&lw_font_18,28,216,430,c->muted);
    else if (s->system->wifi==LW_WIFI_CONNECTING) lw_os_label(p,"正在连接所选网络…",&lw_font_18,28,374,430,c->muted);
    else if (s->system->wifi==LW_WIFI_FAILED) lw_os_label(p,"上次连接失败，点一个网络可以重试。",&lw_font_18,28,374,430,c->muted);
    if (s->system->wifi==LW_WIFI_CONNECTED) { button(p,"断开",20,398,133,48,OC_DISCONNECT,false); button(p,"忘记网络",169,398,149,48,OC_FORGET,false); button(p,"刷新",334,398,134,48,OC_SCAN,false); }
    else button(p,s->system->wifi==LW_WIFI_SCANNING ? "正在扫描…" : "重新扫描",20,398,448,48,OC_SCAN,false);
}
static void keyboard_event(lv_event_t *event)
{ s->pending=lv_event_get_code(event)==LV_EVENT_READY ? OC_CONNECT : OC_BACK; }
static void build_password(void)
{
    const lw_os_palette_t *c=palette(); lv_obj_t *p=surface(s->over,202,26,620,548,30);
    icon_button(p,OS_I_BACK,16,14,44,OC_BACK); lw_os_label(p,s->system->networks[s->selected_ap].ssid,&lw_font_28,78,23,450,c->text);
    lw_os_label(p,"输入网络密码",&lw_font_18,28,82,550,c->muted);
    lv_obj_t *input=lv_textarea_create(p); lv_obj_set_pos(input,28,120); lv_obj_set_size(input,564,56); lv_textarea_set_one_line(input,true); lv_textarea_set_password_mode(input,true); lv_textarea_set_max_length(input,63);
    lv_textarea_set_placeholder_text(input,"至少 8 位密码"); lv_obj_set_style_text_font(input,&lw_font_22,0); lv_obj_set_style_radius(input,16,0); lv_obj_set_style_bg_color(input,lv_color_hex(c->surface),0); lv_obj_set_style_text_color(input,lv_color_hex(c->text),0); register_control(input,OC_PASSWORD);
    register_control(lw_os_label(p,s->system->wifi==LW_WIFI_FAILED ? "连接失败，请重新输入密码。" : s->system->backend.simulated ? "本轮为模拟连接，密码不会写入存档或日志。" : "密码只保存在内存中用于本次连接，不会写入存档或日志。",&lw_font_18,28,189,558,c->muted),OC_WIFI_STATUS);
    button(p,"连接",400,230,192,50,OC_CONNECT,true); button(p,"返回网络列表",28,230,242,50,OC_BACK,false);
    lv_obj_t *keyboard=lv_keyboard_create(p); lv_obj_set_align(keyboard,LV_ALIGN_TOP_LEFT); lv_obj_set_pos(keyboard,16,300); lv_obj_set_size(keyboard,588,232); lv_keyboard_set_textarea(keyboard,input);
    lv_obj_set_style_bg_color(keyboard,lv_color_hex(c->soft),0); lv_obj_set_style_text_font(keyboard,&lv_font_montserrat_20,LV_PART_ITEMS);
    lv_obj_set_style_bg_color(keyboard,lv_color_hex(c->surface),LV_PART_ITEMS); lv_obj_set_style_text_color(keyboard,lv_color_hex(c->text),LV_PART_ITEMS); lv_obj_set_style_radius(keyboard,8,LV_PART_ITEMS);
    lv_obj_add_event_cb(keyboard,keyboard_event,LV_EVENT_READY,NULL); lv_obj_add_event_cb(keyboard,keyboard_event,LV_EVENT_CANCEL,NULL); register_control(keyboard,OC_KEYBOARD);
}
/* Ambient photo carousel (standby home, 2026-11-09). Placeholder
 * material for now: the same six sample scenes the album demo uses -
 * host builds paint the real scene images - honestly labelled as
 * examples. When her photos land, this frame is where the album
 * source's pictures get swapped in; the frame, the 8 s cadence and
 * the caption plumbing stay as they are. */
static const char *const lock_photo_titles[]={"海边","生日","散步","旅行","厨房","夜晚"};
static const uint32_t lock_photo_colors[]={0xf2d9d9,0xe9d9bc,0xd5e2d7,0xdad4e8,0xf0e4c9,0xd7deeb};
#define LOCK_PHOTO_COUNT 6u
#define LOCK_PHOTO_MS 10000u
/* The card is the only bright thing on a dark screen, so swapping the picture
 * in one frame reads as a flash. The new picture fades in on top of the old one
 * and this callback drops the old one once it is fully covered; nothing is
 * deleted before the fade ends, so there is never a hole. */
static lv_obj_t *s_photo_keep;
static void photo_faded(lv_anim_t *anim)
{
    (void)anim;
    if (!s || !s->lock_photo_area) return;
    for (int i=(int)lv_obj_get_child_count(s->lock_photo_area)-1; i>=0; i--) {
        lv_obj_t *child=lv_obj_get_child(s->lock_photo_area,i);
        if (child && child!=s_photo_keep) lv_obj_delete(child);
    }
    s_photo_keep=NULL;
}
static void lock_photo_paint(void)
{
    if (!s->lock_photo_area) return;
    unsigned i=s->lock_photo_idx%LOCK_PHOTO_COUNT;
    /* The scene thumbnails are 1024x600 (aspect 1.71) and the frame is 248x196
     * (1.27), so a fitted image letterboxes by about 25 px top and bottom. The
     * matte has to be the card colour: with a black background those bars read
     * as a broken picture, which is exactly how the first board shot looked. */
    lv_obj_set_style_bg_color(s->lock_photo_area,lv_color_hex(0x120e22),0);
    lv_obj_set_style_bg_opa(s->lock_photo_area,LV_OPA_TRANSP,0);
    /* The carousel shows six photos over three scenes, so two of every three
     * ticks reuse the picture that is already there. Rebuilding the image for
     * those bought nothing and re-ran the pool lookup every 8 s. */
    static unsigned painted_scene = 99u;
    static const unsigned themes[]={0,2,1};
    unsigned scene = themes[i%3];
    bool reuse = (painted_scene == scene) && lv_obj_get_child_count(s->lock_photo_area) > 0u;
    if (!reuse) {
        painted_scene = scene;
        /* Take the picture straight from the pool call. Reading it back as "the
         * last child" was wrong: the image is moved to index 0 so the feathered
         * border draws over it, which leaves the last child being a band - and
         * the fade then deleted the photo it was supposed to keep. */
        lv_obj_t *fresh=lw_visual_scene_image(s->lock_photo_area,scene,470,412,false);
        if (fresh) {
            lv_obj_move_to_index(fresh,0);
        } else {
            fresh=lw_os_box(s->lock_photo_area,0,0,470,412,lock_photo_colors[i],0,255);
            lw_os_box(fresh,360,26,30,30,0xffefcb,LV_RADIUS_CIRCLE,255);
            lw_os_box(fresh,0,250,470,120,i==5 ? 0x8999b6 : 0x9db9b4,0,255);
            lw_os_icon(fresh,OS_I_HEART,210,80,36,0xffffff);
        }
        s->lock_photo_img=fresh;
        s_photo_keep=fresh;
        if (lw_os_motion_get()==LW_MOTION_OFF) {
            photo_faded(NULL);
        } else {
            /* Fading the picture itself is the expensive way to do this: an image
             * under an opacity animation either re-runs the 1024x600 -> 248x150
             * transform every frame or gets composited through a layer, and the
             * board answers with 50-107 ms frames - worse than the hard cut it is
             * meant to hide. A flat cover the colour of the card is a leaf, blends
             * in 248x150, and reads as the picture sinking into the paper and
             * coming back: one dip instead of a flash. */
            lv_obj_t *cover=lw_os_box(s->lock_photo_area,0,0,470,412,0x120e22,0,255);
            if (!cover) { photo_faded(NULL); }
            else {
                lv_anim_t anim;
                lv_anim_init(&anim); lv_anim_set_var(&anim,cover); lv_anim_set_exec_cb(&anim,fade);
                lv_anim_set_values(&anim,255,0); lv_anim_set_duration(&anim,460);
                lv_anim_set_path_cb(&anim,lv_anim_path_ease_in_out);
                lv_anim_set_completed_cb(&anim,photo_faded);
                lv_anim_start(&anim);
            }
        }
    }
    if (s->lock_photo_caption) lv_label_set_text_fmt(s->lock_photo_caption,"%s  %u/%u",lock_photo_titles[i],i+1,LOCK_PHOTO_COUNT);
}
static void lock_photo_build(void)
{
    const lw_os_palette_t *c=palette();
    /* Not a card any more. A print this size in a frame either sits on the wall
     * like a sticker or hides half the room, so the picture becomes a soft block
     * of memory on the left instead: the room still reads on the right, the
     * couple still sits on the sofa, and the photo is the thing the clock is laid
     * over. Its edges are feathered with translucent bands, because a hard edge
     * is what made every earlier version look pasted on. */
    const int px=0, py=52, pw=470, ph=412;
    s->lock_photo_area=lw_os_box(s->over,px,py,pw,ph,0x120e22,0,255);
    lv_obj_remove_flag(s->lock_photo_area,LV_OBJ_FLAG_CLICKABLE);
    /* Feathered border: two rings, each in four bands, so the picture fades into
     * the room instead of ending. All leaves - a band is one blend. */
    const uint32_t edge=0x120e22;
    for (int ring=0; ring<5; ring++) {
        const lv_opa_t band=(lv_opa_t)(150-32*ring);
        const int inset=ring*20;
        lw_os_box(s->lock_photo_area,inset,inset,pw-2*inset,20,edge,0,band);
        lw_os_box(s->lock_photo_area,inset,ph-inset-20,pw-2*inset,20,edge,0,band);
        lw_os_box(s->lock_photo_area,inset,inset,20,ph-2*inset,edge,0,band);
        lw_os_box(s->lock_photo_area,pw-inset-20,inset,20,ph-2*inset,edge,0,band);
    }
    s->lock_photo_caption=lw_os_label(s->over,"",&lw_font_18,64,478,300,0xe6d8cf);
    s->lock_photo_idx=0; s->lock_photo_ms=0;
    lock_photo_paint();
    lv_obj_move_to_index(s->lock_photo_area,1);
}
/* ------------------------------------------------------------ story */
/* 《拾取回忆》 - the first-boot story (gift edition). Script v1 was
 * drafted with WQQ on 2026-11-09 for him to edit against the real
 * photos; all texts live in this one table. The six scenes are the
 * album demo's samples for now, labelled as examples - when her
 * photos land they swap in here, and the standby carousel uses the
 * same source. Progress persists via lw_story_progress() (its own
 * storage key; the .lwr save is not involved), so a power cut
 * mid-story resumes at the next fragment. */
static const struct { const char *title; const char *line; } story_fragments[6]={
    {"相遇","故事的第一页，是遇见你的那一天。\n那时候我还不知道，后来的每一页，都会有你。"},
    {"留给你的位置","他先到了，在沙发上坐好。\n旁边的位置，从那天起就只留给你。"},
    {"普通日子","后来才发现，最珍贵的不是哪个特别的日子，\n是每一个有你的普通日子。"},
    {"一起去过的地方","我们一起去过的地方还不多，\n但每一个，我都悄悄收进了这间屋子。"},
    {"还好有你","也有过不开心的日子。\n还好，每次回头，你都在。"},
    {"坐过来吧","倩倩，坐过来吧。\n这个位置，空了整整一个故事，就等你。"},
};
static void story_photo_paint(lv_obj_t *area,unsigned i)
{
    bool painted=false;
    { static const unsigned themes[]={0,2,1,0,2,1}; if (lw_visual_scene_image(area,themes[i%6],376,240,true)) painted=true; }
    if (!painted) {
        lv_obj_t *scene=lw_os_box(area,0,0,376,240,lock_photo_colors[i%6],8,255);
        lw_os_box(scene,300,26,44,44,0xffefcb,LV_RADIUS_CIRCLE,255);
        lw_os_box(scene,0,164,376,76,i==5 ? 0x8999b6 : 0x9db9b4,0,255);
        lw_os_icon(scene,OS_I_HEART,164,92,48,0xffffff);
    }
}
static void story_stars(int x,int y,unsigned filled)
{
    for (unsigned i=0;i<6;i++) lw_os_box(s->over,x+(int)i*30,y,18,18,i<filled ? palette()->accent : palette()->soft,LV_RADIUS_CIRCLE,255);
}
static void story_couple_show(void)
{
    const lw_clip_t *clip=lw_polish_clip("v42.couple.seated");
    if (clip && lw_ambience_phase()>=LW_NIGHT) { const lw_clip_t *night=lw_polish_clip("v42.couple.seated.night"); if (night) clip=night; }
    if (!clip) return;
    s->story_couple=lw_sprite_create(s->over,516,368,282);
    if (s->story_couple) { lw_sprite_set_external_clock(s->story_couple,true); lw_sprite_set_pixel_mode(s->story_couple); lw_sprite_play(s->story_couple,clip); lw_os_motion(lw_sprite_object(s->story_couple),LW_MOVE_LOCK); }
}
static void build_story(void)
{
    const lw_os_palette_t *c=palette();
    unsigned step=s->story_step;
    if (step==0) {
        lw_os_box(s->over,0,0,1024,600,0x17121f,0,255);
        lv_obj_t *badge=lw_os_box(s->over,472,148,80,80,0x2c2137,LV_RADIUS_CIRCLE,255);
        lw_os_icon(badge,OS_I_HEART,20,20,40,0xe8a2b8);
        lv_obj_t *t=lw_os_label(s->over,"倩倩，这份礼物，要你亲手打开。",&lw_font_28,212,266,600,0xf3e9ee);
        lv_obj_set_style_text_align(t,LV_TEXT_ALIGN_CENTER,0);
        t=lw_os_label(s->over,"我们的小世界刚刚醒来，可是回忆散落了一地。\n陪我把它们一片一片拾回来，好不好？",&lw_font_18,212,320,600,0xb9a8bd);
        lv_obj_set_style_text_align(t,LV_TEXT_ALIGN_CENTER,0);
        button(s->over,"开始拾取",412,418,200,54,OC_STORY_NEXT,true);
        button(s->over,"跳过",892,24,108,40,OC_STORY_SKIP,false);
        return;
    }
    if (!lw_visual_daily_image(s->over)) lw_os_wallpaper(s->over,s->painted_wallpaper,0,0,1024,600);
    /* The room lights up fragment by fragment: the scrim thins as the
     * memories come back, and is thinnest on the finale. */
    lw_os_box(s->over,0,0,1024,600,0x241a2e,0,step>=7 ? 55 : 225-(int)(step-1)*26);
    if (step>=7) {
        story_couple_show();
        /* The finale is the brightest frame of the story (scrim 55), so the
         * closing words need their own plate for the same reason the fragment
         * column does: pale text on a lit sofa is unreadable. */
        lw_os_box(s->over,296,60,432,150,0x1b1526,18,150);
        lv_obj_t *t=lw_os_label(s->over,"两周年快乐",&lw_font_44,312,72,400,0xfff4ee);
        lv_obj_set_style_text_align(t,LV_TEXT_ALIGN_CENTER,0);
        t=lw_os_label(s->over,"这间小屋子装不下全世界，但装得下我们两个。",&lw_font_22,212,146,600,0xf2e7ea);
        lv_obj_set_style_text_align(t,LV_TEXT_ALIGN_CENTER,0);
        t=lw_os_label(s->over,"送给倩倩 · 2026.12.08",&lw_font_18,212,186,600,0xd9c8d6);
        lv_obj_set_style_text_align(t,LV_TEXT_ALIGN_CENTER,0);
        story_stars(427,238,6);
        button(s->over,"进入小世界",362,486,300,56,OC_STORY_ENTER,true);
        return;
    }
    unsigned i=step-1;
    button(s->over,"跳过",892,24,108,40,OC_STORY_SKIP,false);
    if (step<6) {
        lv_obj_t *frame=lw_os_box(s->over,72,96,400,344,0xfffaf2,14,255);
        lw_os_box(frame,169,0,62,10,0xe3b7c8,2,130);
        lv_obj_t *area=lw_os_box(frame,12,14,376,240,0xfffaf2,8,255);
        story_photo_paint(area,i);
        lw_os_label(frame,story_fragments[i].title,&lw_font_22,16,272,368,c->text);
        lw_os_label(frame,"示例照片 · 之后换成我们的照片",&lw_font_18,16,306,368,c->muted);
    } else {
        story_couple_show();
    }
    /* The room lights up as the fragments come back, so by the sixth one the
     * scrim is thin enough that light text would sit on a bright sofa. A soft
     * plate behind the column keeps the words readable without dimming the
     * picture again - the reveal is the point of this screen. */
    lw_os_box(s->over,520,104,464,336,0x1b1526,18,132);
    char kicker[40]; snprintf(kicker,sizeof(kicker),"第 %u 片 · 一共六片",step);
    /* Fixed colours, not palette ones: this column sits on a dark plate over a
     * room that is deliberately being lit back up, so the palette's night text
     * colour is far too dim here (it read as brown smudge on the board). */
    lw_os_label(s->over,kicker,&lw_font_18,536,120,424,0xd9c6cc);
    lw_os_label(s->over,story_fragments[i].title,&lw_font_28,536,152,424,0xfff4ee);
    lw_os_label(s->over,story_fragments[i].line,&lw_font_22,536,214,424,0xf3e8ec);
    story_stars(536,430,step);
    button(s->over,step==6 ? "拾起最后一片" : "拾起这一片",536,478,264,56,OC_STORY_NEXT,true);
}
static void story_advance(void)
{
    if (s->story_step==0) s->story_step=1;
    else if (s->story_step>=1 && s->story_step<=6) { lw_story_progress_set(s->story_step); s->story_step++; }
    show_overlay(OS_OVER_STORY);
}
void lw_os_story_replay(void)
{
    if (!s) return;
    s->story_replay=true; s->story_step=0;
    show_overlay(OS_OVER_STORY);
}
static void build_lock(void)
{
    const lw_os_palette_t *c=palette();
    const bool night=lw_ambience_phase()>=LW_NIGHT;
    if (!lw_visual_daily_image(s->over)) lw_os_wallpaper(s->over,s->painted_wallpaper,0,0,1024,600);
    if (s->system->screen_off) {
        lw_os_box(s->over,0,0,1024,600,0x0e0b16,0,255);
        lw_os_icon(s->over,OS_I_MOON,482,198,60,0xd5c6dc);
        lw_os_label(s->over,"屏幕已熄灭 · Windows 模拟",&lw_font_22,310,292,600,0xe9dfea);
        button(s->over,"轻触唤醒",360,418,304,60,OC_UNLOCK,true);
        return;
    }
    /* Night glass. The room stays as the backdrop but sits back under a cool
     * scrim, and two soft bands darken the top and bottom edges: one flat
     * translucent rectangle over a bright room reads as a grey wash, while the
     * bands give the clock something to sit against. */
    lw_os_box(s->over,0,0,1024,600,night ? 0x1b1630 : 0x2a2438,0,night ? 150 : 110);
    lw_os_box(s->over,0,0,1024,132,0x120e22,0,90);
    lw_os_box(s->over,0,468,1024,132,0x120e22,0,110);
    const uint32_t ink=night ? 0xfff4e6u : 0xfffaf2u;
    const uint32_t soft=night ? 0xc9bcd8u : 0xe0d4e6u;
    unsigned hour=0, minute=0; char qualifier[24]; bool demo=false;
    clock_fields(&hour,&minute,qualifier,sizeof(qualifier),&demo);
    char clock[16]; snprintf(clock,sizeof(clock),"%02u:%02u",hour,minute);
    /* Left column: the clock is the one thing that has to read from across the
     * room, so it gets the type size and everything else is support. */
    lw_os_icon(s->over,OS_I_LOCK,64,84,26,soft);
    lw_os_label(s->over,"待机中",&lw_font_18,102,87,200,soft);
    lv_obj_t *t=lw_os_label(s->over,clock,&lw_font_88,62,122,392,ink); register_control(t,OC_LOCK_CLOCK);
    lw_date_t d=lw_today(); char date[80];
    snprintf(date,sizeof(date),"%d 年 %d 月 %d 日%s",d.year,d.month,d.day,"");
    t=lw_os_label(s->over,date,&lw_font_18,66,238,392,soft); register_control(t,OC_LOCK_DATE);
    lw_os_box(s->over,64,280,288,1,night ? 0x6b6080 : 0xb9a9c4,0,140);
    int days=lw_days_between(lw_app_state()->anniversary,d)+1;
    char love[112]; snprintf(love,sizeof(love),"在一起的第 %d 天\n晚安也想对你说。",days<1 ? 1 : days);
    t=lw_os_label(s->over,love,&lw_font_22,66,304,320,ink); register_control(t,OC_LOCK_LOVE);
    /* The sofa scene is the heart of this screen: one baked clip of the
     * couple seated together - the same clip the pet room plays - at the
     * anchor the pet page's board calibration puts on the cushions
     * (516,368 in full-screen coordinates). The baked night variant wins
     * after dark when it exists. Builds without the polish art keep the
     * two standing sprites this screen used before. */
    const lw_clip_t *couple_clip=lw_polish_clip("v42.couple.seated");
    if (couple_clip && lw_ambience_phase()>=LW_NIGHT) { const lw_clip_t *night_clip=lw_polish_clip("v42.couple.seated.night"); if (night_clip) couple_clip=night_clip; }
    if (couple_clip) {
        s->lock_couple=lw_sprite_create(s->over,516,368,282);
        if (s->lock_couple) { lw_sprite_set_external_clock(s->lock_couple,true); lw_sprite_set_pixel_mode(s->lock_couple); lw_sprite_play(s->lock_couple,couple_clip); lw_os_motion(lw_sprite_object(s->lock_couple),LW_MOVE_LOCK); }
    }
    if (!s->lock_couple && s->art && lw_visual_assets_available()) for (unsigned i=0;i<2;i++) { s->lock_sprites[i]=lw_sprite_create(s->over,0,0,288); const lw_clip_t *clip=art_clip(i,"idle"); if (s->lock_sprites[i] && clip) { lw_sprite_set_external_clock(s->lock_sprites[i],true); lw_sprite_set_pixel_mode(s->lock_sprites[i]); lw_sprite_play(s->lock_sprites[i],clip); lw_sprite_set_anchor(s->lock_sprites[i],i ? 676 : 480,478); lw_os_motion(lw_sprite_object(s->lock_sprites[i]),LW_MOVE_LOCK); } }
    lock_photo_build();
    /* The way back is a line of text, not a button: a full-width pill under a
     * photo card was the loudest thing on a screen that is meant to be quiet.
     * Tapping anywhere works (see lock_touch), the label is only the sign. */
    s->lock_hint=lw_os_label(s->over,"轻触屏幕 · 回到小世界",&lw_font_18,404,556,240,soft);
    register_control(s->lock_hint,OC_UNLOCK);
    lw_os_motion(t,LW_MOVE_LOCK);
    if (s->over_controls[OC_LOCK_DATE]) lw_os_motion_stagger(s->over_controls[OC_LOCK_DATE],2);
    if (s->over_controls[OC_LOCK_LOVE]) lw_os_motion_stagger(s->over_controls[OC_LOCK_LOVE],3);
    lw_os_motion_stagger(s->over_controls[OC_UNLOCK],4);
}
static void lock_touch(lv_event_t *e)
{
    if (!s || s->overlay!=OS_OVER_LOCK) return;
    lv_indev_t *indev=lv_indev_active(); if (!indev) return; lv_point_t p; lv_indev_get_point(indev,&p);
    lv_event_code_t code=lv_event_get_code(e);
    /* Any tap or swipe comes home. The line at the bottom promises exactly that,
     * and a standby screen that ignores a tap because the gesture fell 20 px
     * short of a threshold is the kind of thing that feels broken. */
    if (code==LV_EVENT_PRESSED) { s->lock_press_y=p.y; s->lock_dragging=true; }
    else if (code==LV_EVENT_PRESSING && s->lock_dragging) {
        int distance=s->lock_press_y-p.y; s->lock_ready=distance>=72;
        if (s->lock_hint) lv_label_set_text(s->lock_hint,s->lock_ready ? "松开 · 回到小世界" : "轻触屏幕 · 回到小世界");
    } else if (code==LV_EVENT_RELEASED || code==LV_EVENT_PRESS_LOST) {
        /* A tap comes home, and so does a real swipe. A short flick cancels on
         * purpose: it is the gesture someone makes when they only meant to
         * steady the screen, and unlocking there would feel jumpy. */
        const int moved=s->lock_press_y-p.y;
        if (code==LV_EVENT_RELEASED && (moved>=72 || (moved>-24 && moved<24))) s->pending=OC_UNLOCK;
        if (s->lock_hint) lv_label_set_text(s->lock_hint,"轻触屏幕 · 回到小世界");
        s->lock_dragging=s->lock_ready=false;
    }
}
static void flap_draw(lv_event_t *e)
{
    lv_obj_t *o=lv_event_get_target_obj(e); lv_area_t area; lv_obj_get_coords(o,&area); if (lv_obj_get_height(o)<1) return;
    lv_draw_triangle_dsc_t d; lv_draw_triangle_dsc_init(&d); d.color=lv_color_hex(palette()->line); d.opa=255;
    d.p[0]=(lv_point_precise_t){area.x1,area.y1}; d.p[1]=(lv_point_precise_t){area.x2,area.y1}; d.p[2]=(lv_point_precise_t){(area.x1+area.x2)/2,area.y2}; lv_draw_triangle(lv_event_get_layer(e),&d);
}
static void show_overlay(lw_os_overlay_t kind)
{
    /* A real open must not queue behind the boot prefetch rounds: the read-ahead
     * worker shares the cache lock with the overlay's seeks, and measured first
     * opens swung between 26 ms and 945 ms depending on which lap it landed on. */
    s_warm_step=0;
    if (s->boot) lv_obj_delete(s->boot);
    if (kind!=OS_OVER_CONTROL) s->pull_active=s->pull_moved=false;
    if (kind==OS_OVER_LOCK && s->navigation>=0) {s->navigation=-1;s->navigation_ms=0;lw_os_motion_settle(s->content);}
    if (kind==OS_OVER_LOCK && s->overlay==kind && s->over) { refresh(); return; }
    if (kind==OS_OVER_STORY && s->overlay!=OS_OVER_STORY) {
        /* Fresh open (autostart or lw_os_show): resume where the stored
         * progress left off - progress k means k fragments are already
         * home, so the next one is k+1; done means the finale. A replay
         * (story_replay set) keeps the step lw_os_story_replay() chose.
         * Step rebuilds from story_advance() see overlay==STORY and skip
         * this entirely. */
        if (!s->story_replay) { unsigned p=lw_story_progress(); s->story_step = p==0 ? 0 : (p>=LW_STORY_DONE ? 7 : p+1); }
        s->story_replay=false;
    }
    clear_overlay(); if (kind==OS_OVER_NONE) return;
    s->overlay=kind; s->building_overlay=true;
    const uint32_t overlay_started=lv_tick_get();
    freeze_begin();
    if(kind==OS_OVER_LETTER || kind==OS_OVER_LOCK || kind==OS_OVER_STORY)dock_set(false);
    lw_rpg_view_suspend(s->rpg,true);
    s->over=lw_os_box(s->root,0,0,1024,600,0x493e43,0,72); lv_obj_add_flag(s->over,LV_OBJ_FLAG_CLICKABLE);
    if (kind==OS_OVER_LOCK) { lv_obj_add_event_cb(s->over,lock_touch,LV_EVENT_PRESSED,NULL); lv_obj_add_event_cb(s->over,lock_touch,LV_EVENT_PRESSING,NULL); lv_obj_add_event_cb(s->over,lock_touch,LV_EVENT_RELEASED,NULL); lv_obj_add_event_cb(s->over,lock_touch,LV_EVENT_PRESS_LOST,NULL); }
    if (kind==OS_OVER_CONTROL) build_control(); else if (kind==OS_OVER_WIFI) build_wifi(); else if (kind==OS_OVER_PASSWORD) build_password(); else if (kind==OS_OVER_LOCK) build_lock(); else if (kind==OS_OVER_STORY) build_story();
    else {
        lv_obj_t *p=surface(s->over,270,kind==OS_OVER_LETTER ? 80 : 117,484,kind==OS_OVER_LETTER ? 420 : 354,32); icon_button(p,OS_I_CLOSE,420,16,44,OC_CLOSE);
        if (kind==OS_OVER_EDIT) {
            lw_os_label(p,"布置你的小世界",&lw_font_28,28,29,370,palette()->text);
            button(p,"壁纸与主题",28,103,428,58,OC_THEMES,true); button(p,s->system->prefs.widgets ? "隐藏桌面小组件" : "显示桌面小组件",28,181,428,58,OC_WIDGETS,false); button(p,"走进双人房间",28,259,428,58,OC_WORLD,false);
        } else {
            lv_obj_t *paper=lw_os_box(p,24,52,436,270,palette()->surface,12,255);
            lw_os_label(paper,"今天也有一封小信",&lw_font_28,18,22,400,palette()->text);
            lw_os_label(paper,"愿普通的一天，也有被惦记的温柔。\n一起吃饭，一起散步，一起慢慢生活。\n下一封惊喜，留给未来的我们。",&lw_font_18,18,94,400,palette()->muted);
            lw_os_motion(paper,LW_MOVE_PAPER);
            lw_os_box(p,16,282,452,122,palette()->soft,18,255);
            lv_obj_t *flap=lw_os_box(p,16,282,452,80,0,0,0); lv_obj_add_event_cb(flap,flap_draw,LV_EVENT_DRAW_MAIN,NULL); lw_os_motion(flap,LW_MOVE_FLAP);
            lw_os_icon(p,OS_I_HEART,36,338,38,palette()->deep); button(p,"收好这份温柔",92,332,348,50,OC_CLOSE,true);
        }
        lw_os_motion(p,kind==OS_OVER_LETTER ? LW_MOVE_PAPER : LW_MOVE_DIALOG);
    }
    s->building_overlay=false; freeze_end();
    s->refresh_widgets=true;
    /* The refresh is cheap (0-1 ms measured); the cost lands in the next tick's
     * frame, so it is reported by osperf's frame counters rather than here. */
    refresh();
    s_frames.overlays++; s_frames.overlay_ms=lv_tick_get()-overlay_started;
}
void lw_os_notify(const char *message)
{
    if (!s || s->system->prefs.dnd) return;
    if (s->toast) lv_obj_delete(s->toast);
    s->toast=surface(s->root,270,50,484,60,22); lw_os_label(s->toast,message,&lw_font_18,22,18,444,palette()->text); s->toast_ms=3000; lw_os_motion(s->toast,LW_MOVE_TOAST);
}
/* One place decides what the clock label says. The effective clock (lw_day,
 * reached through lw_ui_clock) is authoritative once the boot layer attaches it;
 * the legacy lw_now() path stays as the fallback for the desktop build and the
 * legacy shell, where nothing is attached. The qualifier is not decoration: a
 * rehearsal clock shown without it is exactly the lie this system exists to
 * prevent. */
static void clock_fields(unsigned *hour, unsigned *minute, char *qualifier, size_t cap, bool *demo)
{
    qualifier[0]='\0';
    *demo=false;
    lw_ui_clock_t clock;
    if (lw_ui_clock_read(&clock)) {
        *hour=clock.hour; *minute=clock.minute;
        *demo=clock.source==LW_DAY_SOURCE_DEMO;
        if (!clock.needs_qualifier) return;
        if (clock.stale) snprintf(qualifier,cap," · 时间未校时");
        else if (clock.manual) snprintf(qualifier,cap," · 手动");
        else snprintf(qualifier,cap," · 演示");
        return;
    }
    uint32_t now=lw_now();
    *hour=(unsigned)(now%86400/3600); *minute=(unsigned)(now%3600/60);
    *demo=lw_time_is_demo();
    if (*demo) snprintf(qualifier,cap," · 演示");
}

static void refresh(void)
{
    /* Labels are only rewritten when their text actually changes. lv_label_set_text_fmt()
     * always frees and re-formats its buffer and invalidates the widget, so doing it
     * every second for five labels (plus the badge/slider churn below) forced a full
     * page repaint once a second even while nothing changed on screen. */
    static unsigned last_refresh_brightness=UINT32_MAX,last_refresh_volume=UINT32_MAX;
    static char last_refresh_wifi[64];
    static unsigned last_refresh_hour=UINT32_MAX,last_refresh_minute=UINT32_MAX;
    static int last_refresh_day=INT32_MIN,last_refresh_month=INT32_MIN,last_refresh_year=INT32_MIN;
    static unsigned last_refresh_days=UINT32_MAX;
    static char last_refresh_qualifier[24];
    static bool last_refresh_demo=true,last_refresh_have_clock=false;
    static unsigned last_refresh_muted=UINT32_MAX;
    static unsigned last_refresh_wifi_opa=UINT32_MAX;
    unsigned wifi_opa=s->system->wifi==LW_WIFI_CONNECTED ? 255 : s->system->wifi==LW_WIFI_OFF ? 50 : 125;
    bool force=s->refresh_widgets;
    s->refresh_widgets=false;
    if (s->net_icon && (force || wifi_opa!=last_refresh_wifi_opa)) { last_refresh_wifi_opa=wifi_opa; lv_obj_set_style_opa(s->net_icon,wifi_opa,0); }
    if (s->volume_icon && s->mute_badge) {
        unsigned muted=s->system->prefs.muted ? 1u : 0u;
        if (force || muted!=last_refresh_muted) {
            last_refresh_muted=muted;
            if (s->system->prefs.muted) { lv_obj_add_flag(s->volume_icon,LV_OBJ_FLAG_HIDDEN); lv_obj_remove_flag(s->mute_badge,LV_OBJ_FLAG_HIDDEN); }
            else { lv_obj_remove_flag(s->volume_icon,LV_OBJ_FLAG_HIDDEN); lv_obj_add_flag(s->mute_badge,LV_OBJ_FLAG_HIDDEN); }
        }
    }
    for (unsigned layer=0;layer<2;layer++) {
        lv_obj_t **controls=layer ? s->over_controls : s->base_controls;
        /* Only re-apply a slider (and fire the REFRESH that repositions its
         * skin knob) when the value it shows is actually stale: refresh()
         * runs every second, and every other item in this loop is already
         * guarded on its last written value. */
        if (controls[OC_BRIGHTNESS] && lv_slider_get_value(controls[OC_BRIGHTNESS])!=(int32_t)s->system->prefs.brightness) {lv_slider_set_value(controls[OC_BRIGHTNESS],s->system->prefs.brightness,LV_ANIM_OFF);lv_obj_send_event(controls[OC_BRIGHTNESS],LV_EVENT_REFRESH,NULL);}
        if (controls[OC_VOLUME] && lv_slider_get_value(controls[OC_VOLUME])!=(int32_t)s->system->prefs.volume) {lv_slider_set_value(controls[OC_VOLUME],s->system->prefs.volume,LV_ANIM_OFF);lv_obj_send_event(controls[OC_VOLUME],LV_EVENT_REFRESH,NULL);}
        if (controls[OC_BRIGHT_VALUE] && (force || s->system->prefs.brightness!=last_refresh_brightness)) { last_refresh_brightness=s->system->prefs.brightness; if (available(OC_BRIGHTNESS)) lv_label_set_text_fmt(controls[OC_BRIGHT_VALUE],"%u%%",s->system->prefs.brightness); else lv_label_set_text(controls[OC_BRIGHT_VALUE],"不可用"); }
        if (controls[OC_VOLUME_VALUE] && (force || s->system->prefs.volume!=last_refresh_volume)) { last_refresh_volume=s->system->prefs.volume; if (available(OC_VOLUME)) lv_label_set_text_fmt(controls[OC_VOLUME_VALUE],"%u%%",s->system->prefs.volume); else lv_label_set_text(controls[OC_VOLUME_VALUE],"不可用"); }
        if (controls[OC_WIFI_STATUS] && s->overlay!=OS_OVER_PASSWORD) {
            const char *text=wifi_text();
            if (force || strcmp(text,last_refresh_wifi)!=0) { snprintf(last_refresh_wifi,sizeof(last_refresh_wifi),"%s",text); lv_label_set_text(controls[OC_WIFI_STATUS],text); }
        }
    }
    /* Both skins reflect their toggle, Codex's contribution, kept. */
    lw_skin_select(s->over_controls[OC_DND],s->system->prefs.dnd);lw_skin_select(s->over_controls[OC_MUTE],s->system->prefs.muted);
    /* One clock, one date: everything below reads the same snapshot so a
     * midnight rollover cannot show yesterday's date next to 00:00. */
    unsigned hour=0, minute=0; char qualifier[24]; bool demo=false;
    clock_fields(&hour,&minute,qualifier,sizeof(qualifier),&demo);
    lw_ui_clock_t clock; bool have_clock=lw_ui_clock_read(&clock);
    lw_date_t d=have_clock && clock.source!=LW_DAY_SOURCE_DEMO ? (lw_date_t){clock.year,(int)clock.month,(int)clock.day} : lw_today();
    bool clock_changed = force || hour!=last_refresh_hour || minute!=last_refresh_minute ||
        d.day!=last_refresh_day || d.month!=last_refresh_month || d.year!=last_refresh_year ||
        demo!=last_refresh_demo || have_clock!=last_refresh_have_clock ||
        strcmp(qualifier,last_refresh_qualifier)!=0;
    if (clock_changed) {
        last_refresh_hour=hour; last_refresh_minute=minute; last_refresh_day=d.day;
        last_refresh_month=d.month; last_refresh_year=d.year; last_refresh_demo=demo;
        last_refresh_have_clock=have_clock;
        snprintf(last_refresh_qualifier,sizeof(last_refresh_qualifier),"%s",qualifier);
        if (s->clock) lv_label_set_text_fmt(s->clock,"%02u:%02u   %d 月 %d 日%s",hour,minute,d.month,d.day,qualifier);
        if (s->over_controls[OC_LOCK_CLOCK]) lv_label_set_text_fmt(s->over_controls[OC_LOCK_CLOCK],"%02u:%02u",hour,minute);
        /* The standby screen is a decoration, not a data readout: the demo
         * marker stays on the desktop top bar instead of following the date
         * onto a screen whose whole job is to look calm. */
        if (s->over_controls[OC_LOCK_DATE]) lv_label_set_text_fmt(s->over_controls[OC_LOCK_DATE],"%d 年 %d 月 %d 日",d.year,d.month,d.day);
    }
    if (s->journal_status && s->almanac.loaded && clock_changed) {
        const char *status=lw_almanac_claimed(&s->almanac.journal,d)>=0 ? "今日已留存" : "今日散步";
        if (strcmp(lv_label_get_text(s->journal_status),status)!=0) lv_label_set_text(s->journal_status,status);
    }
    if (s->over_controls[OC_LOCK_LOVE]) {
        int days=lw_days_between(lw_app_state()->anniversary,d)+1; if (days<1) days=1;
        if (force || (unsigned)days!=last_refresh_days) { last_refresh_days=(unsigned)days; lv_label_set_text_fmt(s->over_controls[OC_LOCK_LOVE],"在一起的第 %d 天\n晚安也想对你说。",days); }
    }
}
void lw_os_open(lw_os_page_t page)
{
    if (!s || page>OS_ALMANAC || page<OS_DESKTOP || s->system->locked) return;
    s->navigation=-1; s->navigation_ms=0;
    if (s->page==OS_THEMES && page!=OS_THEMES) { s->preview_theme=s->system->prefs.theme; s->preview_wallpaper=s->system->prefs.wallpaper; }
    if (page==OS_THEMES && s->page!=OS_THEMES) s->theme_return=s->page;
    s->page=page; if (page==OS_THEMES) { s->preview_theme=s->system->prefs.theme; s->preview_wallpaper=s->system->prefs.wallpaper; }
    s->duo.autonomous=page==OS_WORLD && lw_ambience_phase()<LW_NIGHT;
    render();
}
void lw_os_activate(lw_os_control_t id)
{
    if (s) s->pending = id;
}

void lw_os_show(lw_os_overlay_t overlay) { if (s) show_overlay(overlay); }
static void navigate(lw_os_page_t page)
{
    if (lw_os_motion_get()==LW_MOTION_FULL && s->page!=page) { clear_overlay(); s->navigation=page; s->navigation_ms=70; lw_os_motion_exit(s->content); }
    else lw_os_open(page);
}
void lw_os_open_almanac(void) { if (s && !s->system->locked) s->pending=OC_ALMANAC; }
uint32_t lw_os_almanac_count(void) { return s ? s->almanac.journal.total : 0; }

static void act(int id)
{
    if (id<0) return;
    switch (id) {
    case OC_HOME:s->reverse_page=true; navigate(OS_DESKTOP);break;
    case OC_WORLD:navigate(OS_WORLD);break;
    case OC_ALBUM:navigate(OS_ALBUM);break;
    case OC_MEMORIES:navigate(OS_MEMORIES);break;
    case OC_ANNIVERSARY:lw_memories_open_tab(0); navigate(OS_MEMORIES);break;
    case OC_MUSIC:navigate(OS_MUSIC);break;
    case OC_GAMES:navigate(OS_GAMES);break;
    case OC_PET:navigate(OS_PET);break;
    case OC_RPG:navigate(OS_RPG);break;
    case OC_ALMANAC:navigate(OS_ALMANAC);break;
    case OC_TIME_MANUAL:lw_clock_settings_open(s->root);break;
    case OC_SOFA:navigate(OS_WORLD);break;
    case OC_ROOM_PHOTO:navigate(OS_ALBUM);break;
    case OC_REFRESH:render();break;
    case OC_SETTINGS:navigate(OS_SETTINGS);break;
    case OC_CONTROL:show_overlay(OS_OVER_CONTROL);break;
    case OC_TIME_AUTO:case OC_DAWN:case OC_DAY:case OC_DUSK:case OC_NIGHT:case OC_DEEP_NIGHT:{static const int minutes[]={-1,420,720,1080,1260,60};lw_ambience_preview(minutes[id-OC_TIME_AUTO]);render();break;}
    case OC_CLOSE:dismiss_overlay();break;
    case OC_BACK:show_overlay(s->overlay==OS_OVER_PASSWORD ? OS_OVER_WIFI : OS_OVER_CONTROL);break;
    case OC_WIFI:if (!s->system->network_count) lw_system_wifi_scan(s->system); show_overlay(OS_OVER_WIFI);break;
    case OC_WIFI_TOGGLE:lw_system_wifi_enable(s->system,!s->system->wifi_enabled); if (s->system->wifi_enabled) lw_system_wifi_scan(s->system); if (s->overlay!=OS_OVER_NONE) show_overlay(s->overlay); else render();break;
    case OC_SCAN:lw_system_wifi_scan(s->system); show_overlay(OS_OVER_WIFI);break;
    case OC_AP0:case OC_AP1:case OC_AP2:
        s->selected_ap=(unsigned)(id-OC_AP0); if (s->selected_ap>=s->system->network_count) break;
        if (s->system->wifi==LW_WIFI_CONNECTED && !strcmp(s->system->ssid,s->system->networks[s->selected_ap].ssid)) { lw_os_notify("已连接，可在下方断开或忘记网络。"); break; }
        if (!s->system->networks[s->selected_ap].secured) lw_system_wifi_connect(s->system,s->selected_ap,""); else show_overlay(OS_OVER_PASSWORD); break;
    case OC_CONNECT:
        if (s->over_controls[OC_PASSWORD]) {
            const char *password=lv_textarea_get_text(s->over_controls[OC_PASSWORD]); bool ok=lw_system_wifi_connect(s->system,s->selected_ap,password);
            lv_textarea_set_text(s->over_controls[OC_PASSWORD],"");
            lv_label_set_text(s->over_controls[OC_WIFI_STATUS],ok ? "正在连接…" : "密码至少 8 位，最多 63 位。");
        } break;
    case OC_DISCONNECT:case OC_FORGET:lw_system_wifi_disconnect(s->system,id==OC_FORGET); show_overlay(OS_OVER_WIFI);break;
    case OC_MUTE:lw_system_mute(s->system,!s->system->prefs.muted); lw_system_save(s->system); if (s->overlay==OS_OVER_CONTROL) show_overlay(OS_OVER_CONTROL); else render();break;
    case OC_DND:lw_system_dnd(s->system,!s->system->prefs.dnd); lw_system_save(s->system); if (s->overlay==OS_OVER_CONTROL) show_overlay(OS_OVER_CONTROL); else render();break;
    case OC_WINDOW:case OC_THEMES:case OC_WALLPAPER:lw_os_open(OS_THEMES);break;
    case OC_THEME0:case OC_THEME1:case OC_THEME2:s->preview_theme=(unsigned)(id-OC_THEME0); s->preview_wallpaper=s->preview_theme; render();break;
    case OC_APPLY:lw_system_theme(s->system,s->preview_theme,s->preview_wallpaper); lw_system_save(s->system); lw_os_open(s->theme_return);break;
    case OC_CANCEL:lw_os_open(s->theme_return);break;
    case OC_LOCK:case OC_SCREEN_OFF:s->system->locked=true; s->system->screen_off=id==OC_SCREEN_OFF; show_overlay(OS_OVER_LOCK);break;
    case OC_UNLOCK:s->system->locked=false; s->system->screen_off=false; dismiss_overlay(); if (s->caps_refresh_on_unlock) { s->caps_refresh_on_unlock=false; render(); } break;
    case OC_STORY_NEXT:story_advance();break;
    case OC_STORY_SKIP:s->story_step=7; show_overlay(OS_OVER_STORY);break;
    case OC_STORY_ENTER:lw_story_progress_set(LW_STORY_DONE); dismiss_overlay(); break;
    case OC_EDITOR:show_overlay(OS_OVER_EDIT);break;
    case OC_ENVELOPE:show_overlay(OS_OVER_LETTER);break;
    case OC_WIDGETS:lw_system_widgets(s->system,!s->system->prefs.widgets); lw_system_save(s->system); render();break;
    case OC_PLAY:s->system->playing=!s->system->playing; show_overlay(OS_OVER_CONTROL);break;
    case OC_NETWORK:case OC_DISPLAY:case OC_SOUND:case OC_PERSONAL:case OC_TIME:case OC_STORAGE:case OC_ABOUT:s->section=(unsigned)(id-OC_NETWORK); render();break;
    case OC_DEVELOPER:s->section=7; render();break;
    case OC_MOTION:s->section=8; render();break;
    case OC_SETTINGS_BACK:s->section=s->section==8 ? 3 : 6; render();break;
    case OC_MOTION_FULL:case OC_MOTION_REDUCED:case OC_MOTION_OFF:
        lw_os_motion_mode((lw_motion_mode_t)(id-OC_MOTION_FULL)); lw_app_state()->settings.animations=id!=OC_MOTION_OFF; lw_app_state_save();
        if (s->closing) { lv_obj_delete(s->closing); s->closing=NULL; }
        lw_os_motion_settle(s->root); render();break;
    case OC_GREET:case OC_LETTER:case OC_REST:
        if (!lw_duo_request(&s->duo,id==OC_GREET ? LW_DUO_GREET : id==OC_LETTER ? LW_DUO_LETTER : LW_DUO_REST)) lw_os_notify("有人正在休息，先留一点安静。");
        else lw_os_notify("慢慢靠近，一起打个招呼。");
        break;
    }
}
/* Read the cards the next page will want while the splash is still up.
 *
 * A page switch used to cost 670 ms of card time per card (1.2 MB at 1.9 MB/s),
 * measured as `wall=` in osperf. The boot overlay is the only idle window this
 * firmware has, so the room cards are read here, one per tick, in the order a
 * session is likely to visit them. Each read blocks the LVGL task for about
 * 650 ms, which the splash animation absorbs: it is already running at 8 fps
 * behind a dimmed overlay, and the alternative is a dead second every time the
 * user opens the RPG.
 *
 * Host builds never warm. There the cards come from a directory that is not rate
 * limited, and more importantly the screenshot baselines must not depend on
 * which cards happened to be warm when the capture ran. Note this is decided at
 * compile time: lw_shell_host_active() is true on the board as well (it only
 * says the OS shell owns app routing), so it cannot be used for this. */
#if defined(ESP_PLATFORM)
#define LW_VISUAL_WARM 1
#else
#define LW_VISUAL_WARM 0
#endif

/* The pet page picks a baked night variant when the card carries one (see
 * pick_clip() in lw_app_pet.c); warming the day clip instead would queue frames
 * nobody draws and leave the ones the page actually plays still cold. */
static const lw_clip_t *warm_pet_clip(const char *name)
{
    if (lw_ambience_phase()>=LW_NIGHT) {
        char night[48];
        snprintf(night,sizeof(night),"%s.night",name);
        const lw_clip_t *baked=lw_polish_clip(night);
        if (baked) return baked;
    }
    return lw_polish_clip(name);
}

static void show_overlay(lw_os_overlay_t kind);
static void dismiss_overlay(void);

static void warm_pump(uint32_t now)
{
    if (!LW_VISUAL_WARM || !s_warm_step) return;
    if ((int32_t)(now-s_warm_at)<0) return;
    switch (s_warm_step) {
    /* The album and music sheet frames go into the queue first, while it is
     * still empty. The queue is 24 deep and the pet clips alone queue 32 frames
     * (24 couple + 8 dog), so asking for these last silently dropped them and
     * the music page stayed at 339 ms while the album, asked for a step earlier,
     * got its frame. Queue order is the whole point: first asked, first read. */
    case 1: s_warm_step=2; s_warm_at=now+40; lw_polish_prefetch(3); break; /* album */
    case 2: s_warm_step=3; s_warm_at=now+40; lw_polish_prefetch(2); break; /* music */
    /* The three card reads block the LVGL task, so they run after the queue
     * calls and alone. They used to be interleaved with the pet-frame queue, on
     * the theory that the read-ahead worker would fill the card time; measured
     * on the board the opposite happened: the worker competed for the same card
     * and the boot overlay went from 3247 ms / 29 frames to 4417 ms / 5 frames. */
    case 3: s_warm_step=4; s_warm_at=now+40; lw_visual_prefetch_room("rpg-room"); break;
    case 4: s_warm_step=5; s_warm_at=now+40; lw_visual_prefetch_room(lw_visual_daily_name()); break;
    /* The RPG page paints prefs.wallpaper, not the ambience scene the desktop
     * uses, so without this the RPG still paid 670 ms on its own background
     * while the room behind it was already warm. Four slots now hold exactly
     * this set: ambience scene, RPG room, pet room, preference scene. */
    case 5: s_warm_step=6; s_warm_at=now+40; lw_visual_prefetch_scene(s->system->prefs.wallpaper); break;
    /* Pet frames last. These calls only enqueue, so the worker pulls them while
     * the UI is already building the desktop; 24 frames of about 204 KB are
     * 2.5 s of card time on their own.
     *
     * But not while the overlay is still animating: the read-ahead worker shares
     * the card and the cache lock with the overlay's own sprite seeks, and queued
     * under it the splash fell from 29 frames to 5 (fps 8 -> 1). Waiting until
     * the overlay is gone costs nothing visible - the desktop is up by then and
     * the pet page is two taps away. */
    case 6: if (s->boot) { s_warm_at=now+100; break; }
        /* The control centre is warmed here, once, after the mask is gone.
         * Every button in it is a nine-slice drawn from the 512x544 atlas, and
         * each piece pays for the whole atlas area again: eight buttons came to
         * 270 ms per frame for the first three frames. Warming builds it once
         * behind the user's back so the bake cache is already full when the
         * first real tap arrives - measured 941 -> 268 ms before this existed.
         * The overlay must be gone before the desktop is shown, hence the
         * lv_refr_now() before dismiss_overlay(). */
        if (!s_warm_cc_done) {
            s_warm_cc_done=true;
            show_overlay(OS_OVER_CONTROL);
            lv_refr_now(NULL);
            dismiss_overlay();
        }
        s_warm_step=7; s_warm_at=now+40; lw_sprite_prefetch_clip(warm_pet_clip("v42.couple.seated")); break;
    case 7: {
        if (s->boot) { s_warm_at=now+100; break; }
        /* The dog sits in its bed when the card carries the dogbed clips, so
         * those are the frames the page actually plays; dog.idle is only the
         * fallback for a card without them. */
        const lw_clip_t *pup=warm_pet_clip("v42.dogbed.look");
        if (!pup || !pup->count) pup=warm_pet_clip("v42.dog.idle");
        s_warm_step=8; s_warm_at=now+40; lw_sprite_prefetch_clip(pup); break;
    }
    /* A few nudges are enough: the fan-out is a single queue of ~24 pet frames,
     * so once the worker has drained it a repeat pass costs nothing. Twenty
     * rounds of this kept the read-ahead queue busy for sixteen seconds, and any
     * tap inside that window waited behind it: the control centre measured 940 ms
     * at t+9 s but 24 ms at t+25 s with nothing else changed. */
    case 8: /* osm_warm_cc */
        if (++s_warm_rounds<4) { s_warm_step=6; s_warm_at=now+400; }
        else s_warm_step=0;   /* the control centre was warmed in step 6 */
        break;
    default: s_warm_step=0; break;
    }
}

static void tick(lv_timer_t *timer)
{
    (void)timer; uint32_t now=lv_tick_get(),dt=now-s->last_tick; s->last_tick=now; if (dt>200) dt=200;
    /* Scheduler evidence. The gap is measured before dt is clamped: a 400 ms
     * gap means the LVGL task did not run for 400 ms, which is exactly what
     * makes a 125 ms-per-frame animation look like it "skips" or never plays. */
    {
        uint32_t gap=now-s->tick_last;
        s->tick_last=now;
        if (s->tick_calls) {
            if (gap>s->tick_max_gap) s->tick_max_gap=gap;
            s->tick_gap_sum+=gap;
        }
        s->tick_calls++;
    }
    if (s->navigation>=0) { if (s->navigation_ms>dt) s->navigation_ms-=dt; else { int page=s->navigation; lw_os_open((lw_os_page_t)page); } }
    int action=s->pending; s->pending=-1; act(action);
    lw_system_tick(s->system,dt);
    if (s->boot) { s->boot_frames++; s->boot_ms+=dt; for (unsigned i=0;i<2;i++) if (s->boot_sprites[i] && lw_os_motion_get()!=LW_MOTION_OFF) lw_sprite_seek(s->boot_sprites[i],s->boot_ms); }
    /* The card reads block for about 650 ms each, so they are meant to happen
     * under the overlay. Rounds after the first only touch the pet queue, which
     * is cheap enough to continue on the desktop; and if the overlay is skipped
     * early the remaining steps must still run, otherwise the pet page pays for
     * them later. */
    if (s_warm_step) warm_pump(now);
    /* While the boot overlay is fully opaque the desktop cannot be seen, so the
     * duo state machine advances without repainting two 288-scale sprites and
     * their shadows underneath it. From the moment the fade starts
     * (boot_fade_start() stamps boot_visible_ms) the desktop shows through, so
     * painting resumes and the pixels are exactly what they always were - gating
     * on s->boot alone left the sprites at a stale frame and they visibly
     * snapped into place as the overlay disappeared. */
    /* With an overlay open the sprites below it are covered by a translucent
     * scrim, so every animated frame pays a full-screen re-blend for pixels the
     * user cannot see. Measured on the device: opening the control centre took
     * 937 ms with the sprites running and 447 ms with `anim off`. Freezing the
     * cast while a modal is up is also what a modal is supposed to look like. */
    update_actors_paint(dt, (s->boot==NULL || s->boot_visible_ms!=0) && s->overlay==OS_OVER_NONE);
    /* Report a slow frame from here, not from the render callback: printf takes
     * the stdout lock and a 12 KB console task, both of which are the worst
     * possible thing to touch inside lv_refr. */
    if (s_frames.frame_slow!=s_reported_slow) {
        s_reported_slow=s_frames.frame_slow;
        printf("frame: slow=%u last=%u ms\n",(unsigned)s_frames.frame_slow,(unsigned)s_frames.frame_last_ms);
    }
    s->lock_ms+=dt; for (unsigned i=0;i<2;i++) if (s->lock_sprites[i]) lw_sprite_seek(s->lock_sprites[i],lw_os_motion_get()==LW_MOTION_OFF ? 0 : s->lock_ms);
    if (s->lock_couple) lw_sprite_seek(s->lock_couple,lw_os_motion_get()==LW_MOTION_OFF ? 0 : s->lock_ms);
    if (s->story_couple) lw_sprite_seek(s->story_couple,lw_os_motion_get()==LW_MOTION_OFF ? 0 : s->lock_ms);
    /* Ambient carousel: one small frame repaint every 8 s, nothing per frame. */
    if (s->overlay==OS_OVER_LOCK && !s->system->screen_off && s->lock_photo_area) {
        s->lock_photo_ms+=dt;
        if (s->lock_photo_ms>=LOCK_PHOTO_MS) { s->lock_photo_ms=0; s->lock_photo_idx=(s->lock_photo_idx+1)%LOCK_PHOTO_COUNT; lock_photo_paint(); }
    }
#ifdef CONFIG_LW_DIAG_STATIC_UI
    /* Diagnostic build C: one render, then silence. No clock label update, no
     * toast animation, no Wi-Fi spinner, no sprite seek - a still frame. Any
     * flicker that survives this is produced by the display/backlight path.
     * The lock-screen sprite seek above is kept ahead of the return so the
     * diagnostic build never leaves a lock sprite parked at a stale frame. */
    {
        static bool diag_rendered;
        if (!diag_rendered) { diag_rendered=true; render(); refresh(); }
    }
    return;
#endif
    /* Auto-retract the dock, Codex's contribution. */
    lv_indev_t *pointer=lv_indev_get_next(NULL);bool touching=pointer && lv_indev_get_state(pointer)==LV_INDEV_STATE_PRESSED;
    if(touching || s->overlay!=OS_OVER_NONE || s->boot)s->dock_idle=0;else s->dock_idle+=dt;
    if(s->dock_idle>4500 && (s->page==OS_DESKTOP || s->page==OS_WORLD || s->page==OS_PET || s->page==OS_RPG))dock_set(false);
    /* Ambient home (standby): a desk ornament falls back to its
     * lock-screen face when left alone. 30 s without a touch, no
     * overlay up and no boot in progress returns here - to the ambient
     * screen, never to the screen-off state, which stays a manual
     * choice from the control centre. */
    if(touching || s->overlay!=OS_OVER_NONE || s->boot || s->system->locked || lw_clock_settings_active())s->ambient_idle=0;else s->ambient_idle+=dt;
    if(s_autolock && s->ambient_idle>=30000) { s->ambient_idle=0; s->system->locked=true; s->system->screen_off=false; show_overlay(OS_OVER_LOCK); }
#ifdef ESP_PLATFORM
    /* First-boot story (device builds only, like LW_VISUAL_WARM): once
     * per power-up, after the splash is gone and nothing else is up, an
     * unfinished story offers itself. Host builds never auto-open it -
     * screenshot baselines and the UI suite drive overlays explicitly -
     * and the memories page can replay it any time. */
    if (!s->story_offered && !s->boot && s->overlay==OS_OVER_NONE && lw_story_progress()<LW_STORY_DONE) { s->story_offered=true; show_overlay(OS_OVER_STORY); }
#endif
    s->last_clock+=dt; if (s->last_clock>=1000) {
        s->last_clock=0;
        lw_app_state_tick_pet();
        refresh();
        /* Repaint only when the band actually changes: a per-second render()
         * would rebuild every page 60x more often than the UI needs and is
         * itself a flicker source. lw_ambience_phase() reads the effective
         * clock, so this is the same phase the status bar shows.
         *
         * lw_ambience_refresh() is inside the same test on purpose: it sets the
         * TINT style and invalidates the whole 1024x600 layer, so calling it
         * every second repainted the entire screen once per second even when
         * the tint never changed - measured as the dominant per-second repaint
         * cost on the board. */
        lw_day_phase_t phase=lw_ambience_phase();
        if (s->page==OS_ALMANAC && s->overlay==OS_OVER_NONE) lw_almanac_view_refresh(&s->almanac,phase);
        if (phase!=s->phase) {
            s->phase=phase;
            if (s->overlay==OS_OVER_NONE && !s->boot && (s->page==OS_DESKTOP || s->page==OS_WORLD || s->page==OS_PET)) render();
            else if (s->light) lw_ambience_refresh(s->light);
        }
    }
    if (s->last_wifi!=s->system->wifi) {
        lw_wifi_status_t prior=s->last_wifi; s->last_wifi=s->system->wifi;
        /* Rebuild the Wi-Fi panel on any state change, not only when a
         * scan finishes: connecting -> connected/failed must refresh the
         * rows (check mark, 已连接 wording, failure hint) while the panel
         * is open. Wifi states change discretely, so this is not a
         * per-tick rebuild. */
        if (s->overlay==OS_OVER_WIFI && prior!=s->system->wifi) show_overlay(OS_OVER_WIFI);
        else if (s->overlay==OS_OVER_PASSWORD && s->system->wifi==LW_WIFI_CONNECTED) { show_overlay(OS_OVER_WIFI); lw_os_notify("已连接 · 模拟网络"); }
        else if (s->overlay==OS_OVER_PASSWORD && s->system->wifi==LW_WIFI_FAILED) lv_label_set_text(s->over_controls[OC_WIFI_STATUS],"连接失败，请重新输入密码。");
    }
    if (s->last_revision!=s->system->revision) {
        s->last_revision=s->system->revision; lw_app_state()->music_volume=s->system->prefs.volume; s->last_legacy_volume=s->system->prefs.volume; lw_music_shared_volume_changed(); refresh();
    } else if (s->legacy==&lw_app_music_def && lw_app_state()->music_volume!=s->last_legacy_volume) {
        if (lw_os_volume_available() && lw_system_volume(s->system,lw_app_state()->music_volume)) lw_system_save(s->system);
        else { lw_app_state()->music_volume=s->system->prefs.volume; lw_app_state_save(); lw_os_notify("音量调节未成功"); }
        lw_music_shared_volume_changed();
        s->last_legacy_volume=s->system->prefs.volume;
    }
    if (s->toast) { s->toast_ms=s->toast_ms>dt ? s->toast_ms-dt : 0; if (!s->toast_ms) { lv_obj_delete(s->toast); s->toast=NULL; } }
}
static void boot_deleted(lv_event_t *e)
{
    if (s && s->boot==lv_event_get_target_obj(e)) {
        /* Freeze the wall clock at the moment the overlay really disappeared:
         * lv_anim's own duration is a plan, this is what the user waited. */
        s->boot_elapsed_ms=lv_tick_get()-s->boot_started_tick;
        s->boot=NULL; s->boot_sprites[0]=s->boot_sprites[1]=NULL;
    }
}
static void boot_complete(lv_anim_t *a) { lv_obj_delete(a->var); }
static void boot_skip(lv_event_t *e) { (void)e; if (s && s->boot) { s->boot_skipped=true; lv_obj_delete(s->boot); } }
static void boot_fade_start(lv_anim_t *a)
{
    /* The fade animation only begins after its delay, so this callback is the
     * last moment the logo and leaves were fully visible. */
    (void)a;
    if (s && s->boot_visible_ms==0) s->boot_visible_ms=lv_tick_get()-s->boot_started_tick;
}
/* Splitting the splash in two is what removes the black screen.
 *
 * lw_os_start() builds the whole first screen synchronously inside the LVGL
 * lock: measured 1.2 s on the board, of which 626 ms is the wallpaper decode
 * and 547 ms the page itself. The panel showed nothing for all of it. The
 * backdrop is the cheap part (a coloured box with the title), so it can be put
 * on the panel in a few milliseconds and flushed; the expensive wallpaper and
 * the 2 s animation are attached afterwards, behind the dim layer, where the
 * user cannot see them arrive.
 *
 * The backdrop lives on the top layer rather than under s->root because
 * render() calls lv_obj_clean(s->root): a splash parented to the page would be
 * deleted by the very build it is covering. */
static bool boot_backdrop(void)
{
    if (!s) return false;
    if (s->boot) lv_obj_delete(s->boot);
    /* Evidence reset: a re-entered boot (theme change, wake) starts a new window. */
    s->boot_frames=0; s->boot_visible_ms=0; s->boot_elapsed_ms=0; s->boot_skipped=false;
    s->boot_started_tick=lv_tick_get();
    s->boot_ms=0;
    s->boot=lw_os_box(lv_layer_top(),0,0,1024,600,palette()->bg,0,255);
    lv_obj_add_flag(s->boot,LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(s->boot,boot_deleted,LV_EVENT_DELETE,NULL);
    lv_obj_add_event_cb(s->boot,boot_skip,LV_EVENT_CLICKED,NULL);
    s->boot_logo=lw_os_box(s->boot,0,84,1024,136,0,0,0);
    lw_os_icon(s->boot_logo,OS_I_HEART,484,0,56,palette()->accent);
    lv_obj_t *title=lw_os_label(s->boot_logo,"Little World",&lw_font_44,0,54,1024,palette()->deep);
    lv_obj_set_style_text_align(title,LV_TEXT_ALIGN_CENTER,0);
    title=lw_os_label(s->boot_logo,"把喜欢的日子，慢慢点亮。",&lw_font_22,0,112,1024,palette()->text);
    lv_obj_set_style_text_align(title,LV_TEXT_ALIGN_CENTER,0);
    lw_os_label(s->boot,"轻触跳过",&lw_font_18,888,24,120,palette()->muted);
    return true;
}
/* Attach the wallpaper and start the animation. Safe to call on the overlay
 * created by boot_backdrop(); also the whole of the old lw_os_boot(). */
static void boot_finish(void)
{
    if (!s || !s->boot) return;
    lw_os_wallpaper(s->boot,s->painted_wallpaper,0,0,1024,600);
    /* The wallpaper and the dim layer are created *last*, so they are the
     * topmost children, while the colour box, the logo and the hint were made
     * first. Move them back by identity (index 0 is the colour box) instead of
     * by a guessed index: the first attempt moved the logo and left the dim
     * layer covering the title. */
    const uint32_t count=lv_obj_get_child_count(s->boot);
    lv_obj_t *wall=count ? lv_obj_get_child(s->boot,count-1) : NULL;
    if (wall) lv_obj_move_to_index(wall,1);
    lv_obj_t *light=lw_os_box(s->boot,0,0,1024,600,0x282438,0,195);
    lv_obj_move_to_index(light,2);
    lw_os_motion_dim(light,195,0,1450);
    lw_os_motion(s->boot_logo,LW_MOVE_BOOT);
    for (unsigned i=0;i<8;i++) { lv_obj_t *petal=lw_os_icon(s->boot,OS_I_LEAF,46+(int)i*130,180+(int)(i%3)*90,18+(int)(i%2)*6,palette()->accent); lv_obj_set_style_opa(petal,170,0); lw_os_motion_vector(petal,-22,-72,1450+i*40,i*45); }
    for (unsigned i=0;s->art && i<2;i++) {
        const lw_clip_t *clip=art_clip(i,"idle"); if (!clip) continue;
        s->boot_sprites[i]=lw_sprite_create(s->boot,(int)s->duo.actors[i].x,(int)s->duo.actors[i].y,288);
        if (s->boot_sprites[i]) { lw_sprite_set_pixel_mode(s->boot_sprites[i]); lw_sprite_set_external_clock(s->boot_sprites[i],true); lw_sprite_play(s->boot_sprites[i],clip); lw_os_motion_vector(lw_sprite_object(s->boot_sprites[i]),i ? 84 : -84,10,900,300+i*160); }
    }
    lv_anim_t a; lv_anim_init(&a); lv_anim_set_var(&a,s->boot); lv_anim_set_exec_cb(&a,fade); lv_anim_set_values(&a,255,0); lv_anim_set_delay(&a,lw_os_motion_get()==LW_MOTION_FULL ? 1740 : 80); lv_anim_set_duration(&a,lw_os_motion_get()==LW_MOTION_FULL ? 260 : 90); lv_anim_set_start_cb(&a,boot_fade_start); lv_anim_set_completed_cb(&a,boot_complete); lv_anim_start(&a);
}
void lw_os_boot(void)
{
    if (!s || lw_os_motion_get()==LW_MOTION_OFF) return;
    boot_backdrop();
    boot_finish();
}
bool lw_os_boot_active(void) { return s && s->boot; }
lv_obj_t *lw_os_control_panel(void) { return s ? s->control_panel : NULL; }
const lw_duo_t *lw_os_duo_state(void) { return s ? &s->duo : NULL; }
const char *lw_os_actor_clip(unsigned i) { return s && i<2 && s->clips[i] ? s->clips[i]->asset_id : NULL; }
uint16_t lw_os_actor_frame(unsigned i) { return s && i<2 && s->sprites[i] ? lw_sprite_frame(s->sprites[i]) : UINT16_MAX; }
void lw_os_tick_stats(uint32_t *calls, uint32_t *max_gap_ms, uint32_t *avg_gap_ms)
{
    /* calls counts every tick; the first one only establishes the baseline, so
     * there are calls-1 measured gaps. Printing calls-1 as the gap count keeps
     * "average gap" and "worst gap" describing the same set of samples. */
    uint32_t total = s ? s->tick_calls : 0;
    uint32_t samples = total > 0 ? total - 1 : 0;
    if (calls) *calls = samples;
    if (max_gap_ms) *max_gap_ms = s ? s->tick_max_gap : 0;
    if (avg_gap_ms) *avg_gap_ms = (s && samples) ? s->tick_gap_sum / samples : 0;
}
void lw_os_tick_stats_reset(void)
{
    if (!s) return;
    s->tick_calls = 0;
    s->tick_max_gap = 0;
    s->tick_gap_sum = 0;
    s->tick_last = lv_tick_get();
}
void lw_os_boot_stats(lw_os_boot_stats_t *out)
{
    if (!out) return;
    out->frames = s ? s->boot_frames : 0;
    out->active = s && s->boot;
    out->skipped = s && s->boot_skipped;
    if (!s) { out->elapsed_ms = 0; out->visible_ms = 0; return; }
    /* While the overlay is up the numbers are live; once it is gone they are
     * frozen by boot_deleted(), so a capture taken seconds later still reports
     * what actually happened. */
    out->elapsed_ms = s->boot ? (lv_tick_get() - s->boot_started_tick) : s->boot_elapsed_ms;
    out->visible_ms = s->boot_visible_ms;
}
void lw_os_frame_stats(lw_os_frame_stats_t *out)
{
    if (out) *out = s_frames;
}
void lw_os_gates(lw_os_gate_t *out)
{
    if (!out) return;
    out->frozen = s_frozen != NULL;
    out->boot_alive = s && s->boot != NULL;
    out->boot_visible_ms = s ? s->boot_visible_ms : 0;
    lv_display_t *disp = lv_display_get_default();
    out->invalidation_enabled = disp ? (int)lv_display_is_invalidation_enabled(disp) : -1;
}
/* Ambient standby: after 30 s without a touch the desk ornament turns into its
 * lock-screen face. The shutdown switch exists because the contract suite drives
 * thousands of simulated seconds - it idles past 30 s in almost every scenario,
 * so with the standby screen armed the harness kept finding itself behind a lock
 * overlay (28 checks red) instead of testing what it meant to test. Firmware
 * leaves it armed; the host harness disarms it and tests the timer explicitly. */bool lw_os_start(lw_system_t *system,const lw_actor_art_t art[2])
{
    if (s || !system) return false;
    /* The legacy shell initialised the saved app state; the OS path never did,
       so the anniversary read as year 0 and the desktop showed 740312 days. */
    lw_app_state_init();
    const uint32_t started=lv_tick_get();
    s_start_tick=started;
    s_frames.last_total_ms=s_frames.wall_ms=s_frames.page_ms=s_frames.status_ms=s_frames.dock_ms=s_frames.tail_ms=0;
    s_frames.splash_ms=s_frames.build_ms=s_frames.first_frame_ms=0;
    s=lv_malloc_zeroed(sizeof(*s)); if (!s) return false;
    s->system=system; s->art=art; s->pending=s->navigation=-1; s->previous=lv_screen_active(); s->last_tick=lv_tick_get(); s->last_wifi=system->wifi;
    if (!explicit_capabilities) derive_capabilities(system);
    lw_shell_bind_host(&shell_host);
    lw_duo_init(&s->duo,0x10252026); s->duo.autonomous=false;
    for (unsigned i=0;i<2;i++) { s->duo.actors[i].x=592.0f+i*224.0f; s->duo.actors[i].y=446.0f; s->duo.actors[i].target_x=s->duo.actors[i].x; s->duo.actors[i].target_y=446.0f; }
    (void)lw_duo_set_bounds(&s->duo,510,862,400,446);
    if (lw_visual_assets_available()) { for (unsigned i=0;i<2;i++) { s->duo.actors[i].x=450.0f+i*196.0f; s->duo.actors[i].y=478.0f; s->duo.actors[i].target_x=s->duo.actors[i].x; s->duo.actors[i].target_y=478.0f; } (void)lw_duo_set_bounds(&s->duo,394,702,436,478); }
    s->root=lv_obj_create(NULL); lv_obj_remove_style_all(s->root); lv_obj_set_size(s->root,1024,600); lv_obj_set_style_bg_opa(s->root,255,0); lv_obj_remove_flag(s->root,LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_add_event_cb(s->root,gesture,LV_EVENT_GESTURE,NULL); lv_screen_load(s->root);
    /* Put something readable on the panel before the expensive build (626 ms of
     * wallpaper decode plus 547 ms of page), then flush it. The user waits in
     * front of a picture instead of a black screen; the real animation is
     * attached after the page exists, behind the dim layer. */
    const bool splash=lw_os_motion_get()!=LW_MOTION_OFF && boot_backdrop();
    if (splash) lv_refr_now(NULL);
    /* Time to something-on-the-panel, measured at the flush and not at the end
     * of the build: this is the number that used to mean "black screen". */
    s_frames.splash_ms=lv_tick_get()-started;
    render();
    s->timer=lv_timer_create(tick,20,s);
    if (!s->timer) { lw_os_stop(); return false; }
    if (splash) boot_finish();
    /* Only now: the page exists, the timer is running, and the overlay is up, so
     * the warm reads have somewhere to hide. */
    if (splash) { s_warm_step=1; s_warm_at=lv_tick_get()+80; }
    /* The intro animation starts here, so its timeline is measured from here. */
    s_frames.build_ms=lv_tick_get()-started;
    /* A frame has reached the panel only after the next lv_timer_handler(), and
     * that is the wall clock the user actually waits through. Measure it from
     * the display instead of guessing, so a slow first flush shows up. */
    lv_display_t *disp=lv_display_get_default();
    if (disp) lv_display_add_event_cb(disp,first_flush,LV_EVENT_FLUSH_FINISH,NULL);
    if (disp) lv_display_add_event_cb(disp,render_start_cb,LV_EVENT_RENDER_START,NULL);
    if (disp) lv_display_add_event_cb(disp,render_ready_cb,LV_EVENT_RENDER_READY,NULL);
    return true;
}
void lw_os_stop(void)
{
    if (!s) return;
    lv_display_t *display=lv_obj_get_display(s->root);
    lv_display_remove_event_cb_with_user_data(display,first_flush,NULL);
    lv_display_remove_event_cb_with_user_data(display,render_start_cb,NULL);
    lv_display_remove_event_cb_with_user_data(display,render_ready_cb,NULL);
    /* The splash lives on the top layer, which outlives s->root: without this
     * it would stay on the panel after the OS is torn down. */
    if (s->boot) lv_obj_delete(s->boot);
    if (s->timer) lv_timer_delete(s->timer);
    s_warm_step=0;
    if (s->legacy && s->legacy->destroy) s->legacy->destroy();
    lw_system_save(s->system); lv_screen_load(s->previous); lv_obj_delete(s->root); lv_free(s); s=NULL; lw_visual_assets_shutdown(); lw_theme_session_palette(NULL); lw_shell_bind_host(NULL);
}
lv_obj_t *lw_os_control(lw_os_control_t id)
{
    if (!s || id<0 || id>=OC_COUNT) return NULL;
    if (s->over_controls[id]) return s->over_controls[id];
    if (s->base_controls[id]) return s->base_controls[id];
    return lw_almanac_view_control(&s->almanac,id);
}
lv_obj_t *lw_os_root(void) { return s ? s->root : NULL; }
lw_os_page_t lw_os_page(void) { return s ? s->page : OS_DESKTOP; }
lw_os_overlay_t lw_os_overlay(void) { return s ? s->overlay : OS_OVER_NONE; }
