/* UI owner of the V6 executor. This timer only exchanges bounded job results.
 * Scene changes are camera changes; neither character is a child of a page.
 * SPDX-License-Identifier: MIT */
#include "lw_v6_runtime.h"
#include "lw_v6_cast.h"
#include "src/misc/cache/instance/lv_image_cache.h"
#include "lw_v6_journal.h"
#include "lw_v6_reader.h"
#include "lw_v51_courtyard.h"
#include "lw_v51_room.h"
#include "lw_ui_clock.h"
#include "lw_environment.h"
#ifdef ESP_PLATFORM
#include "esp_log.h"
#include "esp_heap_caps.h"
static void scene_log(const char *stage, unsigned room, unsigned elapsed)
{
    ESP_LOGI("lw_scene", "%s room=%u ms=%u internal=%u largest=%u psram_free=%u psram_largest=%u",
             stage, room, elapsed, (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL),
             (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL),
             (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM),
             (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM));
}
#else
#define scene_log(stage,room,elapsed) ((void)0)
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static struct {
    const char *save;
    unsigned seed, speed;
    bool follow,experiment;
} host;
static struct {
    lv_obj_t *root,*page,*plane,*overlay,*transition,*badge,*badge_text,*hint,*hint_text;
#if LV_USE_SNAPSHOT
    lv_draw_buf_t *snapshot;
#endif
    lv_timer_t *timer;
    const char *root_path;
    lw_life_io_t *io;
    lw_life_t *world;
    const lw_v6_library_t *library;
    const lv_font_t *font;
    lw_v6_hooks_t hooks;
    lw_life_metrics_t metrics;
    uint32_t started,last,env_tick,fps_base,frames,last_camera,request_time,reveal_at,hint_at,follow_after;
    uint32_t sky_key;
    unsigned request;
    bool active,loaded,swapping,scene_visible,manual,presenting;
} app;

void lw_v6_host_setup(const char *save,bool experiment,unsigned seed,unsigned speed,bool follow)
{
    host.save=save;host.experiment=experiment;host.seed=seed;host.speed=speed;host.follow=follow;
}
void lw_v6_host_speed(unsigned speed,bool follow)
{
#ifndef ESP_PLATFORM
    app.metrics.speed=(uint8_t)(speed && speed<=100?speed:1);
    app.metrics.follow=follow;
    app.follow_after=0;
#else
    (void)speed;(void)follow;
#endif
}
bool lw_v6_host_suggest(unsigned actor,unsigned action,unsigned target)
{
    return host.experiment && app.active && lw_life_suggest(app.world,actor,action,target);
}
void lw_v6_host_interrupt(unsigned actor)
{
    if (host.experiment && app.active) lw_life_interrupt(app.world,actor,"观察实验中断");
}
bool lw_v6_host_rollback(unsigned actor,uint16_t version)
{
    return app.active && lw_life_rollback(&app.world->state,actor,version);
}
bool lw_v6_active(void) {return app.active;}
bool lw_v6_starting(void) {return app.io && !app.active;}
const lw_life_t *lw_v6_world(void) {return app.active?app.world:NULL;}

void lw_v6_metrics(lw_life_metrics_t *out)
{
    if (!out) return;
    *out=app.metrics;
    if (app.io && app.active) lw_life_io_stats(app.io,&out->io);
}
bool lw_v6_overlay(void) {return lw_v6_reader_active() || lw_v6_notes_visible();}
bool lw_v6_journal_open(void)
{
    return app.active && !lw_v6_overlay() && !app.metrics.transitioning &&
        lw_v6_notes_show(app.root,app.world,0,app.hooks.legacy);
}
bool lw_v6_shelf_open(void)
{
    return app.active && !lw_v6_overlay() && !app.metrics.transitioning &&
        lw_v6_reader_open(app.root,app.library);
}
bool lw_v6_cat_touching(void)
{
    return app.active && app.world->plan[1].phase==LW_PHASE_ACT &&
           app.world->plan[1].intent.action==LW_V6_ADVICE_PET_CAT;
}

