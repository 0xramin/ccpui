#include "c_port_widgets.h"
#include "c_port_control_options.h"
#include "c_port_draw.h"
#include "c_port_access.h"
#include "control_visual.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
static float clamp(float x,float a,float b){return x<a?a:x>b?b:x;}
static bool valid(cp_rect r){return isfinite(r.x)&&isfinite(r.y)&&isfinite(r.w)&&isfinite(r.h)&&r.w>0&&r.h>0;}
static uint64_t sub(uint64_t id,uint64_t slot){uint64_t result=cp_id_u64(id,slot);return result?result:1;}
static uint32_t alpha(uint32_t color,float a){return (color&0xffffff)|((uint32_t)(clamp(a,0,1)*255)<<24);}
uint32_t cp_tone_color(const cp_ui *u,cp_tone tone){
    switch(tone){case CP_ACCENT:return u->theme.accent;case CP_SUCCESS:return u->theme.success;case CP_WARNING:return u->theme.warning;case CP_DANGER:return u->theme.danger;default:return u->theme.text;}
}
static void text_inset(cp_ui *u,cp_rect r,const char *label,uint32_t color){r.x+=u->theme.padding;r.w-=u->theme.padding*2;cp_label(u,r,label,color);}
typedef struct {uint64_t *items,*last;size_t count,last_count,capacity,last_capacity;uint64_t frame,target;bool selected,was_selected;} radio_group;
static void radio_group_drop(void *data,void *user){(void)user;radio_group *g=data;free(g->items);free(g->last);}
static bool radio_arrow(uint32_t key){return key==CP_KEY_LEFT||key==CP_KEY_RIGHT||key==CP_KEY_UP||key==CP_KEY_DOWN;}
static radio_group *radio_group_get(cp_ui *u,int *selected){
    uint64_t scope=u->scope;u->scope=0;radio_group *g=cp_local(u,cp_id_u64(UINT64_C(0x726164696f677270),(uint64_t)(uintptr_t)selected),sizeof *g,NULL,radio_group_drop,NULL);u->scope=scope;if(!g)return NULL;
    if(g->frame!=u->frame){g->frame=u->frame;uint64_t *items=g->items;g->items=g->last;g->last=items;size_t cap=g->capacity;g->capacity=g->last_capacity;g->last_capacity=cap;g->last_count=g->count;g->count=0;g->was_selected=g->selected;g->selected=false;g->target=0;
        if(!u->modal_id||u->popup_scope==u->modal_id){size_t at=0;while(at<g->last_count&&g->last[at]!=u->focus)at++;
            if(at<g->last_count){size_t start=at;if(u->input.key_count){for(size_t i=0;i<u->input.key_count;i++){uint32_t key=u->input.keys[i].key;if(key==CP_KEY_LEFT||key==CP_KEY_UP)at=(at+g->last_count-1)%g->last_count;else if(key==CP_KEY_RIGHT||key==CP_KEY_DOWN)at=(at+1)%g->last_count;}}
                else{if(u->input.left)at=(at+g->last_count-1)%g->last_count;if(u->input.up)at=(at+g->last_count-1)%g->last_count;if(u->input.right)at=(at+1)%g->last_count;if(u->input.down_key)at=(at+1)%g->last_count;}
                if(at!=start){g->target=g->last[at];u->focus=g->target;u->repaint=true;}
                /* The focused group owns its arrow keys, so a later declaration cannot nudge again. */
                size_t used=0;for(size_t i=0;i<u->input.key_count;i++)if(!radio_arrow(u->input.keys[i].key))u->input.keys[used++]=u->input.keys[i];u->input.key_count=used;u->input.left=u->input.right=u->input.up=u->input.down_key=false;
            }
        }
    }return g;
}
static void radio_group_append(cp_ui *u,radio_group *g,uint64_t id,bool selected){if(!g)return;if(g->count==g->capacity){if(g->capacity>SIZE_MAX/2/sizeof(uint64_t)){u->failed=true;return;}size_t cap=g->capacity?g->capacity*2:8;if(cap>SIZE_MAX/sizeof(uint64_t)){u->failed=true;return;}uint64_t *items=realloc(g->items,cap*sizeof *items);if(!items){u->failed=true;return;}g->items=items;g->capacity=cap;}g->items[g->count++]=id;g->selected|=selected;}
typedef struct {const char *label;float on,hover,press,ring;bool toggle;} choice_paint;
static void choice_painter(cp_ui *u,cp_canvas *c,cp_rect r,void *user){choice_paint *p=user;cp_theme t=u->theme;float w=p->toggle?36:t.font_size+2,h=p->toggle?20:w;cp_rect box={r.x,r.y+(r.h-h)*.5f,w,h};
    if(p->ring>0)cp_control_stroke(c,(cp_rect){box.x-2,box.y-2,box.w+4,box.h+4},h*.5f+2,2,cp_control_alpha(t.ring,p->ring));
    uint32_t accent=cp_control_mix(t.accent,t.accent_hover,p->hover),off=cp_control_mix(t.border_strong,t.muted,(p->toggle?.3f:.5f)*p->hover);
    cp_rounded(c,box,h*.5f,cp_control_mix(off,accent,p->on));
    if(p->toggle){float d=h-4,kw=d+4*p->press;cp_rect knob={box.x+2+p->on*(box.w-4-kw),box.y+2,kw,d};cp_rect shadow=knob;shadow.y+=1;cp_shadow(c,shadow,d*.5f,2,cp_control_alpha(0xff000000,.18f));cp_rounded(c,knob,d*.5f,cp_control_mix(0xffffffff,t.accent_foreground,p->on));}
    else{cp_rounded(c,(cp_rect){box.x+1,box.y+1,box.w-2,box.h-2},h*.5f-1,cp_control_mix(t.surface,accent,p->on));if(p->on>0){float d=h*.38f*p->on;cp_rounded(c,(cp_rect){box.x+(w-d)*.5f,box.y+(h-d)*.5f,d,d},d*.5f,t.accent_foreground);}}
    cp_control_text(u,c,(cp_rect){r.x+w+8,r.y,fmaxf(0,r.w-w-8),r.h},p->label,t.font_size,t.text);
}
bool cp_radio(cp_ui *u,uint64_t id,cp_rect r,const char *label,int *selected,int value){
    if(!u||!selected||!label||!valid(r))return false;radio_group *g=radio_group_get(u,selected);uint64_t resolved=cp_ui_id(u,id);bool enabled=!u->disabled&&(!u->modal_id||u->popup_scope==u->modal_id),target=enabled&&g&&g->target==resolved;
    bool first=g&&!g->was_selected&&!g->target&&!g->count;bool stop=enabled&&(u->focus==resolved||*selected==value||first);
    uint64_t first_focus=u->first_focus,last=u->last_item,previous=u->previous_focus;bool next=u->focus_next;if(!stop)u->focus_next=false;
    cp_response response=cp_respond(u,id,r);if(!stop){u->first_focus=first_focus;u->last_item=last;u->previous_focus=previous;u->focus_next=next;}
    bool changed=(response.clicked||target)&&*selected!=value;if(changed){*selected=value;u->repaint=true;}bool on=*selected==value;
    if(enabled)radio_group_append(u,g,resolved,on);cp_access_put(u,id,CP_ACCESS_RADIO,r,label,"",0,0,0,on?CP_ACCESS_SELECTED:0);
    choice_paint p={.label=label,.on=cp_animate_value(u,sub(id,0x72616431),on?1.f:0.f,cp_motion_make(u->theme.motion)),.hover=cp_control_fade(u,sub(id,0x72616432),response.hovered),.ring=cp_control_fade(u,sub(id,0x72616433),response.focused)};cp_control_visual(u,id,r,u->disabled?u->theme.disabled_opacity:1,choice_painter,&p);return changed;
}
bool cp_switch(cp_ui *u,uint64_t id,cp_rect r,const char *label,bool *value){
    if(!u||!value||!label||!valid(r))return false;cp_response response=cp_respond(u,id,r);if(response.clicked)*value=!*value;cp_access_put(u,id,CP_ACCESS_SWITCH,r,label,"",0,0,0,*value?CP_ACCESS_CHECKED:0);
    choice_paint p={.label=label,.on=cp_animate_value(u,sub(id,0x73776931),*value?1.f:0.f,cp_motion_make(u->theme.motion)),.hover=cp_control_fade(u,sub(id,0x73776932),response.hovered),.press=cp_control_fade(u,sub(id,0x73776933),response.pressed),.ring=cp_control_fade(u,sub(id,0x73776934),response.focused),.toggle=true};cp_control_visual(u,id,r,u->disabled?u->theme.disabled_opacity:1,choice_painter,&p);return response.clicked;
}
bool cp_toggle(cp_ui *u,uint64_t id,cp_rect r,const char *label,bool *value){return cp_toggle_ex(u,id,r,label,value,(cp_toggle_options){0});}
bool cp_range_slider(cp_ui *u,uint64_t id,cp_rect r,float *low,float *high,float min,float max){if(!low||!high)return false;double a=*low,b=*high;bool changed=cp_range_slider_ex(u,id,r,&a,&b,min,max,(cp_slider_options){0});if(changed){*low=(float)a;*high=(float)b;}return changed;}
bool cp_number_input(cp_ui *u,uint64_t id,cp_rect r,double *value,double min,double max,double step){return cp_number_input_ex(u,id,r,value,min,max,(cp_number_options){.step=step});}
static cp_color hsv(float h,float s,float v,float a){
    h=(h-floorf(h))*6;int sector=(int)h;float f=h-sector,p=v*(1-s),q=v*(1-s*f),t=v*(1-s*(1-f));
    switch(sector%6){case 0:return (cp_color){v,t,p,a};case 1:return (cp_color){q,v,p,a};case 2:return (cp_color){p,v,t,a};case 3:return (cp_color){p,q,v,a};case 4:return (cp_color){t,p,v,a};default:return (cp_color){v,p,q,a};}
}
typedef struct {float h,s,v;cp_color last;bool initialized;} picker_state;
bool cp_color_picker(cp_ui *u,uint64_t id,cp_rect r,cp_color *color){
    if(!color||!valid(r)||r.w<40||r.h<100||!isfinite(color->r)||!isfinite(color->g)||!isfinite(color->b)||!isfinite(color->a))return false;
    picker_state *p=cp_local(u,sub(id,0x636f6c6f72),sizeof *p,NULL,NULL,NULL);if(!p)return false;
    if(!p->initialized||memcmp(color,&p->last,sizeof *color)){
        float max=fmaxf(color->r,fmaxf(color->g,color->b)),min=fminf(color->r,fminf(color->g,color->b)),d=max-min;
        p->v=clamp(max,0,1);p->s=max>0?clamp(d/max,0,1):0;
        if(d>0){float h=max==color->r?(color->g-color->b)/d:max==color->g?2+(color->b-color->r)/d:4+(color->r-color->g)/d;p->h=h/6;if(p->h<0)p->h+=1;}
        p->initialized=true;
    }
    cp_color old=*color;float old_h=p->h,old_s=p->s,old_v=p->v;cp_rect sv={r.x,r.y,r.w,r.h-64};cp_response response=cp_respond(u,sub(id,1),sv);
    cp_access_put(u,sub(id,1),CP_ACCESS_CUSTOM,sv,u->locale.saturation_brightness,"",0,0,0,CP_ACCESS_DRAGGABLE);
    if(!u->disabled&&u->active==response.id&&(u->input.down||u->input.released)){p->s=clamp((u->input.mouse_x-sv.x)/sv.w,0,1);p->v=1-clamp((u->input.mouse_y-sv.y)/sv.h,0,1);}
    if(response.focused){p->s=clamp(p->s+0.01f*((u->input.right?1:0)-(u->input.left?1:0)),0,1);p->v=clamp(p->v+0.01f*((u->input.up?1:0)-(u->input.down_key?1:0)),0,1);}
    size_t before=cp_access_build_count(u);cp_slider(u,sub(id,2),(cp_rect){r.x,r.y+r.h-58,r.w,24},&p->h,0,1);
    cp_access_annotate_field(u,before,u->locale.hue,NULL,0);before=cp_access_build_count(u);
    cp_slider(u,sub(id,3),(cp_rect){r.x,r.y+r.h-28,r.w,24},&color->a,0,1);
    cp_access_annotate_field(u,before,u->locale.opacity,NULL,0);
    int cols=(int)fminf(128,ceilf(sv.w)),rows=(int)fminf(128,ceilf(sv.h));
    for(int y=0;y<rows;y++)for(int x=0;x<cols;x++){
        cp_color c=hsv(p->h,(x+0.5f)/cols,1-(y+0.5f)/rows,1);
        cp_fill_rect(u->canvas,(cp_rect){sv.x+x*sv.w/cols,sv.y+y*sv.h/rows,sv.w/cols+1/u->canvas->scale,sv.h/rows+1/u->canvas->scale},cp_color_argb(c));
    }
    cp_circle(u->canvas,(cp_point){sv.x+p->s*sv.w,sv.y+(1-p->v)*sv.h},5,u->theme.text);
    cp_circle(u->canvas,(cp_point){sv.x+p->s*sv.w,sv.y+(1-p->v)*sv.h},3,cp_color_argb(hsv(p->h,p->s,p->v,1)));
    bool changed=old_h!=p->h||old_s!=p->s||old_v!=p->v||old.a!=color->a;
    if(changed)*color=hsv(p->h,p->s,p->v,clamp(color->a,0,1));p->last=*color;return changed;
}
bool cp_tabs(cp_ui *u,uint64_t id,cp_rect r,const char *const *labels,size_t count,size_t *selected){
    if(!labels||!selected||!count||!valid(r)||count>1000000)return false;bool changed=false;cp_access_group group=cp_access_group_begin(u,id,CP_ACCESS_TABLIST,r,"",CP_ACCESS_SELECTION_CONTAINER|CP_ACCESS_SELECTION_REQUIRED);
    for(size_t i=0;i<count;i++){
        cp_rect tab={r.x+r.w*(float)i/(float)count,r.y,r.w/(float)count,r.h};cp_response response=cp_respond(u,sub(id,i+1),tab);
        if(response.clicked&&*selected!=i){*selected=i;changed=true;}
        cp_access_put(u,sub(id,i+1),CP_ACCESS_TAB,tab,labels[i],"",0,0,0,*selected==i?CP_ACCESS_SELECTED:0);
        if(response.focused){size_t next=*selected;if(u->input.right)next=(i+1)%count;if(u->input.left)next=(i+count-1)%count;if(next!=*selected){*selected=next;u->focus=cp_ui_id(u,sub(id,next+1));changed=true;}}
        if(response.hovered)cp_rounded(u->canvas,tab,4,u->theme.hover);
        text_inset(u,tab,labels[i],i==*selected?u->theme.accent:u->theme.muted);
        if(i==*selected)cp_fill_rect(u->canvas,(cp_rect){tab.x,tab.y+tab.h-2,tab.w,2},u->theme.accent);
    }
    cp_access_group_end(u,group);for(size_t i=0;i<count;i++){cp_access_flags(u,cp_ui_id(u,sub(id,i+1)),CP_ACCESS_SELECTED,*selected==i?CP_ACCESS_SELECTED:0);cp_access_set_position(u,cp_ui_id(u,sub(id,i+1)),count,i+1,0);}return changed;
}
bool cp_toggle_group(cp_ui *u,uint64_t id,cp_rect r,const char *const *labels,size_t count,bool *selected){
    if(!labels||!selected||!count||count>1000000)return false;bool changed=false;
    for(size_t i=0;i<count;i++)changed|=cp_toggle(u,sub(id,i+1),(cp_rect){r.x+r.w*(float)i/(float)count,r.y,r.w/(float)count-2,r.h},labels[i],selected+i);return changed;
}
bool cp_collapsible(cp_ui *u,uint64_t id,cp_rect header,const char *label,bool *open){
    if(!open)return false;cp_response response=cp_respond(u,id,header);
    if(response.clicked)*open=!*open;if(response.focused&&u->input.right)*open=true;if(response.focused&&u->input.left)*open=false;
    if(!u->disabled&&u->input.access_expand==response.id&&*open!=u->input.access_expanded){*open=u->input.access_expanded;u->repaint=true;}
    cp_access_put(u,id,CP_ACCESS_BUTTON,header,label,"",0,0,0,*open?CP_ACCESS_EXPANDED:CP_ACCESS_COLLAPSED);
    if(response.hovered)cp_rounded(u->canvas,header,4,u->theme.hover);
    cp_icon_draw(u->canvas,cp_icon_find(*open?"ChevronDown":"ChevronRight"),(cp_rect){header.x,header.y+(header.h-20)*0.5f,20,20},u->theme.text);
    header.x+=28;header.w-=28;cp_label(u,header,label,response.focused?u->theme.accent:u->theme.text);return *open;
}
bool cp_accordion(cp_ui *u,uint64_t id,cp_rect r,const char *const *labels,size_t n,int *open_item){
    if(!labels||!open_item||!n||n>1000000)return false;int before=*open_item;
    for(size_t i=0;i<n;i++){bool open=*open_item==(int)i,previous=open;cp_rect row={r.x,r.y+r.h*(float)i/(float)n,r.w,r.h/(float)n};cp_collapsible(u,sub(id,i+1),row,labels[i],&open);if(open!=previous)*open_item=open?(int)i:-1;}
    return before!=*open_item;
}
void cp_badge(cp_ui *u,cp_rect r,const char *s,cp_tone tone){uint32_t c=cp_tone_color(u,tone);cp_rounded(u->canvas,r,r.h*0.5f,alpha(c,0.16f));text_inset(u,r,s,c);}
void cp_alert(cp_ui *u,cp_rect r,const char *title,const char *body,cp_tone tone){
    uint32_t c=cp_tone_color(u,tone);cp_rounded(u->canvas,r,u->theme.radius,alpha(c,0.1f));cp_fill_rect(u->canvas,(cp_rect){r.x,r.y,3,r.h},c);
    text_inset(u,(cp_rect){r.x,r.y,r.w,fminf(32,r.h)},title,c);if(body&&r.h>32)text_inset(u,(cp_rect){r.x,r.y+32,r.w,r.h-32},body,u->theme.text);
}
void cp_kbd(cp_ui *u,cp_rect r,const char *label){cp_rounded(u->canvas,r,4,u->theme.border);cp_rounded(u->canvas,(cp_rect){r.x+1,r.y+1,r.w-2,r.h-3},3,u->theme.surface);text_inset(u,r,label,u->theme.muted);}
void cp_empty(cp_ui *u,cp_rect r,const char *title,const char *description){
    cp_icon_draw(u->canvas,cp_icon_find("Inbox"),(cp_rect){r.x+r.w*0.5f-20,r.y+r.h*0.5f-60,40,40},u->theme.muted);
    cp_label(u,(cp_rect){r.x+12,r.y+r.h*0.5f-12,r.w-24,28},title,u->theme.text);cp_label(u,(cp_rect){r.x+12,r.y+r.h*0.5f+20,r.w-24,28},description,u->theme.muted);
}
void cp_spinner(cp_ui *u,cp_rect r,cp_tone tone){
    float radius=fminf(r.w,r.h)*0.5f-2,cx=r.x+r.w*0.5f,cy=r.y+r.h*0.5f;if(radius<=0)return;
    float phase=u->time-floorf(u->time);uint32_t color=cp_tone_color(u,tone);
    for(int i=0;i<8;i++){float angle=i*0.7853981634f,fade=(i/8.0f-phase);fade-=floorf(fade);float c=cosf(angle),s=sinf(angle);
        cp_line(u->canvas,(cp_point){cx+c*radius*0.5f,cy+s*radius*0.5f},(cp_point){cx+c*radius,cy+s*radius},2,alpha(color,0.15f+0.85f*fade));}
    u->repaint=true;
}
void cp_skeleton(cp_ui *u,cp_rect r){cp_rounded(u->canvas,r,u->theme.radius,u->theme.surface);cp_rounded(u->canvas,r,u->theme.radius,alpha(u->theme.text,0.04f+0.04f*(sinf(u->time*3)+1)));u->repaint=true;}
void cp_separator(cp_ui *u,cp_rect r){cp_fill_rect(u->canvas,r,u->theme.border);}
bool cp_sidebar_item(cp_ui *u,uint64_t id,cp_rect r,const char *label,bool selected){
    cp_response response=cp_respond(u,id,r);if(selected||response.hovered)cp_rounded(u->canvas,r,u->theme.radius,selected?alpha(u->theme.accent,0.16f):u->theme.hover);
    cp_access_put(u,id,CP_ACCESS_LISTITEM,r,label,"",0,0,0,selected?CP_ACCESS_SELECTED:0);
    text_inset(u,r,label,selected?u->theme.accent:u->theme.text);return response.clicked;
}
void cp_avatar(cp_ui *u,cp_rect r,const char *initials,uint32_t background){cp_circle(u->canvas,(cp_point){r.x+r.w*0.5f,r.y+r.h*0.5f},fminf(r.w,r.h)*0.5f,background);text_inset(u,r,initials,u->theme.text);}
static bool same_date(cp_date a,cp_date b){return a.year==b.year&&a.month==b.month&&a.day==b.day;}
static bool calendar_impl(cp_ui *u,uint64_t id,cp_rect r,cp_date *month,cp_date *selected,cp_date start,cp_date end,bool ranged){
    if(!month||!selected||!valid(r)||r.w<140||r.h<140||!cp_date_month_days(month->year,month->month))return false;
    month->day=1;cp_rect previous={r.x,r.y,32,28},next={r.x+r.w-32,r.y,32,28};
    size_t before=cp_access_build_count(u);if(cp_button(u,sub(id,1),previous,"<"))*month=cp_date_add_months(*month,-1);
    cp_access_annotate_field(u,before,u->locale.previous_month,NULL,0);before=cp_access_build_count(u);
    if(cp_button(u,sub(id,2),next,">"))*month=cp_date_add_months(*month,1);
    cp_access_annotate_field(u,before,u->locale.next_month,NULL,0);
    char name[512];cp_locale_month_heading(&u->locale,month->year,month->month,name,sizeof name);cp_label(u,(cp_rect){r.x+44,r.y,r.w-88,28},name,u->theme.text);
    int first=u->locale.week_starts_on_sunday?6:0;float cell_w=r.w/7,cell_h=(r.h-56)/6;
    for(int i=0;i<7;i++)cp_label(u,(cp_rect){r.x+i*cell_w+6,r.y+28,cell_w,28},u->locale.weekdays[(i+first)%7],u->theme.muted);
    int offset=(cp_date_weekday(*month)-first+7)%7,count=cp_date_month_days(month->year,month->month);bool changed=false;
    for(int d=1;d<=count;d++){
        cp_date date={month->year,month->month,d};int at=offset+d-1;cp_rect cell={r.x+(at%7)*cell_w,r.y+56+(at/7)*cell_h,cell_w-2,cell_h-2};
        cp_response response=cp_respond(u,sub(id,(uint64_t)cp_date_days(date)+UINT64_C(1000000)),cell);
        char accessible_date[11];cp_date_format(date,accessible_date);cp_access_put(u,sub(id,(uint64_t)cp_date_days(date)+UINT64_C(1000000)),CP_ACCESS_BUTTON,cell,accessible_date,"",0,0,0,same_date(*selected,date)?CP_ACCESS_SELECTED:0);
        if(response.clicked){changed=ranged||!same_date(*selected,date);*selected=date;}
        bool in_range=ranged&&cp_date_days(date)>=cp_date_days(start)&&cp_date_days(date)<=cp_date_days(end);
        if(same_date(*selected,date)||in_range)cp_rounded(u->canvas,cell,4,same_date(*selected,date)?u->theme.accent:alpha(u->theme.accent,0.2f));
        else if(response.hovered)cp_rounded(u->canvas,cell,4,u->theme.hover);
        char number[8];snprintf(number,sizeof number,"%d",d);text_inset(u,cell,number,same_date(*selected,date)?u->theme.background:u->theme.text);
        if(response.focused){int delta=(u->input.right?1:0)-(u->input.left?1:0)+(u->input.down_key?7:0)-(u->input.up?7:0);
            if(delta){*selected=cp_date_add_days(date,delta);*month=(cp_date){selected->year,selected->month,1};u->focus=cp_ui_id(u,sub(id,(uint64_t)cp_date_days(*selected)+UINT64_C(1000000)));u->focus_seen=true;u->repaint=true;return true;}}
    }return changed;
}
bool cp_calendar(cp_ui *u,uint64_t id,cp_rect r,cp_date *month,cp_date *selected){return calendar_impl(u,id,r,month,selected,(cp_date){1,1,1},(cp_date){1,1,1},false);}
bool cp_calendar_range(cp_ui *u,uint64_t id,cp_rect r,cp_date *month,cp_date *start,cp_date *end,bool *choosing){
    if(!start||!end||!choosing)return false;cp_date clicked=*choosing?*end:*start;
    if(!calendar_impl(u,id,r,month,&clicked,*start,*end,true))return false;
    if(!*choosing){*start=*end=clicked;*choosing=true;}else{*end=clicked;if(cp_date_days(*end)<cp_date_days(*start)){cp_date swap=*start;*start=*end;*end=swap;}*choosing=false;}return true;
}
