/* A resident's diary and the receipt behind each line. Never writes a diary
 * on open. The new day's first valid clock observation seals it. */
#include "lw_v6_journal.h"
#include "lw_v6_cast.h"
#include <stdio.h>
#include <string.h>

enum { INK=0x503b34, TEA=0x8a6650, CLAY=0xa65f45, CREAM=0xfff9ed, SAGE=0x476955 };
static struct {
    const lw_life_t *world;
    void (*legacy)(void);
    lv_obj_t *panel,*paper;
    unsigned actor,which;
    uint32_t receipt;
} note;

static void dismissed(lv_event_t *e)
{
    (void)e;
    memset(&note,0,sizeof(note));
}

void lw_v6_notes_close(void)
{
    if (note.panel) lv_obj_delete(note.panel);
}

bool lw_v6_notes_visible(void) { return note.panel!=NULL; }
static void paint(void);
static void command(lv_event_t *e)
{
    unsigned cmd=(unsigned)(uintptr_t)lv_event_get_user_data(e);
    if (cmd==1 || cmd==2) {
        void (*legacy)(void)=note.legacy;
        lw_v6_notes_close();
        if (cmd==2 && legacy) legacy();
        return;
    }
    note.receipt=0;
    if (cmd==3 || cmd==4) note.actor=cmd-3;
    if (cmd==5 || cmd==6) note.which=cmd-5;
    if (cmd>=10) {
        lw_life_diary_t draft;
        lw_life_diary(&note.world->state,note.actor,&draft);
        const lw_life_diary_t *d=note.which?&note.world->state.people[note.actor].diary:&draft;
        if (cmd-10<d->count) note.receipt=d->evidence[cmd-10];
    }
    paint();
}