static void refresh(lv_event_t *event)
{
    (void)event;
    ++app.metrics.frames;
    ++app.frames;
}

void lw_v6_lamp(unsigned room,bool on)
{
    if (!app.active || room>3) return;
    uint8_t mask=(uint8_t)(1u<<room);
    lw_life_state_t *s=&app.world->state;
    if (!!(s->lamps&mask)==on) return;
    if (on) s->lamps|=mask;
    else s->lamps&=(uint8_t)~mask;
    ++s->change_serial;
}
bool lw_v6_lamp_on(unsigned room)
{
    return app.active && room<=3 && (app.world->state.lamps&(1u<<room))!=0;
}

static void observe(void)
{
    const lw_env_state_t *e=lw_environment_shared();
    unsigned sky=LW_LIFE_UNKNOWN;
    switch (e->sky) {
    case LW_ENV_SKY_CLEAR: sky=LW_LIFE_CLEAR;break;
    case LW_ENV_SKY_PARTLY_CLOUDY:
    case LW_ENV_SKY_CLOUDY: sky=LW_LIFE_CLOUDY;break;
    case LW_ENV_SKY_OVERCAST:
    case LW_ENV_SKY_FOG: sky=LW_LIFE_OVERCAST;break;
    case LW_ENV_SKY_DRIZZLE:
    case LW_ENV_SKY_HEAVY_RAIN:
    case LW_ENV_SKY_RAIN: sky=LW_LIFE_RAIN;break;
    case LW_ENV_SKY_SNOW:
    case LW_ENV_SKY_FREEZING: sky=LW_LIFE_SNOW;break;
    case LW_ENV_SKY_THUNDERSTORM: sky=LW_LIFE_STORM;break;
    default: break;
    }
    /* Manual art is an explicit in-world condition. It says nothing
     * about the outside weather. An unavailable online feed stays unknown. */
    if (!lw_weather_is_enabled() && sky==LW_LIFE_UNKNOWN) {
        static const uint8_t simulation[]={LW_LIFE_CLEAR,LW_LIFE_CLOUDY,LW_LIFE_OVERCAST,LW_LIFE_RAIN,LW_LIFE_STORM};
        if ((unsigned)e->art<sizeof(simulation)) sky=simulation[e->art];
    }
    app.world->state.shared_flags=(uint8_t)(lw_weather_is_enabled()?0u:LW_RECEIPT_LOCAL_SKY);
    lw_ui_clock_t clock={0};
    uint32_t date=0;
    unsigned minute=app.world->state.minute;
    if (lw_ui_clock_read(&clock) && clock.trusted && clock.hour<24 && clock.minute<60) {
        date=(uint32_t)clock.year*10000u+clock.month*100u+clock.day;
        minute=clock.hour*60u+clock.minute;
    }
    unsigned daylight=e->night?0:255,dusk=0;
    if (date) {
        if (minute<325 || minute>=1170) daylight=0;
        else if (minute<450) daylight=(minute-325u)*255u/125u;
        else if (minute<1005) daylight=255;
        else daylight=(1170u-minute)*255u/165u;
        if (minute>965 && minute<1170)
            dusk=minute<1070?(minute-965u)*255u/105u:(1170u-minute)*255u/100u;
    }
    lw_weather_snapshot_t snap={0};
    if (lw_weather_is_enabled()) lw_weather_get(&snap);
    app.world->caps.temperature_valid=snap.valid && !snap.stale;
    if (app.world->caps.temperature_valid) app.world->caps.temperature=(int16_t)snap.temperature_c;
    lw_life_observe(app.world,date,minute,sky,(uint8_t)daylight,(uint8_t)dusk);
}

static lw_v6_room_lighting_t light(unsigned room)
{
    static const lw_weather_kind_t map[]={LW_WEATHER_CLEAR,LW_WEATHER_CLOUDY,LW_WEATHER_RAIN,
        LW_WEATHER_STORM,LW_WEATHER_SNOW,LW_WEATHER_UNKNOWN,LW_WEATHER_FOG};
    const lw_life_state_t *s=&app.world->state;
    return (lw_v6_room_lighting_t){s->daylight,s->dusk,map[s->sky],lw_v6_lamp_on(room)};
}

