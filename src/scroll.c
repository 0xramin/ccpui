#include "c_port_widgets.h"
#include "c_port_draw.h"
#include "c_port_access.h"
#include "c_port_touch.h"
#include "c_port_scene.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
typedef struct {float grab,maximum,offset,from,to;bool ready,end,reveal;} scroll_state;
typedef struct {uint64_t id,scope;cp_rect rect;cp_irect clip;float maximum,offset;bool horizontal,disabled;} scroll_hit;
typedef struct {scroll_hit *hits;size_t count,capacity;} hit_list;
typedef struct {hit_list previous,current;cp_inertia inertia;uint64_t prepared_frame,touch_target,pending_target;float pending_delta;bool horizontal,axis_locked,pending_release;} scroll_store;
static float clamp(float x,float low,float high){return fminf(high,fmaxf(low,x));}
static uint64_t sub(uint64_t id,uint64_t slot){uint64_t result=cp_id_u64(id,slot);return result?result:1;}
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
static uint64_t route(cp_ui *u,scroll_store *s,bool horizontal,float wheel){
    for(size_t i=s->previous.count;i>0;i--){const scroll_hit *h=s->previous.hits+i-1;
        if(h->horizontal==horizontal&&point_at(u,h,u->input.mouse_x,u->input.mouse_y)&&((wheel>0&&h->offset>0)||(wheel<0&&h->offset<h->maximum)))return h->id;
    }return 0;
}
static uint64_t touch_route(cp_ui *u,scroll_store *s,bool horizontal,float delta){for(size_t i=s->previous.count;i>0;i--){const scroll_hit *h=s->previous.hits+i-1;if(h->horizontal==horizontal&&point_at(u,h,u->input.touch_start_x,u->input.touch_start_y)&&h->maximum>0&&((delta<0&&h->offset>0)||(delta>0&&h->offset<h->maximum)||delta==0))return h->id;}return 0;}
bool cp_scroll_touch_catch(cp_ui *u){scroll_store *s=u?u->scroll_store:NULL;if(!s)return false;bool caught=cp_inertia_catch(&s->inertia);s->touch_target=s->pending_target=0;s->pending_delta=0;s->axis_locked=false;s->pending_release=false;return caught;}
void cp_scroll_prepare(cp_ui *u){
    scroll_store *s=u?u->scroll_store:NULL;if(!s||s->prepared_frame==u->frame)return;s->prepared_frame=u->frame;s->pending_target=0;s->pending_delta=0;
    if(u->input.touch_started){bool caught=cp_scroll_touch_catch(u);u->input.touch_caught|=caught;}
    if((u->input.pressed&&!u->input.touch)||u->input.wheel||u->input.wheel_x||u->input.touch_cancelled||(u->input.cancel&&!u->input.touch))cp_scroll_touch_catch(u);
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
cp_scroll_token cp_scroll_begin(cp_ui *u,uint64_t id,cp_rect r,float content,float *offset){return cp_scroll_begin_ex(u,id,r,content,offset,(cp_scroll_options){0});}
cp_scroll_token cp_scroll_begin_ex(cp_ui *u,uint64_t id,cp_rect r,float content,float *offset,cp_scroll_options options){
    cp_scroll_token token={u->canvas->clip,0,false};float viewport=options.horizontal?r.w:r.h;
    if(!offset||!isfinite(*offset)||!isfinite(content)||!isfinite(r.x)||!isfinite(r.y)||!isfinite(r.w)||!isfinite(r.h)||r.w<=0||r.h<=0)return token;
    scroll_state *s=state(u,id);scroll_store *manager=store(u);if(!s||!manager)return token;cp_scroll_prepare(u);
    float maximum=fmaxf(content-viewport,0);bool end=s->ready&&s->maximum-s->offset<=1;
    if(s->end||(options.sticky&&end))*offset=maximum;else *offset=clamp(*offset,0,maximum);s->end=false;
    if(s->reveal){if(s->from<*offset)*offset=s->from;else if(s->to>*offset+viewport)*offset=fminf(s->from,s->to-viewport);*offset=clamp(*offset,0,maximum);s->reveal=false;}
    float *wheel=options.horizontal?&u->input.wheel_x:&u->input.wheel;if(options.horizontal&&!*wheel&&u->input.shift)wheel=&u->input.wheel;
    uint64_t resolved=cp_ui_id(u,id),target=route(u,manager,options.horizontal,*wheel);
    bool eligible=!u->disabled&&(!u->modal_id||u->popup_scope==u->modal_id);
    if(manager->pending_target==resolved){
        float delta=manager->pending_delta,old=*offset;if(eligible)*offset=clamp(old+delta,0,maximum);
        if(eligible&&u->input.touch_scroll&&*offset!=old)cp_inertia_drag(&manager->inertia,resolved,*offset-old,u->time);
        if(!eligible||*offset-old!=delta){cp_inertia_stop(&manager->inertia,resolved);if(u->input.touch_scroll)cp_inertia_catch(&manager->inertia);}
        if(*offset!=old)u->repaint=true;if(options.horizontal)u->input.touch_scroll_x=0;else u->input.touch_scroll_y=0;manager->pending_target=0;manager->pending_delta=0;
    }
    if(eligible&&*wheel&&cp_hit(u,r)&&((target&&target==resolved)||(!target&&!manager->previous.count))){float next=clamp(*offset-*wheel*40,0,maximum);if(next!=*offset){*offset=next;*wheel=0;u->repaint=true;}}
    if(maximum>0&&!options.hide_bar){
        float thumb=fminf(viewport,fmaxf(20,viewport*viewport/content));cp_rect track=options.horizontal?(cp_rect){r.x,r.y+r.h-10,viewport,10}:(cp_rect){r.x+r.w-10,r.y,10,viewport};
        cp_response response=cp_respond(u,sub(id,0x7363726f6c6c),track);float mouse=options.horizontal?u->input.mouse_x:u->input.mouse_y,origin=options.horizontal?r.x:r.y;
        float start=origin+(viewport-thumb)*(*offset/maximum);
        if(u->input.pressed&&u->active==response.id)s->grab=mouse>=start&&mouse<start+thumb?mouse-start:thumb*.5f;
        if(!u->disabled&&u->active==response.id&&(u->input.down||u->input.released)&&!u->input.cancel&&viewport>thumb)*offset=clamp((mouse-origin-s->grab)/(viewport-thumb),0,1)*maximum;
        if(response.focused){bool ahead=options.horizontal?u->input.right:u->input.down_key,back=options.horizontal?u->input.left:u->input.up;if(ahead)*offset=clamp(*offset+40,0,maximum);if(back)*offset=clamp(*offset-40,0,maximum);if(u->input.home)*offset=0;if(u->input.end)*offset=maximum;

        }
        if(!u->disabled&&u->input.access_setvalue==response.id&&isfinite(u->input.access_number))*offset=clamp((float)u->input.access_number,0,maximum);
        cp_access_put(u,sub(id,0x7363726f6c6c),CP_ACCESS_SLIDER,track,options.horizontal?"Horizontal scroll":"Vertical scroll","",*offset,0,maximum,0);
        start=origin+(viewport-thumb)*(*offset/maximum);cp_rounded(u->canvas,track,5,u->theme.surface);cp_rect bar=options.horizontal?(cp_rect){start,track.y+2,thumb,6}:(cp_rect){track.x+2,start,6,thumb};cp_rounded(u->canvas,bar,3,response.pressed?u->theme.accent:u->theme.border);
    }
    remember(u,manager,(scroll_hit){resolved,u->popup_scope,r,u->canvas->clip,maximum,*offset,options.horizontal,u->disabled});
    s->maximum=maximum;s->offset=*offset;s->ready=true;
    if(maximum>0&&!options.hide_bar){if(options.horizontal)r.h=fmaxf(0,r.h-12);else r.w=fmaxf(0,r.w-12);}
    token.previous_clip=cp_clip_push(u->canvas,r);token.offset=*offset;token.open=true;token.cache_token=maximum>0?cp_scene_scroll_begin(u->canvas,resolved,r,options.horizontal?*offset:0,options.horizontal?0:*offset):NULL;return token;
}
void cp_scroll_end(cp_ui *u,cp_scroll_token token){if(token.open){cp_scene_scroll_end(u->canvas,token.cache_token);cp_clip_pop(u->canvas,token.previous_clip);}}