static lv_obj_t *tab(lv_obj_t *parent,int x,int y,int w,const char *text,unsigned key,bool chosen)
{
    lv_obj_t *o=lw_v6_paper(parent,x,y,w,44,chosen?SAGE:0xf3e6d0,10);
    lv_obj_add_flag(o,LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_style_bg_color(o,lv_color_hex(0x9d775e),LV_STATE_PRESSED);
    lv_obj_add_event_cb(o,command,LV_EVENT_CLICKED,(void *)(uintptr_t)key);
    lv_obj_t *s=lw_v6_caption(o,0,0,w-2,text,chosen?CREAM:INK);
    lv_obj_set_style_text_align(s,LV_TEXT_ALIGN_CENTER,0);
    lv_obj_center(s);
    return o;
}

static void page(lv_obj_t *parent)
{
    note.panel=lw_v6_paper(parent,0,0,1024,600,0x251b1f,0);
    lv_obj_set_style_bg_opa(note.panel,123,0);
    lv_obj_add_flag(note.panel,LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(note.panel,dismissed,LV_EVENT_DELETE,NULL);
    note.paper=lw_v6_paper(note.panel,49,28,926,544,CREAM,21);
    lv_obj_set_style_shadow_width(note.paper,32,0);
    lv_obj_set_style_shadow_color(note.paper,lv_color_hex(0x301915),0);
    lv_obj_set_style_shadow_opa(note.paper,72,0);
}

static lv_obj_t *body(lv_obj_t *parent,int x,int y,int w,int h,const char *s)
{
    lv_obj_t *scroll=lw_v6_paper(parent,x,y,w,h,UINT32_MAX,0);
    lv_obj_add_flag(scroll,LV_OBJ_FLAG_SCROLLABLE|LV_OBJ_FLAG_CLICKABLE);
    lv_obj_set_scroll_dir(scroll,LV_DIR_VER);
    lv_obj_set_scrollbar_mode(scroll,LV_SCROLLBAR_MODE_AUTO);
    lv_obj_set_style_bg_color(scroll,lv_color_hex(0xb69474),LV_PART_SCROLLBAR);
    lv_obj_set_style_bg_opa(scroll,165,LV_PART_SCROLLBAR);
    lv_obj_set_style_width(scroll,4,LV_PART_SCROLLBAR);
    lv_obj_t *label=lw_v6_caption(scroll,0,0,w-13,s,INK);
    lv_obj_set_style_text_line_space(label,10,0);
    return label;
}

static const lw_life_event_t *find(uint32_t id)
{
    const lw_life_person_t *p=&note.world->state.people[note.actor];
    for (unsigned i=0;i<p->daily_count;++i) if (p->daily[i].id==id) return &p->daily[i];
    const lw_life_event_t *e=lw_life_event(&note.world->state,id);
    return e && (e->witnesses&(1u<<note.actor))?e:NULL;
}

static void paint(void)
{
    lv_obj_t *o=note.paper;
    lv_obj_clean(o);
    const lw_life_state_t *s=&note.world->state;
    const lw_life_person_t *p=&s->people[note.actor];
    lw_life_diary_t draft;
    lw_life_diary(s,note.actor,&draft);
    const lw_life_diary_t *d=note.which?&p->diary:&draft;
    char title[164];
    lw_v6_paper(o,0,0,188,544,0xefe2cc,0);
    lw_v6_paper(o,187,0,1,544,0xd8c3a5,0);
    lw_v6_caption(o,28,27,146,"生活手记",TEA);
    tab(o,20,95,146,"A 的日记",3,note.actor==0);
    tab(o,20,150,146,"B 的日记",4,note.actor==1);
    lw_v6_paper(o,23,224,137,1,0xd4be9c,0);
    tab(o,20,255,146,"今天",5,!note.which);
    tab(o,20,310,146,"上一篇",6,note.which!=0);
    if (note.legacy) tab(o,20,467,146,"旧日记",2,false);
    tab(o,813,18,89,"合上",1,false);
    if (note.receipt) {
        const lw_life_event_t *e=find(note.receipt);
        snprintf(title,sizeof(title),"经历  #%lu",(unsigned long)note.receipt);
        lw_v6_caption(o,222,28,470,title,SAGE);
        tab(o,218,470,158,"回到日记",7,true);
        if (!e) {
            lw_v6_caption(o,222,108,634,"这条经历已归档，可用观察工具按编号查阅。",INK);
            return;
        }
        snprintf(title,sizeof(title),"%02u:%02u   %s    /    %s    /    %s",
                 e->minute/60,e->minute%60,lw_life_room_name(e->room),lw_life_action_name(e->action),
                 lw_life_sky_name(e->weather));
        lw_v6_caption(o,222,106,660,title,INK);
        snprintf(title,sizeof(title),"%s    ·    %s",e->witnesses==3?"共同经历":"个人经历",lw_life_motive_name(e->reason));
        lw_v6_caption(o,222,154,660,title,TEA);
        if (e->book) {
            snprintf(title,sizeof(title),"《%s》  第 %lu 页",e->title,(unsigned long)e->page+1);
            lw_v6_caption(o,222,232,665,title,CLAY);
            body(o,222,297,650,123,e->excerpt);
        } else if (e->cause) {
            snprintf(title,sizeof(title),"相关经历  #%lu",(unsigned long)e->cause);
            lw_v6_caption(o,222,239,650,title,CLAY);
        }
        return;
    }
    if (d->day)
        snprintf(title,sizeof(title),"%04u 年 %u 月 %u 日     /     %s",d->day/10000u,d->day/100u%100u,
                 d->day%100u,note.which?"已存档":"草稿");
    else snprintf(title,sizeof(title),"%s",note.which?"还没有存档的手记":"正在等时钟校准");
    lw_v6_caption(o,220,28,590,title,SAGE);
    lw_v6_paper(o,219,77,670,1,0xe3cfb4,0);
    if (d->count) {
        body(o,222,96,671,303,d->text);
        lw_v6_caption(o,221,423,660,"点下面的编号，看看当时发生的事",TEA);
        for (unsigned i=0;i<d->count;++i) {
            snprintf(title,sizeof(title),"%lu",(unsigned long)d->evidence[i]);
            tab(o,220+84*(int)i,469,78,title,10+i,false);
        }
    } else if (d->day) {
        lw_v6_caption(o,222,113,665,"等有了想记下来的事，再翻开这一页吧。",INK);
    }
}

bool lw_v6_notes_show(lv_obj_t *parent,const lw_life_t *world,unsigned actor,void (*legacy)(void))
{
    if (!parent || !world || actor>1 || note.panel) return false;
    page(parent);
    note.world=world; note.actor=actor; note.legacy=legacy;
    paint(); return true;
}

bool lw_v6_leaf_show(lv_obj_t *parent,const lw_life_t *w,unsigned actor)
{
    if (!parent || !w || actor>1 || note.panel) return false;
    const lw_life_plan_t *t=&w->plan[actor];
    if (t->phase!=LW_PHASE_READ || !t->page.length || t->intent.target>=w->book_count) return false;
    const lw_v6_library_entry_t *b=&w->catalog[t->intent.target];
    page(parent);
    lv_obj_t *o=note.paper;
    char title[165];
    snprintf(title,sizeof(title),"%c 在读   /   《%s》",actor?'B':'A',b->title);
    lw_v6_caption(o,32,25,735,title,SAGE);
    tab(o,808,16,92,"合上",1,false);
    lw_v6_paper(o,30,75,866,1,0xd6c2aa,0);
    body(o,36,94,856,364,t->page.text);
    snprintf(title,sizeof(title),"%s      /      第 %lu 页，共 %lu 页",
        b->source==LW_V6_SOURCE_FICTION?"小说":b->source==LW_V6_SOURCE_LITERATURE?"文学":
        b->source==LW_V6_SOURCE_NEWS?"报道":"公版原文",
        (unsigned long)t->page.page+1,(unsigned long)t->page.page_count);
    lw_v6_caption(o,37,485,750,title,TEA);
    return true;
}