static void clear_transition(void)
{
    if (app.transition) {lv_obj_delete(app.transition);app.transition=NULL;}
#if LV_USE_SNAPSHOT
    if (app.snapshot) {
        lv_image_cache_drop(app.snapshot);
        lv_draw_buf_destroy(app.snapshot);
        app.snapshot=NULL;
    }
#endif
    app.metrics.transitioning=false;
    app.reveal_at=0; app.request=255;
    app.swapping=false;
}
static void capture(void)
{
#if LV_USE_SNAPSHOT
    if (app.page && !app.transition) {
        app.snapshot=lv_snapshot_take(app.page,LV_COLOR_FORMAT_RGB565);
        if (!app.snapshot) return;
        app.transition=lv_image_create(app.root);
        lv_obj_set_pos(app.transition,0,0);
        lv_obj_add_flag(app.transition,LV_OBJ_FLAG_CLICKABLE);
        lv_image_set_src(app.transition,app.snapshot);
    }
#endif
}

static bool prepare(unsigned room,bool manual)
{
    if (!app.active || !app.page || app.metrics.transitioning || lw_v6_overlay()) return false;
    lw_life_t *w=app.world;
    if (room>3 || room==w->caps.camera ||
        (manual && !lw_life_adjacent(w->caps.camera,room)) ||
        (room==1 && !w->caps.yard) || (room==2 && !w->caps.kitchen) || (room==3 && !w->caps.bedroom)) return false;
    lw_v6_room_lighting_t env=light(room);
    if (room>=2 && !lw_v6_rooms_prepare((lw_v6_space_t)room,app.root_path,&env)) return false;
    scene_log("request",room,0);
    app.request=room;
    app.manual=manual;
    app.request_time=lv_tick_get();
    app.metrics.transitioning=true;
    if (manual) app.follow_after=app.request_time+20000u;
    return true;
}

bool lw_v6_switch(lw_v6_space_t room) {return prepare((unsigned)room,true);}
static void route(lw_v6_space_t room,void *user) {(void)user;(void)lw_v6_switch(room);}
static void lamp(bool on,void *user) {(void)user;lw_v6_lamp(app.world->caps.camera,on);}
static bool kitchen(lw_v6_kitchen_command_t cmd,lw_v6_kitchen_recipe_t recipe,void *user)
{
    (void)user;
    return lw_life_fixture(app.world,cmd,recipe);
}
static void to_kitchen(lv_event_t *event) {(void)event;(void)lw_v6_switch(LW_V6_SPACE_KITCHEN);}
static void current_book(lv_event_t *event)
{
    (void)lw_v6_leaf_show(app.root,app.world,(unsigned)(uintptr_t)lv_event_get_user_data(event));
}

bool lw_v6_hall_tap(int x,int y)
{
    if (!app.active || !app.page || app.world->caps.camera!=0 || app.metrics.transitioning) return false;
    for (unsigned a=0;a<2;++a) {
        const lw_life_person_t *p=&app.world->state.people[a];
        if (p->room==0 && abs(x-p->x)<54 && y>p->y-205 && y<p->y+4) {
            if (app.world->plan[a].phase==LW_PHASE_READ) return lw_v6_leaf_show(app.root,app.world,a);
            return lw_v6_notes_show(app.root,app.world,a,app.hooks.legacy);
        }
    }
    if (x>=850 && x<1006 && y>=142 && y<308) return lw_v6_shelf_open();
    if (x>=867 && y>=365 && y<464) return lw_v6_switch(LW_V6_SPACE_KITCHEN);
    return false;
}

void lw_v6_hall_plane(lv_obj_t *owner)
{
    if (app.active && owner) app.plane=lw_v6_layer(owner);
}

