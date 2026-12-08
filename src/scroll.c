#include "c_port_widgets.h"
#include "c_port_draw.h"
#include "c_port_access.h"
#include "c_port_touch.h"
#include "c_port_scene.h"
#include "c_port_style.h"
#include "control_visual.h"
#include "scroll_glide.h"
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif
#include <math.h>
#include <stdlib.h>
#include <string.h>
typedef struct {
    float grab,maximum,offset,from,to,last_offset,last_active;
    cp_wheel_glide glide;
    bool ready,end,reveal,has_active;
} scroll_state;
typedef struct {uint64_t id,scope;cp_rect rect;cp_irect clip;float maximum,offset;bool horizontal,disabled;} scroll_hit;
typedef struct {scroll_hit *hits;size_t count,capacity;} hit_list;
typedef struct {
    hit_list previous,current;cp_inertia inertia;uint64_t prepared_frame,touch_target,pending_target;
    uint64_t gesture_id[2];float gesture_time[2];bool gesture_valid[2];
    float pending_delta;bool horizontal,axis_locked,pending_release;
} scroll_store;
static float clamp(float x,float low,float high){return fminf(high,fmaxf(low,x));}
static uint64_t sub(uint64_t id,uint64_t slot){uint64_t result=cp_id_u64(id,slot);return result?result:1;}
static float glide_ease(float t,float v){t=clamp(t,0.0f,1.0f);return t*(v+t*t*((10.0f-6.0f*v)+t*((8.0f*v-15.0f)+t*(6.0f-3.0f*v))));}
static float glide_slope(float t,float v){t=clamp(t,0.0f,1.0f);return v+t*t*(3.0f*(10.0f-6.0f*v)+t*(4.0f*(8.0f*v-15.0f)+t*5.0f*(6.0f-3.0f*v)));}
static float glide_left(const cp_wheel_glide *g){return g->dur>0.0f?g->dist*(1.0f-glide_ease(g->elapsed/g->dur,g->start)):0.0f;}
static float glide_speed(const cp_wheel_glide *g){return g->dur>0.0f?g->dist*glide_slope(g->elapsed/g->dur,g->start)/g->dur:0.0f;}
void cp_wheel_glide_stop(cp_wheel_glide *g){if(!g)return;g->active=false;g->has_since=false;g->carried=0.0f;}
void cp_wheel_glide_settle(cp_wheel_glide *g){if(g)*g=(cp_wheel_glide){0};}
bool cp_wheel_is_notch(float wheel){return fabsf(wheel-roundf(wheel))<1e-4f;}
bool cp_wheel_should_settle(const cp_ui *u){return u&&(u->input.pressed||u->input.secondary_pressed||u->input.middle_pressed);}
void cp_wheel_glide_notch(cp_wheel_glide *g,float delta,float at,float now,float dt){
    if(!g)return;
    const float GLIDE=0.125f,START=2.5f,RUN=0.4f,RESUME=0.5f,TAIL=0.15f;
    int dir=delta>0.0f?1:-1;
    float since=(at>0.0f&&now>=at)?fminf(now-at,fmaxf(dt,0.0f)):0.0f;
    float notch_t=at>0.0f?at:now;
    float pause=-1.0f;
    if(g->has_notch&&g->last_notch_dir==dir&&notch_t>=g->last_notch_time&&(notch_t-g->last_notch_time)<=RUN)pause=notch_t-g->last_notch_time;
    g->has_notch=true;g->last_notch_dir=dir;g->last_notch_time=notch_t;
    float left=0.0f,ran=pause>=0.0f?pause:0.0f,carried=0.0f,speed=0.0f;bool have_speed=pause>=0.0f;
    if(g->active&&g->dist*delta>0.0f){
        float step=fmaxf((g->has_since?g->since:fmaxf(dt,0.0f))-since,0.0f);
        g->has_since=false;
        float before=glide_left(g);
        g->elapsed=fminf(g->elapsed+step,g->dur);
        carried=before-glide_left(g)+g->carried;
        g->carried=0.0f;
        if(g->elapsed<g->dur){left=glide_left(g);ran=g->elapsed;speed=glide_speed(g);have_speed=true;}
    }
    float longest=pause>=0.0f?fmaxf(2.0f*pause,TAIL):1e9f;
    float dist=left+delta,dur=fminf(GLIDE+ran,longest);
    if(!(dur>0.0f)||fabsf(dist)<1e-6f){cp_wheel_glide_stop(g);g->carried=carried;return;}
    float start=have_speed?clamp(speed*dur/dist,RESUME,START):START;
    g->dist=dist;g->dur=dur;g->elapsed=0.0f;g->start=start;g->since=since;g->has_since=(at>0.0f);g->carried=carried;g->active=true;
}
float cp_wheel_glide_step(cp_wheel_glide *g,float dt){
    if(!g)return 0.0f;
    if(!g->active||!(g->dur>0.0f)){float c=g->carried;g->carried=0.0f;return c;}
    float before=glide_left(g);
    float step=g->has_since?g->since:fmaxf(dt,0.0f);
    g->has_since=false;
    g->elapsed=fminf(g->elapsed+step,g->dur);
    float moved=before-glide_left(g)+g->carried;
    g->carried=0.0f;
    if(g->elapsed>=g->dur)g->active=false;
    return moved;
}
bool cp_wheel_glide_advance(cp_wheel_glide *g,cp_ui *u,float *offset,float maximum){
    if(!g||!u||!offset||(!g->active&&g->carried==0.0f))return false;
    if(u->theme.motion<=0.0f||maximum<=0.0f){cp_wheel_glide_stop(g);return false;}
    bool moved=false;
    if(u->dt>0.0f||g->has_since||g->carried!=0.0f){
        float d=cp_wheel_glide_step(g,u->dt),next=clamp(*offset+d,0.0f,maximum);
        if(next!=*offset){*offset=next;moved=true;u->repaint=true;}
        if((d>0.0f&&*offset>=maximum)||(d<0.0f&&*offset<=0.0f))cp_wheel_glide_stop(g);
    }
    if(g->active)u->repaint=true;
    return moved;
}
float cp_wheel_step_px(cp_ui *u,float viewport,bool horizontal,bool smooth_wheel){
    if(!(smooth_wheel&&u&&u->native_window))return 40.0f;
    float lines=3.0f;
#ifdef _WIN32
    UINT val=3;
    if(SystemParametersInfoW(horizontal?SPI_GETWHEELSCROLLCHARS:SPI_GETWHEELSCROLLLINES,0,&val,0)){
        if(val==UINT_MAX)return fmaxf(viewport*0.875f,1.0f);
        lines=(float)val;
    }
#else
    (void)viewport;
#endif
    float unit=horizontal?u->theme.font_size*0.5f:roundf(u->theme.font_size*1.43f);
    return lines*fmaxf(unit,1.0f);
}
static scroll_state *state(cp_ui *u,uint64_t id){return cp_local(u,sub(id,UINT64_C(0x7363726f6c6c7374)),sizeof(scroll_state),NULL,NULL,NULL);}
static scroll_store *store(cp_ui *u){if(!u->scroll_store)u->scroll_store=calloc(1,sizeof(scroll_store));if(!u->scroll_store)u->failed=true;return u->scroll_store;}
void cp_scroll_dispose(cp_ui *u){if(u&&u->scroll_store){scroll_store *s=u->scroll_store;free(s->previous.hits);free(s->current.hits);free(s);u->scroll_store=NULL;}}
void cp_scroll_finish(cp_ui *u){scroll_store *s=u->scroll_store;if(s){
    if(s->pending_release){cp_inertia_release(&s->inertia,u->time);s->pending_release=false;s->touch_target=0;s->axis_locked=false;}
    uint64_t target=s->inertia.fling_id;bool alive=false;for(size_t i=0;i<s->current.count;i++)if(s->current.hits[i].id==target&&!s->current.hits[i].disabled&&(!u->modal_id||s->current.hits[i].scope==u->modal_id))alive=true;
    if(target&&!alive)cp_inertia_stop(&s->inertia,target);if(s->inertia.fling_id)u->repaint=true;
    hit_list swap=s->previous;s->previous=s->current;s->current=swap;s->current.count=0;
}}
static bool point_at(cp_ui *u,const scroll_hit *h,float x,float y){float scale=u->canvas->scale;return !h->disabled&&(!u->modal_id||u->modal_id==h->scope)&&x>=h->rect.x&&x<h->rect.x+h->rect.w&&y>=h->rect.y&&y<h->rect.y+h->rect.h&&x*scale>=h->clip.x0&&x*scale<h->clip.x1&&y*scale>=h->clip.y0&&y*scale<h->clip.y1;}
static bool gesture_active(const cp_ui *u,const scroll_store *s,int axis){
    return s->gesture_valid[axis]&&u->time>0.0f&&u->time>=s->gesture_time[axis]&&(u->time-s->gesture_time[axis])<0.3f;
}
static uint64_t route(cp_ui *u,scroll_store *s,bool horizontal,float wheel){
    int axis=horizontal?1:0;
    if(wheel!=0.0f&&gesture_active(u,s,axis)){
        for(size_t i=s->previous.count;i>0;i--){const scroll_hit *h=s->previous.hits+i-1;
            if(h->id==s->gesture_id[axis]&&h->horizontal==horizontal&&point_at(u,h,u->input.mouse_x,u->input.mouse_y))return h->id;
        }
    }
    for(size_t i=s->previous.count;i>0;i--){const scroll_hit *h=s->previous.hits+i-1;
        if(h->horizontal==horizontal&&point_at(u,h,u->input.mouse_x,u->input.mouse_y)&&((wheel>0&&h->offset>0)||(wheel<0&&h->offset<h->maximum)))return h->id;
    }return 0;
}
static uint64_t touch_route(cp_ui *u,scroll_store *s,bool horizontal,float delta){for(size_t i=s->previous.count;i>0;i--){const scroll_hit *h=s->previous.hits+i-1;if(h->horizontal==horizontal&&point_at(u,h,u->input.touch_start_x,u->input.touch_start_y)&&h->maximum>0&&((delta<0&&h->offset>0)||(delta>0&&h->offset<h->maximum)||delta==0))return h->id;}return 0;}
bool cp_scroll_touch_catch(cp_ui *u){scroll_store *s=u?u->scroll_store:NULL;if(!s)return false;bool caught=cp_inertia_catch(&s->inertia);s->touch_target=s->pending_target=0;s->pending_delta=0;s->axis_locked=false;s->pending_release=false;return caught;}
void cp_scroll_prepare(cp_ui *u){
    scroll_store *s=u?u->scroll_store:NULL;if(!s||s->prepared_frame==u->frame)return;s->prepared_frame=u->frame;s->pending_target=0;s->pending_delta=0;
    if(cp_wheel_should_settle(u)||u->input.touch_started){s->gesture_valid[0]=s->gesture_valid[1]=false;}
    if(u->input.touch_started){bool caught=cp_scroll_touch_catch(u);u->input.touch_caught|=caught;}
    if((u->input.pressed&&!u->input.touch)||u->input.wheel||u->input.wheel_x||u->input.scroll_px_x||u->input.scroll_px_y||u->input.touch_cancelled||(u->input.cancel&&!u->input.touch))cp_scroll_touch_catch(u);
    s->pending_release=u->input.touch_ended&&!u->input.touch_cancelled;
    if(u->input.touch_scroll){
        u->input.cancel=true;u->active=0;
        if(!s->axis_locked){uint64_t vertical=touch_route(u,s,false,u->input.touch_scroll_y),horizontal=touch_route(u,s,true,u->input.touch_scroll_x);s->horizontal=horizontal&&(fabsf(u->input.touch_scroll_x)>fabsf(u->input.touch_scroll_y)||!vertical);s->touch_target=s->horizontal?horizontal:vertical;s->axis_locked=s->touch_target!=0;}
        s->pending_target=s->touch_target;s->pending_delta=s->horizontal?u->input.touch_scroll_x:u->input.touch_scroll_y;
    }else if(s->inertia.fling_id){uint64_t id=0;float delta=0;if(cp_inertia_step(&s->inertia,u->dt,&id,&delta)){s->pending_target=id;s->pending_delta=delta;if(s->inertia.fling_id)u->repaint=true;}}
    if(u->input.touch_cancelled){s->pending_release=false;s->touch_target=0;s->axis_locked=false;}
}
static bool remember(cp_ui *u,scroll_store *s,scroll_hit hit){
    if(s->current.count==s->current.capacity){size_t next=s->current.capacity?s->current.capacity*2:16;if(next<s->current.capacity||next>SIZE_MAX/sizeof hit){u->failed=true;return false;}scroll_hit *p=realloc(s->current.hits,next*sizeof hit);if(!p){u->failed=true;return false;}s->current.hits=p;s->current.capacity=next;}
    s->current.hits[s->current.count++]=hit;return true;
}
bool cp_scroll_at_end(cp_ui *u,uint64_t id){scroll_state *s=state(u,id);return !s||!s->ready||s->maximum-s->offset<=1;}
void cp_scroll_to_end(cp_ui *u,uint64_t id){scroll_state *s=state(u,id);if(s)s->end=true;}
void cp_scroll_reveal(cp_ui *u,uint64_t id,float from,float to){if(!isfinite(from)||!isfinite(to)||to<from)return;scroll_state *s=state(u,id);if(s){s->from=from;s->to=to;s->reveal=true;}}
cp_scroll_token cp_scroll_begin(cp_ui *u,uint64_t id,cp_rect r,float content,float *offset){return cp_scroll_begin_ex(u,id,r,content,offset,(cp_scroll_options){.smooth_wheel=(u&&u->native_window!=NULL)});}
cp_scroll_token cp_scroll_begin_ex(cp_ui *u,uint64_t id,cp_rect r,float content,float *offset,cp_scroll_options options){
    cp_scroll_token token={u->canvas->clip,0,false,NULL,{0},0,0,false};float viewport=options.horizontal?r.w:r.h;
    if(!offset||!isfinite(*offset)||!isfinite(content)||!isfinite(r.x)||!isfinite(r.y)||!isfinite(r.w)||!isfinite(r.h)||r.w<=0||r.h<=0)return token;
    scroll_state *s=state(u,id);scroll_store *manager=store(u);if(!s||!manager)return token;cp_scroll_prepare(u);
    float maximum=fmaxf(content-viewport,0);bool end=s->ready&&s->maximum-s->offset<=1;
    if(s->end||(options.sticky&&end)){*offset=maximum;cp_wheel_glide_settle(&s->glide);}else *offset=clamp(*offset,0,maximum);s->end=false;
    if(s->reveal){if(s->from<*offset)*offset=s->from;else if(s->to>*offset+viewport)*offset=fminf(s->from,s->to-viewport);*offset=clamp(*offset,0,maximum);s->reveal=false;cp_wheel_glide_settle(&s->glide);}
    if(cp_wheel_should_settle(u))cp_wheel_glide_settle(&s->glide);
    int axis=options.horizontal?1:0;
    float *wheel=options.horizontal?&u->input.wheel_x:&u->input.wheel;if(options.horizontal&&!*wheel&&u->input.shift)wheel=&u->input.wheel;
    uint64_t resolved=cp_ui_id(u,id),target=route(u,manager,options.horizontal,*wheel);
    bool locked=gesture_active(u,manager,axis)&&manager->gesture_id[axis]==resolved;
    bool eligible=!u->disabled&&(!u->modal_id||u->popup_scope==u->modal_id);
    bool scrolled_now=false;
    if(manager->pending_target==resolved){
        cp_wheel_glide_settle(&s->glide);float delta=manager->pending_delta,old=*offset;if(eligible)*offset=clamp(old+delta,0,maximum);
        if(eligible&&u->input.touch_scroll&&*offset!=old)cp_inertia_drag(&manager->inertia,resolved,*offset-old,u->time);
        if(!eligible||*offset-old!=delta){cp_inertia_stop(&manager->inertia,resolved);if(u->input.touch_scroll)cp_inertia_catch(&manager->inertia);}
        if(*offset!=old){u->repaint=true;scrolled_now=true;}if(options.horizontal)u->input.touch_scroll_x=0;else u->input.touch_scroll_y=0;manager->pending_target=0;manager->pending_delta=0;
    }
    if(eligible&&*wheel&&cp_hit(u,r)&&((target&&target==resolved)||(!target&&!manager->previous.count))){
        float step_px=cp_wheel_step_px(u,viewport,options.horizontal,options.smooth_wheel);
        float delta=-(*wheel)*step_px;
        bool moved_or_gliding=false;
        if(options.smooth_wheel&&cp_wheel_is_notch(*wheel)&&u->theme.motion>0){
            if((delta<0.0f&&*offset>0.0f)||(delta>0.0f&&*offset<maximum)||s->glide.active){
                cp_wheel_glide_notch(&s->glide,delta,u->input.wheel_time,u->time,u->dt);
                *wheel=0;u->repaint=true;scrolled_now=true;moved_or_gliding=true;
            }
        }else{
            float next=clamp(*offset+delta,0,maximum);if(next!=*offset){*offset=next;*wheel=0;u->repaint=true;scrolled_now=true;moved_or_gliding=true;}
        }
        if(moved_or_gliding&&u->time>0.0f){manager->gesture_id[axis]=resolved;manager->gesture_time[axis]=u->time;manager->gesture_valid[axis]=true;}
        else if(locked){*wheel=0;manager->gesture_time[axis]=u->time;}
    }
    float *px=options.horizontal?&u->input.scroll_px_x:&u->input.scroll_px_y;
    if(options.horizontal&&!*px&&u->input.shift)px=&u->input.scroll_px_y;
    uint64_t px_target=(*px!=0.0f)?route(u,manager,options.horizontal,-(*px)):0;
    if(eligible&&*px!=0.0f&&cp_hit(u,r)&&((px_target&&px_target==resolved)||(!px_target&&!manager->previous.count))){
        cp_wheel_glide_settle(&s->glide);
        float next=clamp(*offset+*px,0.0f,maximum);
        if(next!=*offset){*offset=next;*px=0.0f;u->repaint=true;scrolled_now=true;if(u->time>0.0f){manager->gesture_id[axis]=resolved;manager->gesture_time[axis]=u->time;manager->gesture_valid[axis]=true;}}
        else if(locked){*px=0.0f;manager->gesture_time[axis]=u->time;}
    }
    if(eligible){if(cp_wheel_glide_advance(&s->glide,u,offset,maximum))scrolled_now=true;}
    else cp_wheel_glide_settle(&s->glide);
    if(!s->ready)s->last_offset=*offset;
    if(*offset!=s->last_offset)scrolled_now=true;
    if(maximum>0&&!options.hide_bar){
        const float BAR=6.0f,BAR_WIDE=10.0f,BAR_INSET=2.0f,BAR_MIN=24.0f,HIDE_DELAY=0.6f;
        float track_len=fmaxf(viewport-2.0f*BAR_INSET,1.0f);
        float thumb=fminf(track_len,fmaxf(BAR_MIN,track_len*viewport/content));
        cp_rect edge=options.horizontal?(cp_rect){r.x,r.y+r.h-(BAR_WIDE+2.0f*BAR_INSET),r.w,BAR_WIDE+2.0f*BAR_INSET}:(cp_rect){r.x+r.w-(BAR_WIDE+2.0f*BAR_INSET),r.y,BAR_WIDE+2.0f*BAR_INSET,r.h};
        cp_response response=cp_respond_ex(u,sub(id,0x7363726f6c6c),edge,false);
        float mouse=options.horizontal?u->input.mouse_x:u->input.mouse_y,origin=(options.horizontal?r.x:r.y)+BAR_INSET;
        float start=origin+(track_len-thumb)*(*offset/maximum);
        if(u->input.pressed&&u->active==response.id){s->grab=mouse>=start&&mouse<start+thumb?mouse-start:thumb*.5f;cp_wheel_glide_settle(&s->glide);}
        if(!u->disabled&&u->active==response.id&&(u->input.down||u->input.released)&&!u->input.cancel&&track_len>thumb){*offset=clamp((mouse-origin-s->grab)/(track_len-thumb),0,1)*maximum;cp_wheel_glide_settle(&s->glide);scrolled_now=true;}
        if(response.focused){bool ahead=options.horizontal?u->input.right:u->input.down_key,back=options.horizontal?u->input.left:u->input.up;if(ahead){*offset=clamp(*offset+40,0,maximum);scrolled_now=true;}if(back){*offset=clamp(*offset-40,0,maximum);scrolled_now=true;}if(u->input.home){*offset=0;scrolled_now=true;}if(u->input.end){*offset=maximum;scrolled_now=true;}}
        if(!u->disabled&&u->input.access_setvalue==response.id&&isfinite(u->input.access_number)){*offset=clamp((float)u->input.access_number,0,maximum);cp_wheel_glide_settle(&s->glide);scrolled_now=true;}
        cp_access_put(u,sub(id,0x7363726f6c6c),CP_ACCESS_SLIDER,edge,options.horizontal?"Horizontal scroll":"Vertical scroll","",*offset,0,maximum,CP_ACCESS_DRAGGABLE);
        bool over_area=eligible&&!u->input.touch&&cp_hit(u,r);
        bool on_edge=eligible&&!u->input.touch&&(response.hovered||u->active==response.id);
        if(over_area||u->active==response.id||scrolled_now||s->glide.active){s->last_active=u->time;s->has_active=true;}
        bool lingers=s->has_active&&u->time>=s->last_active&&(u->time-s->last_active)<HIDE_DELAY;
        bool shown=over_area||(u->active==response.id)||lingers;
        if(lingers&&!over_area&&u->active!=response.id&&u->theme.motion>0.0f){
            float rem=HIDE_DELAY-(u->time-s->last_active);
            if(rem>0.0f)cp_repaint_after(u,rem);
        }
        float bar_alpha=cp_animate_value(u,sub(id,UINT64_C(0x73636261)),shown?1.0f:0.0f,cp_motion_make(u->theme.motion));
        float bar_hover=cp_animate_value(u,sub(id,UINT64_C(0x73636277)),on_edge?1.0f:0.0f,cp_motion_make(u->theme.motion));
        if(bar_alpha>0.001f){
            float thick=BAR+(BAR_WIDE-BAR)*bar_hover;
            float a=(0.30f+0.20f*bar_hover)*bar_alpha;
            start=origin+(track_len-thumb)*(*offset/maximum);
            token.bar_rect=options.horizontal?(cp_rect){start,r.y+r.h-BAR_INSET-thick,thumb,thick}:(cp_rect){r.x+r.w-BAR_INSET-thick,start,thick,thumb};
            token.bar_radius=thick*0.5f;
            token.bar_color=cp_control_alpha(u->theme.text,a);
            token.draw_bar=true;
        }
    }
    remember(u,manager,(scroll_hit){resolved,u->popup_scope,r,u->canvas->clip,maximum,*offset,options.horizontal,u->disabled});
    s->last_offset=*offset;s->maximum=maximum;s->offset=*offset;s->ready=true;
    if((options.gutter||(maximum>0&&!options.overlay_bar))&&!options.hide_bar){if(options.horizontal)r.h=fmaxf(0,r.h-12);else r.w=fmaxf(0,r.w-12);}
    float drawn_offset=(maximum>0.0f&&u->canvas->scale>0.0f)?clamp(roundf(*offset*u->canvas->scale)/u->canvas->scale,0.0f,maximum):*offset;
    token.previous_clip=cp_clip_push(u->canvas,r);token.offset=drawn_offset;token.open=true;token.cache_token=maximum>0?cp_scene_scroll_begin(u->canvas,resolved,r,options.horizontal?drawn_offset:0,options.horizontal?0:drawn_offset):NULL;return token;
}
void cp_scroll_end(cp_ui *u,cp_scroll_token token){if(token.open){cp_scene_scroll_end(u->canvas,token.cache_token);cp_clip_pop(u->canvas,token.previous_clip);if(token.draw_bar)cp_rounded(u->canvas,token.bar_rect,token.bar_radius,token.bar_color);}}