static void kitchen_door(void)
{
    if (!app.world->caps.kitchen) return;
    app.badge=lw_v6_paper(app.plane,617,530,112,49,0x382723,12);
    lv_obj_set_style_bg_opa(app.badge,193,0);
    lv_obj_set_style_border_width(app.badge,1,0);
    lv_obj_set_style_border_color(app.badge,lv_color_hex(0xf5d198),0);
    lv_obj_add_flag(app.badge,LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(app.badge,to_kitchen,LV_EVENT_CLICKED,NULL);
    app.badge_text=lw_v6_caption(app.badge,0,0,100,"厨房  >",0xffedcb);
    lv_obj_set_style_text_align(app.badge_text,LV_TEXT_ALIGN_CENTER,0);
    lv_obj_center(app.badge_text);
}

void lw_v6_detach(void)
{
    if (!app.active) return;
    lw_v6_reader_close();
    lw_v6_notes_close();
    lw_v6_cast_unbind();
    if (app.world->caps.camera==2 || app.world->caps.camera==3) lw_v6_rooms_unmount();
    if (!app.presenting) {
        lw_v6_rooms_cancel_prepare();
        clear_transition();
    }
    app.page=app.plane=app.overlay=app.badge=app.badge_text=app.hint=app.hint_text=NULL;
    app.world->caps.camera=255;
    app.scene_visible=false;
}

static bool revealed(void)
{
    if (!app.page) return false;
    switch (app.world->caps.camera) {
    case 0:return lw_v51_room_has_full_scene();
    case 1:return lw_v51_courtyard_ready();
    case 2:case 3:return (unsigned)lw_v6_rooms_visible()==app.world->caps.camera;
    default:return false;
    }
}

bool lw_v6_attach(lv_obj_t *parent,lw_v5_page_t page)
{
    if (!app.active || !parent) return false;
    unsigned r;
    switch (page) {
    case LW_V5_HOME:case LW_V5_NIGHT:r=0;break;
    case LW_V5_COURTYARD:r=1;break;
    case LW_V5_KITCHEN:r=2;break;
    case LW_V5_BEDROOM:r=3;break;
    default: return false;
    }
    lv_obj_t *rear=NULL;
    if (r>=2) {
        lw_v6_rooms_set_interaction(NULL,lamp,NULL,NULL);
        if (!lw_v6_rooms_mount(parent,(lw_v6_space_t)r,route,NULL)) return false;
        if (r==2) lw_v6_rooms_set_kitchen(&app.world->state.kitchen,kitchen,NULL);
        app.plane=lw_v6_rooms_actor_layer();
        rear=lw_v6_rooms_rear_actor_layer();
    }
    app.page=parent; app.world->caps.camera=(uint8_t)r;
    app.overlay=lw_v6_layer(parent);
    if (!app.plane) app.plane=app.overlay;
    if (r==0) kitchen_door();
    lw_v6_cast_bind(app.plane,rear,app.overlay);
    app.last_camera=lv_tick_get();
    app.world->paused=true;
    app.scene_visible=false;
    return true;
}

static void transition(uint32_t now)
{
    if (!app.metrics.transitioning) return;
    if (!app.swapping) {
        if (app.request>=2) {
            lw_v6_room_load_t status=lw_v6_rooms_load_status((lw_v6_space_t)app.request);
            if (status==LW_V6_ROOM_LOAD_PENDING && now-app.request_time<12000u) return;
            if (status!=LW_V6_ROOM_LOAD_READY) {
                scene_log("load-failed",app.request,now-app.request_time);
                ++app.metrics.failures;
                lw_v6_rooms_cancel_prepare();clear_transition();return;
            }
        }
        static const lw_v5_page_t screen[]={LW_V5_HOME,LW_V5_COURTYARD,LW_V5_KITCHEN,LW_V5_BEDROOM};
        if (app.hooks.blocked()) return;
        app.world->paused=true;
        capture();
        app.swapping=true;
        app.presenting=true;
        app.hooks.present(screen[app.request]);
        app.presenting=false;
        if (app.transition) lv_obj_move_to_index(app.transition,-1);
    }
    if (!revealed()) {
        if (now-app.request_time>12000u) {
            scene_log("timeout",app.request,now-app.request_time);
            ++app.metrics.failures;
            clear_transition();
            app.hooks.present(LW_V5_HOME);
        }
        return;
    }
    if (!app.reveal_at) {
        app.reveal_at=now;
        ++app.metrics.switches;
        app.metrics.last_load_ms=lv_tick_get()-app.request_time;
        scene_log("ready",app.request,app.metrics.last_load_ms);
        if (app.metrics.last_load_ms>app.metrics.peak_load_ms)
            app.metrics.peak_load_ms=app.metrics.last_load_ms;
        lw_v6_cast_render();
    }
    unsigned passed=now-app.reveal_at;
    if (app.transition && passed<290) {
        /* Smoothstep opacity, one RGB565 previous scene, no black interframe. */
        unsigned q=passed*255u/290u;
        unsigned smooth=q*q*(765u-2u*q)/65025u;
        lv_obj_set_style_image_opa(app.transition,(lv_opa_t)(255u-smooth),0);
    } else clear_transition();
}

static void follow(uint32_t now)
{
    if (!app.metrics.follow || !app.page || app.metrics.transitioning ||
        now-app.last_camera<2400 || (app.follow_after && (int32_t)(now-app.follow_after)<0)) return;
    const lw_life_t *w=app.world;
    for (unsigned i=0;i<2;++i) if (w->state.people[i].room==w->caps.camera) return;
    unsigned a=w->plan[1].phase==LW_PHASE_ENTER?1:0;
    unsigned to=w->state.people[a].room;
    if (w->plan[a].phase==LW_PHASE_ENTER && w->plan[a].phase_ms<160) return;
    if (!lw_life_adjacent(w->caps.camera,to)) {
        if (w->caps.camera==1) to=0;
        else if (w->caps.camera==3) to=2;
        else if (w->caps.camera==0) to=2;
        else to=0;
    }
    (void)prepare(to,false);
}

static void badges(uint32_t now)
{
    lw_life_t *w=app.world;
    const lv_font_t *font=lw_v6_reader_font();
    if (font!=app.font) {
        app.font=font;
        if (app.badge_text) lv_obj_set_style_text_font(app.badge_text,font,0);
    }
    unsigned reading=2;
    for (unsigned a=0;a<2;++a)
        if (w->plan[a].phase==LW_PHASE_READ && w->state.people[a].room==w->caps.camera) reading=a;
    if (reading>1) {
        if (app.hint) lv_obj_delete(app.hint);
        app.hint=app.hint_text=NULL;
        return;
    }
    if (app.hint || !app.overlay) return;
    const lw_life_plan_t *t=&w->plan[reading];
    char title[66]={0},line[148];
    lw_life_utf8(title,sizeof(title),w->catalog[t->intent.target].title,21);
    snprintf(line,sizeof(line),"在读《%s》   ·   第 %lu 页",title,(unsigned long)t->page.page+1u);
    app.hint=lw_v6_paper(app.overlay,191,525,410,46,0x49362e,12);
    lv_obj_set_style_bg_opa(app.hint,205,0);
    lv_obj_add_flag(app.hint,LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(app.hint,current_book,LV_EVENT_CLICKED,(void *)(uintptr_t)reading);
    app.hint_text=lw_v6_caption(app.hint,0,0,396,line,0xffefcc);
    lv_obj_set_style_text_align(app.hint_text,LV_TEXT_ALIGN_CENTER,0);
    lv_obj_center(app.hint_text);
    app.hint_at=now;
}

static void alive(lv_timer_t *timer)
{
    (void)timer;
    uint32_t now=lv_tick_get();
    uint32_t dt=now-app.last;
    app.last=now;
    if (!app.active) {
        if (!app.loaded) {
            int result=lw_life_io_boot(app.io,&app.world,&app.library);
            if (!result) return;
            if (result<0 || !lw_v6_cast_init(app.world,&app.metrics)) {
                lw_v6_runtime_stop();
                return;
            }
            app.loaded=true;
            app.metrics.boot_ms=now-app.started;
        }
        if (app.hooks.blocked()) return;
        app.active=true;
        app.world->caps.camera=255;
        app.world->caps.model=!host.experiment && lw_v6_provider_start_configured(app.root_path);
        lw_v6_host_speed(host.speed,host.follow);
        (void)lw_v6_reader_hold(app.root,app.library);
        app.metrics.live_bytes+=sizeof(lw_life_t)+sizeof(lw_life_state_t)+app.world->bank->bytes;
        app.metrics.ready=true;
        scene_log("active",0,app.metrics.boot_ms);
        app.fps_base=now;
        observe(); app.env_tick=now;
        app.hooks.activate();
        return;
    }
    ++app.metrics.ticks;
    if (dt>app.metrics.max_tick_ms) app.metrics.max_tick_ms=dt;
    if (dt>85) ++app.metrics.late_frames;
    if (now-app.fps_base>=1000u) {
        app.metrics.fps10=(uint16_t)(10000u*app.frames/(now-app.fps_base));
        app.fps_base=now;app.frames=0;
    }
    lw_life_t *w=app.world;
    if (now-app.env_tick>=400) {observe();app.env_tick=now;}
    lw_life_io_tick(app.io,now);
    transition(now);
    bool visible=app.page && revealed();
    bool freeze=app.swapping || (app.page && !visible) || app.hooks.blocked() || lw_v6_overlay();
    if (visible && !app.scene_visible) {
        lw_v6_cast_render();app.scene_visible=true;
    }
    w->paused=freeze;
    if (freeze) return;
    int x=0,y=0;
    bool near_cat=w->caps.camera==0 && lw_v51_room_pet_position(&x,&y) &&
        x>=852 && y>=365 && y<=460 && lw_v51_room_cat_napping();
    w->caps.cat=(near_cat || lw_v6_cat_touching()) && w->bank->clips[1][LW_CEL_CAT].count;
    if (dt) {
        uint32_t step=dt>120?120:dt;
        if (app.metrics.speed>1) {
            unsigned limit=lw_life_next_quantum(w);
            unsigned wanted=step*app.metrics.speed;
            step=wanted>limit?limit:wanted;
        }
        lw_life_step(w,step,now);
    }
    if (!app.page) {
        /* In album/settings, continue in logically unloaded rooms only. */
        for (unsigned a=0;a<2;++a) {
            lw_life_pose_t view=lw_life_pose(w,a);
            if (view.token && lw_life_present(w,a,view.token,LW_RECEIPT_BACKGROUND))
                ++app.metrics.background[a];
        }
        return;
    }
    if (w->caps.camera>=2) {
        lw_v6_room_lighting_t env=light(w->caps.camera);
        lw_v6_rooms_tick(&env);
    }
    lw_v6_cast_render();
    badges(now);
    follow(now);
    ++app.metrics.visible_frames;
}

bool lw_v6_runtime_begin(lv_obj_t *root,const char *resources,bool yard,lw_v6_hooks_t hooks)
{
    if (!resources || !root || app.io) return false;
    app.root=root;app.root_path=resources;app.hooks=hooks;
    app.started=app.last=lv_tick_get();
    app.metrics.speed=1;app.request=255;
    lw_life_caps_t caps={.yard=yard,.experiment=host.experiment};
    app.io=lw_life_io_begin(resources,host.save?host.save:resources,caps,
                              host.seed?host.seed:app.started^0x4c495645u);
    if (!app.io) {memset(&app,0,sizeof(app));return false;}
    app.timer=lv_timer_create(alive,32,NULL);
    if (!app.timer) {lw_v6_runtime_stop();return false;}
    lv_display_add_event_cb(lv_display_get_default(),refresh,LV_EVENT_REFR_READY,&app);
    return true;
}

void lw_v6_runtime_stop(void)
{
    if (!app.io) return;
    if (app.timer) lv_timer_delete(app.timer);
    lv_display_remove_event_cb_with_user_data(lv_display_get_default(),refresh,&app);
    lw_v6_detach();
    lw_v6_rooms_shutdown();
    lw_v6_cast_close();
    lw_life_io_stop(app.io);
    memset(&app,0,sizeof(app));
}

bool lw_v6_host_testing(void) {return host.experiment;}
