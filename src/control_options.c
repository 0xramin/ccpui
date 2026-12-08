/* CPUI checkbox, slider, toggle and number semantics adapted to C11. */
#include "c_port_control_options.h"
#include "c_port_access.h"
#include "c_port_draw.h"
#include "c_port_edit.h"
#include "c_port_effects.h"
#include "control_visual.h"
#include <math.h>
#include <float.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <errno.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <locale.h>
#endif
static float clampf(float x,float a,float b){return fminf(b,fmaxf(a,x));}
static bool rect_valid(cp_rect r){return isfinite(r.x)&&isfinite(r.y)&&isfinite(r.w)&&isfinite(r.h)&&r.w>0&&r.h>0;}
static uint64_t sub(uint64_t id,uint64_t key){uint64_t result=cp_id_u64(id,key);return result?result:1;}
uint32_t cp_control_mix(uint32_t a,uint32_t b,float t){cp_color x={(a>>16&255)/255.f,(a>>8&255)/255.f,(a&255)/255.f,(a>>24)/255.f},y={(b>>16&255)/255.f,(b>>8&255)/255.f,(b&255)/255.f,(b>>24)/255.f};return cp_color_argb(cp_color_mix(x,y,t));}
uint32_t cp_control_alpha(uint32_t c,float a){return(c&0xffffff)|((uint32_t)roundf((c>>24)*clampf(a,0,1))<<24);}
void cp_control_text(cp_ui *u,cp_canvas *c,cp_rect r,const char *text,float size,uint32_t color){if(u->text_backend&&text&&*text&&r.w>0&&r.h>0){cp_irect clip=cp_clip_push(c,r);u->text_backend(u->text_user,c,r,text,size,color,true);cp_clip_pop(c,clip);}}
void cp_control_text_aligned(cp_ui *u,cp_canvas *c,cp_rect r,const char *text,float size,uint32_t color,int align){
    if(!u->text_backend||!text||!*text||r.w<=0||r.h<=0)return;
    cp_irect clip=cp_clip_push(c,r);
    if(align){float w=u->text_backend(u->text_user,c,(cp_rect){0,0,100000,r.h},text,size,color,false);float gap=fmaxf(0.0f,r.w-w);if(align==1)r.x+=gap*0.5f;else if(align==2)r.x+=gap;r.w=fmaxf(r.w-(align==1?gap*0.5f:gap),1.0f);}
    u->text_backend(u->text_user,c,r,text,size,color,true);cp_clip_pop(c,clip);
}
void cp_control_stroke(cp_canvas *c,cp_rect r,float radius,float width,uint32_t color){cp_stroke outline[8];cp_stroke_rounded(r,fmaxf(0,radius),outline);cp_stroke_draw(c,outline,8,width,color);}
float cp_snap_line_width(float width,float scale){
    if(width>0.0f&&scale>0.0f){float p=floorf(width*scale+0.001f);return (p<1.0f?1.0f:p)/scale;}
    return width;
}
cp_rect cp_snap_rect(cp_rect r,float scale){
    if(!(scale>0.0f)||!rect_valid(r))return r;
    float x0=floorf(r.x*scale+0.5f)/scale,y0=floorf(r.y*scale+0.5f)/scale;
    float x1=floorf((r.x+r.w)*scale+0.5f)/scale,y1=floorf((r.y+r.h)*scale+0.5f)/scale;
    return (cp_rect){x0,y0,fmaxf(x1-x0,0.0f),fmaxf(y1-y0,0.0f)};
}
cp_rect cp_snap_rule(cp_rect r,float scale){
    cp_rect line=cp_snap_rect(r,scale);
    if(r.w>r.h)line.h=cp_snap_line_width(r.h,scale);
    else line.w=cp_snap_line_width(r.w,scale);
    return line;
}
void cp_rounded_box(cp_canvas *c,cp_rect r,float radius,float border_w,uint32_t bg,uint32_t border){
    if(!c||!rect_valid(r))return;float rad=fmaxf(0.0f,radius);
    if(border_w>0.0f&&(border>>24)){
        r=cp_snap_rect(r,c->scale);border_w=cp_snap_line_width(border_w,c->scale);
    }
    if(border_w>0.0f&&(border>>24)&&r.w>2.0f*border_w&&r.h>2.0f*border_w){
        cp_rounded(c,r,rad,border);
        if(bg>>24)cp_rounded(c,(cp_rect){r.x+border_w,r.y+border_w,r.w-2.0f*border_w,r.h-2.0f*border_w},fmaxf(0.0f,rad-border_w),bg);
    }else if(bg>>24){cp_rounded(c,r,rad,bg);}
}
void cp_field_frame(cp_ui *u,cp_canvas *c,cp_rect r,float hover,float focus,float ring,bool invalid){
    if(!u||!c||!rect_valid(r))return;cp_theme t=u->theme;
    uint32_t border=invalid?cp_tone_color(u,CP_DANGER):cp_control_mix(cp_control_mix(t.border,t.border_strong,clampf(hover,0.0f,1.0f)),t.accent,clampf(focus,0.0f,1.0f));
    if(ring>0.0f){uint32_t rc=invalid?cp_control_alpha(cp_tone_color(u,CP_DANGER),((t.ring>>24)/255.0f)*ring):cp_control_alpha(t.ring,ring);cp_rounded(c,(cp_rect){r.x-3.0f,r.y-3.0f,r.w+6.0f,r.h+6.0f},t.radius+3.0f,rc);}
    cp_rounded_box(c,r,t.radius,1.0f,t.surface,border);
}
typedef struct {cp_ui *ui;cp_rect rect;cp_control_painter paint;void *user;} visual_call;
static void paint_layer(cp_canvas *c,void *user){visual_call *call=user;call->paint(call->ui,c,call->rect,call->user);}
static void layer_drop(void *data,void *user){(void)user;cp_layer_dispose(data);}
void cp_control_visual(cp_ui *u,uint64_t id,cp_rect r,float opacity,cp_control_painter paint,void *user){
    if(!u||!u->canvas||!paint||!rect_valid(r))return;if(opacity>=1){paint(u,u->canvas,r,user);return;}if(!(opacity>0))return;
    float scale=u->canvas->scale;double ax=floor(((double)r.x-4)*scale),ay=floor(((double)r.y-4)*scale),bx=ceil(((double)r.x+r.w+4)*scale),by=ceil(((double)r.y+r.h+4)*scale);
    if(!isfinite(ax)||!isfinite(ay)||!isfinite(bx)||!isfinite(by)||fabs(ax)>16777216||fabs(ay)>16777216||bx-ax>INT_MAX||by-ay>INT_MAX){u->failed=true;return;}
    int width=(int)(bx-ax),height=(int)(by-ay);cp_layer *layer=cp_local(u,sub(id,UINT64_C(0x64696d7669737561)),sizeof *layer,NULL,layer_drop,NULL);if(!layer)return;
    visual_call call={u,{r.x-(float)(ax/scale),r.y-(float)(ay/scale),r.w,r.h},paint,user};
    if(!cp_layer_render(layer,width,height,scale,paint_layer,&call)||!cp_layer_draw(u->canvas,(cp_rect){(float)(ax/scale),(float)(ay/scale),width/scale,height/scale},layer,opacity))u->failed=true;
}
typedef struct {const char *label;float checked,mixed,hover,ring;} check_paint;
static void checkbox_paint(cp_ui *u,cp_canvas *c,cp_rect r,void *user){check_paint *p=user;cp_theme t=u->theme;float d=t.font_size+2;cp_rect box={r.x,r.y+(r.h-d)*.5f,d,d};uint32_t edge=cp_control_mix(t.border_strong,t.muted,.5f*p->hover);edge=cp_control_mix(edge,cp_control_mix(t.accent,t.accent_hover,p->hover),p->checked);
    if(p->ring>0)cp_control_stroke(c,(cp_rect){box.x-2,box.y-2,box.w+4,box.h+4},t.radius_sm+2,2,cp_control_alpha(t.ring,p->ring));
    cp_rounded(c,box,t.radius_sm,edge);cp_rounded(c,(cp_rect){box.x+1,box.y+1,box.w-2,box.h-2},fmaxf(0,t.radius_sm-1),cp_control_mix(t.surface,cp_control_mix(t.accent,t.accent_hover,p->hover),p->checked));
    if(p->checked>0){if(p->mixed<1){cp_stroke mark[]={{CP_STROKE_LINE,box.x+.27f*d,box.y+.52f*d,box.x+.44f*d,box.y+.69f*d,0},{CP_STROKE_LINE,box.x+.44f*d,box.y+.69f*d,box.x+.74f*d,box.y+.33f*d,0}};cp_stroke_draw(c,mark,2,1.8f,cp_control_alpha(t.accent_foreground,p->checked*(1-p->mixed)));}
        if(p->mixed>0)cp_line(c,(cp_point){box.x+.28f*d,box.y+.5f*d},(cp_point){box.x+.72f*d,box.y+.5f*d},1.8f,cp_control_alpha(t.accent_foreground,p->checked*p->mixed));}
    cp_control_text(u,c,(cp_rect){r.x+d+8,r.y,fmaxf(0,r.w-d-8),r.h},p->label,t.font_size,t.text);
}
bool cp_checkbox_ex(cp_ui *u,uint64_t id,cp_rect r,const char *label,bool *value,cp_checkbox_options options){
    if(!u||!value||!label||!rect_valid(r))return false;bool disabled=u->disabled;u->disabled|=options.disabled;cp_response response=cp_respond(u,id,r);if(response.clicked)*value=options.indeterminate||!*value;bool mixed=options.indeterminate&&!response.clicked;
    cp_access_put_resolved(u,(cp_access_node){response.id,u->popup_scope,CP_ACCESS_CHECKBOX,r,label,"",0,0,0,(*value?CP_ACCESS_CHECKED:0)|(mixed?CP_ACCESS_MIXED:0)});
    check_paint p={label,cp_animate_value(u,sub(id,1),*value||mixed?1.f:0.f,cp_motion_make(u->theme.motion)),cp_animate_value(u,sub(id,2),mixed?1.f:0.f,cp_motion_make(u->theme.motion)),cp_control_fade(u,sub(id,3),response.hovered),cp_control_fade(u,sub(id,4),response.focused&&u->focus_visible)};
    cp_control_visual(u,id,r,u->disabled?u->theme.disabled_opacity:1,checkbox_paint,&p);u->disabled=disabled;return response.clicked;
}
static void bounds(double *lo,double *hi){if(isnan(*lo)&&isnan(*hi))*lo=*hi=0;else if(isnan(*lo))*lo=*hi;else if(isnan(*hi))*hi=*lo;if(*lo>*hi){double t=*lo;*lo=*hi;*hi=t;}}
static double clamped(double value,double lo,double hi){return isnan(value)?lo:fmin(hi,fmax(lo,value));}
static bool same(double a,double b){return a==b||(isnan(a)&&isnan(b));}
double cp_slider_value_at(double lo,double hi,double step,bool integer,double fraction){
    bounds(&lo,&hi);if(!(fraction>0))return lo;if(fraction>=1)return hi;if(!(step>0))step=integer?1:0;double span=hi-lo,offset=fraction*span;
    if(step>0){if(offset>=span-fmod(span,step)*.5)return hi;offset=round(offset/step)*step;}double result=lo+offset;if(integer)result=round(result);return clamped(result,lo,hi);
}
static uint64_t uint_offset(uint64_t span,uint64_t step,double fraction){
    if(!(fraction>0))return 0;if(fraction>=1)return span;if(!step)step=1;double raw=fraction*(double)span;if(raw>=(double)span-(double)(span%step)*.5)return span;double q=round(raw/(double)step);uint64_t whole=span/step;if(q>=(double)whole)return whole*step;if(!(q>0))return 0;return (uint64_t)q*step;
}
static int64_t signed_add(int64_t lo,uint64_t offset){if(lo>=0)return lo+(int64_t)offset;uint64_t negative=(uint64_t)(-(lo+1))+1;if(offset>=negative)return (int64_t)(offset-negative);uint64_t remaining=negative-offset;return remaining==UINT64_C(0x8000000000000000)?INT64_MIN:-(int64_t)remaining;}
int64_t cp_slider_i64_value_at(int64_t lo,int64_t hi,uint64_t step,double fraction){if(lo>hi){int64_t t=lo;lo=hi;hi=t;}return signed_add(lo,uint_offset((uint64_t)hi-(uint64_t)lo,step,fraction));}
uint64_t cp_slider_u64_value_at(uint64_t lo,uint64_t hi,uint64_t step,double fraction){if(lo>hi){uint64_t t=lo;lo=hi;hi=t;}return lo+uint_offset(hi-lo,step,fraction);}
typedef struct {uint32_t keys[32];size_t count;cp_response response;bool enabled,pointer;double at;} input;
static input slider_input(cp_ui *u,uint64_t id,cp_rect r){input i={0};i.response=cp_respond(u,id,r);i.enabled=!u->disabled&&(!u->modal_id||u->popup_scope==u->modal_id);i.pointer=i.enabled&&!u->input.cancel&&u->active==i.response.id&&(u->input.down||u->input.released);i.at=clampf((u->input.mouse_x-r.x-8)/fmaxf(1,r.w-16),0,1);
    if(i.response.focused){if(u->input.key_count){for(size_t n=0;n<u->input.key_count&&n<32;n++)if(!(u->input.keys[n].mods&(CP_MOD_CTRL|CP_MOD_ALT|CP_MOD_CMD)))i.keys[i.count++]=u->input.keys[n].key;}
        else if(!u->input.ctrl&&!u->input.alt&&!u->input.cmd){if(u->input.left)i.keys[i.count++]=CP_KEY_LEFT;if(u->input.right)i.keys[i.count++]=CP_KEY_RIGHT;if(u->input.up)i.keys[i.count++]=CP_KEY_UP;if(u->input.down_key)i.keys[i.count++]=CP_KEY_DOWN;if(u->input.home)i.keys[i.count++]=CP_KEY_HOME;if(u->input.end)i.keys[i.count++]=CP_KEY_END;}}
    return i;
}
static int arrow(uint32_t key){return key==CP_KEY_LEFT||key==CP_KEY_DOWN?-1:key==CP_KEY_RIGHT||key==CP_KEY_UP?1:0;}
static float fraction(double value,double lo,double hi){double at=(value-lo)/(hi-lo);return isfinite(at)?(float)fmin(1,fmax(0,at)):0;}
typedef struct {float low,high,ring_low,ring_high,hover;bool range,disabled,focus_high;} slider_paint;
static void thumb(cp_canvas *c,cp_theme t,float x,float y,float ring,float hover,bool disabled){uint32_t accent=disabled?t.border_strong:t.accent;cp_rect r={x-8,y-8,16,16};if(ring>0)cp_rounded(c,(cp_rect){r.x-3,r.y-3,22,22},11,cp_control_alpha(t.ring,ring));cp_rounded(c,r,8,accent);float inset=3.0f-hover;cp_rounded(c,(cp_rect){r.x+inset,r.y+inset,r.w-2*inset,r.h-2*inset},8-inset,t.surface);}
static void slider_painter(cp_ui *u,cp_canvas *c,cp_rect r,void *user){slider_paint *p=user;cp_theme t=u->theme;uint32_t accent=p->disabled?t.border_strong:t.accent;float cy=r.y+r.h*.5f,x0=r.x+8+p->low*fmaxf(1,r.w-16),x1=r.x+8+p->high*fmaxf(1,r.w-16);cp_rounded(c,(cp_rect){r.x,cy-3,r.w,6},3,t.hover);
    cp_rounded(c,(cp_rect){p->range?x0:r.x,cy-3,p->range?fmaxf(0,x1-x0):fmaxf(0,x0-r.x),6},3,accent);
    if(p->range){if(p->focus_high){thumb(c,t,x0,cy,p->ring_low,p->hover,p->disabled);thumb(c,t,x1,cy,p->ring_high,p->hover,p->disabled);}else{thumb(c,t,x1,cy,p->ring_high,p->hover,p->disabled);thumb(c,t,x0,cy,p->ring_low,p->hover,p->disabled);}}else thumb(c,t,x0,cy,p->ring_low,p->hover,p->disabled);
}
static void describe_slider(cp_ui *u,uint64_t resolved,cp_rect r,const char *label,double value,double lo,double hi,double step){cp_access_put_resolved(u,(cp_access_node){resolved,u->popup_scope,CP_ACCESS_SLIDER,r,label?label:"Slider","",value,lo,hi,0});cp_access_set_details(u,resolved,(cp_access_details){.step=step>0?step:0});}
static void draw_slider(cp_ui *u,uint64_t id,cp_rect r,float at,cp_response response){slider_paint p={.low=at,.disabled=u->disabled,.hover=cp_control_fade(u,sub(id,10),response.hovered||response.pressed)};p.ring_low=cp_control_fade(u,sub(id,9),response.focused&&u->focus_visible);cp_control_visual(u,id,r,1,slider_painter,&p);}
bool cp_slider_ex(cp_ui *u,uint64_t id,cp_rect r,double *value,double lo,double hi,cp_slider_options o){
    if(!u||!value||!rect_valid(r))return false;bounds(&lo,&hi);bool disabled=u->disabled;u->disabled|=o.disabled;input in=slider_input(u,id,r);double previous=*value,next=previous,step=o.step>0?o.step:o.integer?1:0;
    for(size_t n=0;n<in.count;n++){uint32_t key=in.keys[n];int dir=arrow(key);if(key==CP_KEY_HOME)next=lo;else if(key==CP_KEY_END)next=hi;else if(dir){next=clamped(next+dir*(step>0?step:(hi-lo)/100),lo,hi);if(o.integer)next=clamped(round(next),lo,hi);}}
    if(in.pointer)next=cp_slider_value_at(lo,hi,step,o.integer,in.at);if(in.enabled&&u->input.access_setvalue==in.response.id&&isfinite(u->input.access_number))next=clamped(o.integer?round(u->input.access_number):u->input.access_number,lo,hi);
    describe_slider(u,in.response.id,r,o.label,next,lo,hi,step);draw_slider(u,id,r,fraction(next,lo,hi),in.response);u->disabled=disabled;bool changed=!same(previous,next);if(changed){*value=next;u->repaint=true;}return changed;
}
static int64_t i64_from_double(double value){if(isnan(value))return 0;value=round(value);if(value>=9223372036854775808.0)return INT64_MAX;if(value<=-9223372036854775808.0)return INT64_MIN;return (int64_t)value;}
static uint64_t u64_from_double(double value){if(!(value>0))return 0;value=round(value);if(value>=18446744073709551616.0)return UINT64_MAX;return (uint64_t)value;}
static int64_t i64_step(int64_t value,uint64_t step,int direction){if(direction>0){uint64_t distance=(uint64_t)INT64_MAX-(uint64_t)value;return step>=distance?INT64_MAX:signed_add(value,step);}uint64_t distance=(uint64_t)value-(uint64_t)INT64_MIN;if(step>=distance)return INT64_MIN;uint64_t at=(uint64_t)value-(uint64_t)INT64_MIN;return signed_add(INT64_MIN,at-step);}
static uint64_t u64_step(uint64_t value,uint64_t step,int direction){return direction>0?(step>UINT64_MAX-value?UINT64_MAX:value+step):(step>value?0:value-step);}
bool cp_slider_i64(cp_ui *u,uint64_t id,cp_rect r,int64_t *value,int64_t lo,int64_t hi,uint64_t step,cp_slider_options o){if(!u||!value||!rect_valid(r))return false;if(lo>hi){int64_t t=lo;lo=hi;hi=t;}if(!step)step=1;bool disabled=u->disabled;u->disabled|=o.disabled;input in=slider_input(u,id,r);int64_t next=*value;
    for(size_t n=0;n<in.count;n++){uint32_t key=in.keys[n];int dir=arrow(key);if(key==CP_KEY_HOME)next=lo;else if(key==CP_KEY_END)next=hi;else if(dir){next=i64_step(next,step,dir);if(next<lo)next=lo;if(next>hi)next=hi;}}
    if(in.pointer)next=cp_slider_i64_value_at(lo,hi,step,in.at);if(in.enabled&&u->input.access_setvalue==in.response.id&&isfinite(u->input.access_number)){next=i64_from_double(u->input.access_number);if(next<lo)next=lo;if(next>hi)next=hi;}
    uint64_t span=(uint64_t)hi-(uint64_t)lo;double at=next<lo?0:next>hi?1:span?(double)((uint64_t)next-(uint64_t)lo)/(double)span:0;describe_slider(u,in.response.id,r,o.label,(double)next,(double)lo,(double)hi,(double)step);draw_slider(u,id,r,(float)at,in.response);u->disabled=disabled;if(next!=*value){*value=next;u->repaint=true;return true;}return false;
}
bool cp_slider_u64(cp_ui *u,uint64_t id,cp_rect r,uint64_t *value,uint64_t lo,uint64_t hi,uint64_t step,cp_slider_options o){if(!u||!value||!rect_valid(r))return false;if(lo>hi){uint64_t t=lo;lo=hi;hi=t;}if(!step)step=1;bool disabled=u->disabled;u->disabled|=o.disabled;input in=slider_input(u,id,r);uint64_t next=*value;
    for(size_t n=0;n<in.count;n++){uint32_t key=in.keys[n];int dir=arrow(key);if(key==CP_KEY_HOME)next=lo;else if(key==CP_KEY_END)next=hi;else if(dir){next=u64_step(next,step,dir);if(next<lo)next=lo;if(next>hi)next=hi;}}
    if(in.pointer)next=cp_slider_u64_value_at(lo,hi,step,in.at);if(in.enabled&&u->input.access_setvalue==in.response.id&&isfinite(u->input.access_number)){next=u64_from_double(u->input.access_number);if(next<lo)next=lo;if(next>hi)next=hi;}
    double at=next<lo?0:next>hi?1:hi>lo?(double)(next-lo)/(double)(hi-lo):0;describe_slider(u,in.response.id,r,o.label,(double)next,(double)lo,(double)hi,(double)step);draw_slider(u,id,r,(float)at,in.response);u->disabled=disabled;if(next!=*value){*value=next;u->repaint=true;return true;}return false;
}

bool cp_range_slider_ex(cp_ui *u,uint64_t id,cp_rect r,double *low,double *high,double lo,double hi,cp_slider_options o){
    if(!u||!low||!high||!rect_valid(r))return false;bounds(&lo,&hi);bool disabled=u->disabled;u->disabled|=o.disabled;double a=*low,b=*high,step=o.step>0?o.step:o.integer?1:0;if(a>b){double t=a;a=b;b=t;}double previous_a=a,previous_b=b;
    float ax=r.x+8+fraction(a,lo,hi)*fmaxf(1,r.w-16),bx=r.x+8+fraction(b,lo,hi)*fmaxf(1,r.w-16),mid=(ax+bx)*.5f;
    /* Coincident handles prefer the lower thumb at its center, upper to its right. */
    if(ax==bx)mid=nextafterf(mid,INFINITY);mid=clampf(mid,r.x,r.x+r.w);
    input ia=slider_input(u,sub(id,1),(cp_rect){r.x,r.y,fmaxf(.001f,mid-r.x),r.h}),ib=slider_input(u,sub(id,2),(cp_rect){mid,r.y,fmaxf(.001f,r.x+r.w-mid),r.h});
    bool action=false;input *inputs[]={&ia,&ib};
    for(int j=0;j<2;j++){input *in=inputs[j];double *v=j?&b:&a,min=j?a:lo,max=j?hi:b;
        for(size_t n=0;n<in->count;n++){uint32_t key=in->keys[n];int dir=arrow(key);if(key==CP_KEY_HOME){*v=min;action=true;}else if(key==CP_KEY_END){*v=max;action=true;}else if(dir){*v=clamped(*v+dir*(step>0?step:(hi-lo)/100),min,max);if(o.integer)*v=clamped(round(*v),min,max);action=true;}}
        if(in->pointer){double at=clampf((u->input.mouse_x-r.x-8)/fmaxf(1,r.w-16),0,1);*v=clamped(cp_slider_value_at(lo,hi,step,o.integer,at),min,max);action=true;}
        if(in->enabled&&u->input.access_setvalue==in->response.id&&isfinite(u->input.access_number)){*v=clamped(o.integer?round(u->input.access_number):u->input.access_number,min,max);action=true;}}
    describe_slider(u,ia.response.id,ia.response.rect,o.label?o.label:"Lower value",a,lo,b,step);describe_slider(u,ib.response.id,ib.response.rect,o.label?o.label:"Upper value",b,a,hi,step);
    slider_paint p={.low=fraction(a,lo,hi),.high=fraction(b,lo,hi),.hover=cp_control_fade(u,sub(id,13),ia.response.hovered||ib.response.hovered),.range=true,.disabled=u->disabled,.focus_high=ib.response.focused};p.ring_low=cp_control_fade(u,sub(id,11),ia.response.focused&&u->focus_visible);p.ring_high=cp_control_fade(u,sub(id,12),ib.response.focused&&u->focus_visible);cp_control_visual(u,id,r,1,slider_painter,&p);u->disabled=disabled;
    bool changed=action&&(!same(a,previous_a)||!same(b,previous_b));if(changed){*low=a;*high=b;u->repaint=true;}return changed;
}
/* Integer range sliders keep values and offsets in the stored type. As in
 * upstream RangeSlider<N>, reversed values are written in ascending order only
 * after input changes one end. UIA's numeric protocol itself uses double. */
static float i64_fraction(int64_t value,int64_t lo,int64_t hi){if(value<lo)return 0;if(value>hi)return 1;uint64_t span=(uint64_t)hi-(uint64_t)lo;return span?(float)((double)((uint64_t)value-(uint64_t)lo)/(double)span):0;}
static float u64_fraction(uint64_t value,uint64_t lo,uint64_t hi){if(value<lo)return 0;if(value>hi)return 1;return hi>lo?(float)((double)(value-lo)/(double)(hi-lo)):0;}
#define INTEGER_RANGE(NAME,TYPE,FRACTION,STEP,AT,FROM_DOUBLE) \
bool cp_range_slider_##NAME(cp_ui *u,uint64_t id,cp_rect r,TYPE *low,TYPE *high,TYPE lo,TYPE hi,uint64_t step,cp_slider_options o){ \
    if(!u||!low||!high||!rect_valid(r))return false;if(lo>hi){TYPE t=lo;lo=hi;hi=t;}if(!step)step=1;bool disabled=u->disabled;u->disabled|=o.disabled;TYPE a=*low,b=*high;if(a>b){TYPE t=a;a=b;b=t;}TYPE previous_a=a,previous_b=b; \
    float ax=r.x+8+FRACTION(a,lo,hi)*fmaxf(1,r.w-16),bx=r.x+8+FRACTION(b,lo,hi)*fmaxf(1,r.w-16),mid=(ax+bx)*.5f;if(ax==bx)mid=nextafterf(mid,INFINITY);mid=clampf(mid,r.x,r.x+r.w); \
    input ia=slider_input(u,sub(id,1),(cp_rect){r.x,r.y,fmaxf(.001f,mid-r.x),r.h}),ib=slider_input(u,sub(id,2),(cp_rect){mid,r.y,fmaxf(.001f,r.x+r.w-mid),r.h});input *inputs[]={&ia,&ib};bool action=false; \
    for(int j=0;j<2;j++){input *in=inputs[j];TYPE *v=j?&b:&a,min=j?a:lo,max=j?hi:b; \
        for(size_t n=0;n<in->count;n++){uint32_t key=in->keys[n];int dir=arrow(key);if(key==CP_KEY_HOME){*v=min;action=true;}else if(key==CP_KEY_END){*v=max;action=true;}else if(dir){*v=STEP(*v,step,dir);if(*v<min)*v=min;if(*v>max)*v=max;action=true;}} \
        if(in->pointer){double at=clampf((u->input.mouse_x-r.x-8)/fmaxf(1,r.w-16),0,1);*v=AT(lo,hi,step,at);if(*v<min)*v=min;if(*v>max)*v=max;action=true;} \
        if(in->enabled&&u->input.access_setvalue==in->response.id&&isfinite(u->input.access_number)){*v=FROM_DOUBLE(u->input.access_number);if(*v<min)*v=min;if(*v>max)*v=max;action=true;}} \
    describe_slider(u,ia.response.id,ia.response.rect,o.label?o.label:"Lower value",(double)a,(double)lo,(double)b,(double)step);describe_slider(u,ib.response.id,ib.response.rect,o.label?o.label:"Upper value",(double)b,(double)a,(double)hi,(double)step); \
    slider_paint p={.low=FRACTION(a,lo,hi),.high=FRACTION(b,lo,hi),.hover=cp_control_fade(u,sub(id,13),ia.response.hovered||ib.response.hovered),.range=true,.disabled=u->disabled,.focus_high=ib.response.focused};p.ring_low=cp_control_fade(u,sub(id,11),ia.response.focused&&u->focus_visible);p.ring_high=cp_control_fade(u,sub(id,12),ib.response.focused&&u->focus_visible);cp_control_visual(u,id,r,1,slider_painter,&p);u->disabled=disabled; \
    bool changed=action&&(a!=previous_a||b!=previous_b);if(changed){*low=a;*high=b;u->repaint=true;}return changed; \
}
INTEGER_RANGE(i64,int64_t,i64_fraction,i64_step,cp_slider_i64_value_at,i64_from_double)
INTEGER_RANGE(u64,uint64_t,u64_fraction,u64_step,cp_slider_u64_value_at,u64_from_double)
#undef INTEGER_RANGE

typedef struct {const char *label,*icon;float on,hover,ring;bool outline,icon_only;cp_control_size size;} toggle_paint;
static void toggle_painter(cp_ui *u,cp_canvas *c,cp_rect r,void *user){toggle_paint *p=user;cp_theme t=u->theme;uint32_t bg=cp_control_mix(t.hover&0xffffff,t.hover,p->hover);bg=cp_control_mix(bg,t.secondary,p->on);cp_rounded_box(c,r,t.radius,p->outline?1.0f:0.0f,bg,p->outline?t.border_strong:0);if(p->ring>0)cp_control_stroke(c,(cp_rect){r.x-2,r.y-2,r.w+4,r.h+4},t.radius+2,2,cp_control_alpha(t.ring,p->ring));uint32_t fg=cp_control_mix(t.muted,t.text,fmaxf(p->on,p->hover));float font=p->size==CP_SIZE_SMALL?t.font_size_sm:p->size==CP_SIZE_LARGE?t.font_size+1:t.font_size,icon=font+2,gap=t.spacing*.75f,w=0;if(!p->icon_only&&u->text_backend)w=u->text_backend(u->text_user,c,r,p->label,font,fg,false);float extras=p->icon?icon+(p->icon_only?0:gap):0;w=fminf(w,fmaxf(0,r.w-16-extras));float x=r.x+(r.w-w-extras)*.5f;if(p->icon){cp_icon_draw_snapped(c,cp_icon_find(p->icon),(cp_rect){x,r.y+(r.h-icon)*.5f,icon,icon},fg);x+=icon+gap;}if(!p->icon_only)cp_control_text(u,c,(cp_rect){x,r.y,w,r.h},p->label,font,fg);}
bool cp_toggle_ex(cp_ui *u,uint64_t id,cp_rect r,const char *label,bool *value,cp_toggle_options o){if(!u||!value||!label||!rect_valid(r))return false;bool disabled=u->disabled;u->disabled|=o.disabled;cp_response response=cp_respond(u,id,r);if(response.clicked)*value=!*value;cp_access_put_resolved(u,(cp_access_node){response.id,u->popup_scope,CP_ACCESS_CHECKBOX,r,label,"",0,0,0,*value?CP_ACCESS_CHECKED:0});toggle_paint p={label,o.icon,cp_animate_value(u,sub(id,21),*value?1.f:0.f,cp_motion_make(u->theme.motion)),cp_animate_value(u,sub(id,22),response.hovered?1.f:0.f,cp_motion_make(u->theme.motion)),cp_control_fade(u,sub(id,23),response.focused&&u->focus_visible),o.outline,o.icon_only&&o.icon,o.size};cp_control_visual(u,id,r,u->disabled?u->theme.disabled_opacity:1,toggle_painter,&p);u->disabled=disabled;return response.clicked;}
cp_size cp_toggle_size(cp_ui *u,const char *label,cp_toggle_options o){
    if(!u)return (cp_size){0,0};
    cp_theme t=u->theme;float h=cp_control_height(t,o.size);
    float font=o.size==CP_SIZE_SMALL?t.font_size_sm:o.size==CP_SIZE_LARGE?t.font_size+1.0f:t.font_size;
    float icon=font+2.0f,gap=t.spacing*0.75f;bool icon_only=o.icon_only&&o.icon;
    if(icon_only)return (cp_size){h,h};
    float tw=(label&&u->text_backend)?u->text_backend(u->text_user,u->canvas,(cp_rect){0,0,10000,h},label,font,t.text,false):(label?(float)strlen(label)*font*0.5f:0.0f);
    float px=t.spacing*(o.size==CP_SIZE_SMALL?1.25f:o.size==CP_SIZE_LARGE?2.25f:1.75f)*(10.0f/14.0f);
    float extras=o.icon?(icon+gap):0.0f;
    return (cp_size){ceilf(px*2.0f+extras+fmaxf(tw,0.0f)),h};
}
void cp_progress_ex(cp_ui *u,uint64_t id,cp_rect r,double value,const char *label){if(!u||!rect_valid(r))return;double f=isnan(value)?0:fmin(1,fmax(0,value));cp_rounded(u->canvas,r,r.h*.5f,u->theme.hover);if(f>0)cp_rounded(u->canvas,(cp_rect){r.x,r.y,fmaxf(r.h,r.w*(float)f),r.h},r.h*.5f,u->theme.accent);cp_access_put(u,id,CP_ACCESS_PROGRESS,r,label?label:"Progress","",f,0,1,CP_ACCESS_READONLY);}

/* The edit buffer is independent of the value: incomplete/invalid focused
 * input survives frames, while valid out-of-range text clamps the value. */
typedef struct {char text[1024];bool initialized;} number_state;
#ifdef _WIN32
static INIT_ONCE number_locale_once=INIT_ONCE_STATIC_INIT;static _locale_t number_locale;
static BOOL CALLBACK init_number_locale(PINIT_ONCE once,PVOID parameter,PVOID *context){(void)once;(void)parameter;(void)context;number_locale=_create_locale(LC_NUMERIC,"C");return TRUE;}
static double parse_decimal(const char *text,char **end){InitOnceExecuteOnce(&number_locale_once,init_number_locale,NULL,NULL);return _strtod_l(text,end,number_locale);}
#else
static double parse_decimal(const char *text,char **end){return strtod(text,end);}
#endif
static bool decimal_grammar(const char *s){if(*s=='+'||*s=='-')s++;bool digit=false;while(*s>='0'&&*s<='9'){digit=true;s++;}if(*s=='.'){s++;while(*s>='0'&&*s<='9'){digit=true;s++;}}if(!digit)return false;if(*s=='e'||*s=='E'){s++;if(*s=='+'||*s=='-')s++;if(*s<'0'||*s>'9')return false;while(*s>='0'&&*s<='9')s++;}return !*s;}
static bool whitespace(uint32_t c){return(c>=9&&c<=13)||c==32||c==0x85||c==0xa0||c==0x1680||(c>=0x2000&&c<=0x200a)||c==0x2028||c==0x2029||c==0x202f||c==0x205f||c==0x3000;}
static size_t scalar(const unsigned char *s,uint32_t *c){if(*s<128){*c=*s;return 1;}size_t n=*s<224?2:*s<240?3:4;*c=*s&((1u<<(7-n))-1);for(size_t i=1;i<n;i++){if((s[i]&192)!=128)return 0;*c=(*c<<6)|(s[i]&63);}return n;}
static bool trim_number(const char *text,char *out,size_t cap){size_t n=strlen(text),first=0,last=0,at=0;bool seen=false;while(at<n){uint32_t c;size_t len=scalar((const unsigned char*)text+at,&c);if(!len||len>n-at)return false;if(!whitespace(c)){if(!seen)first=at;seen=true;last=at+len;}at+=len;}if(!seen||last-first>=cap)return false;memcpy(out,text+first,last-first);out[last-first]=0;return decimal_grammar(out);}
typedef union {double f;int64_t i;uint64_t u;} number_value;
static bool number_equal(number_value a,number_value b,int kind){return kind==1?a.i==b.i:kind==2?a.u==b.u:same(a.f,b.f);}
static double number_double(number_value v,int kind){return kind==1?(double)v.i:kind==2?(double)v.u:v.f;}
static number_value number_clamp(number_value v,number_value lo,number_value hi,int kind){if(kind==1){if(v.i<lo.i)v.i=lo.i;if(v.i>hi.i)v.i=hi.i;}else if(kind==2){if(v.u<lo.u)v.u=lo.u;if(v.u>hi.u)v.u=hi.u;}else v.f=clamped(v.f,lo.f,hi.f);return v;}
static number_value number_add(number_value v,int direction,double step,uint64_t integer_step,int kind){if(kind==1)v.i=i64_step(v.i,integer_step,direction);else if(kind==2)v.u=u64_step(v.u,integer_step,direction);else v.f+=direction*step;return v;}
static void number_format(number_state *state,number_value v,int kind,unsigned decimals){if(kind==1)snprintf(state->text,sizeof state->text,"%lld",(long long)v.i);else if(kind==2)snprintf(state->text,sizeof state->text,"%llu",(unsigned long long)v.u);else{
#ifdef _WIN32
 InitOnceExecuteOnce(&number_locale_once,init_number_locale,NULL,NULL);_snprintf_l(state->text,sizeof state->text,"%.*f",number_locale,(int)decimals,v.f);
#else
 snprintf(state->text,sizeof state->text,"%.*f",(int)decimals,v.f);
#endif
 state->text[sizeof state->text-1]=0;}}
static bool number_parse(const char *text,number_value *v,int kind){char trimmed[1024],*end=NULL;if(!trim_number(text,trimmed,sizeof trimmed))return false;errno=0;if(kind==1){long long i=strtoll(trimmed,&end,10);if(!errno&&end!=trimmed&&!*end){v->i=(int64_t)i;return true;}}else if(kind==2&&trimmed[0]!='-'){unsigned long long i=strtoull(trimmed,&end,10);if(!errno&&end!=trimmed&&!*end){v->u=(uint64_t)i;return true;}}double f=parse_decimal(trimmed,&end);if(end==trimmed||*end||!isfinite(f))return false;if(kind==1)v->i=i64_from_double(f);else if(kind==2)v->u=u64_from_double(f);else v->f=f;return true;}
static bool number_button(cp_ui *u,uint64_t id,cp_rect rect,bool up,number_value *value,number_value lo,number_value hi,double step,uint64_t integer_step,int kind,cp_control_size size){
    bool at_end=kind==1?(up?value->i>=hi.i:value->i<=lo.i):kind==2?(up?value->u>=hi.u:value->u<=lo.u):(up?value->f>=hi.f:value->f<=lo.f);
    cp_button_options options={.size=size,.icon=up?"Plus":"Minus",.icon_only=true,.disabled=at_end};
    bool clicked=cp_button_ex(u,sub(id,up?2:1),rect,up?u->locale.increase:u->locale.decrease,options);
    cp_tooltip(u,sub(id,up?0x6e7431:0x6e7430),rect,up?u->locale.increase:u->locale.decrease,0.5f);
    if(!clicked)return false;
    *value=number_clamp(number_add(*value,up?1:-1,step,integer_step,kind),lo,hi,kind);return true;
}
static bool number_widget(cp_ui *u,uint64_t id,cp_rect r,number_value *value,number_value lo,number_value hi,uint64_t integer_step,int kind,cp_number_options o){
    if(!u||!value||!rect_valid(r)||r.w<24)return false;bool disabled=u->disabled;u->disabled|=o.disabled;number_state *state=cp_local(u,sub(id,UINT64_C(0x6e756d626572)),sizeof *state,NULL,NULL,NULL);if(!state){u->disabled=disabled;return false;}uint64_t resolved=cp_ui_id(u,id);double step=o.step>0?o.step:1;if(!integer_step)integer_step=1;unsigned decimals=o.has_decimals?o.decimals:floor(step)==step?0:2;if(decimals>600)decimals=600;number_value original=*value;bool stepped=false;
    if(!state->initialized||u->focus!=resolved){number_format(state,*value,kind,decimals);state->initialized=true;}
    /* Consume Up/Down in queue order before the editor sees navigation. */
    cp_input saved=u->input;if(u->focus==resolved&&!u->disabled){size_t count=0;if(u->input.key_count){for(size_t i=0;i<u->input.key_count;i++){cp_key_event key=u->input.keys[i];if((key.key==CP_KEY_UP||key.key==CP_KEY_DOWN)&&!(key.mods&(CP_MOD_CTRL|CP_MOD_ALT|CP_MOD_CMD))){*value=number_clamp(number_add(*value,key.key==CP_KEY_UP?1:-1,step,integer_step,kind),lo,hi,kind);stepped=true;}else u->input.keys[count++]=key;}u->input.key_count=count;}else if(!u->input.ctrl&&!u->input.alt&&!u->input.cmd){if(u->input.up){*value=number_clamp(number_add(*value,1,step,integer_step,kind),lo,hi,kind);stepped=true;}if(u->input.down_key){*value=number_clamp(number_add(*value,-1,step,integer_step,kind),lo,hi,kind);stepped=true;}}u->input.up=u->input.down_key=false;}
    if(!u->disabled&&(!u->modal_id||u->popup_scope==u->modal_id)&&u->input.access_setvalue==resolved&&u->input.access_numeric&&isfinite(u->input.access_number)){
        number_value incoming;if(kind==1)incoming.i=i64_from_double(u->input.access_number);else if(kind==2)incoming.u=u64_from_double(u->input.access_number);else incoming.f=u->input.access_number;*value=number_clamp(incoming,lo,hi,kind);stepped=true;u->input.access_setvalue=0;
    }
    if(stepped)number_format(state,*value,kind,decimals);float side=fminf(cp_control_height(u->theme,o.size),fmaxf(1,(r.w-8)/3)),gap=4,fieldw=fmaxf(1,r.w-2*side-2*gap);cp_rect field={r.x,r.y,fieldw,r.h},minus={r.x+fieldw+gap,r.y,side,r.h},plus={r.x+fieldw+side+2*gap,r.y,side,r.h};if(o.steppers==CP_STEPPERS_START){minus.x=r.x;plus.x=r.x+side+gap;field.x=r.x+2*side+2*gap;}else if(o.steppers==CP_STEPPERS_AROUND){minus.x=r.x;field.x=r.x+side+gap;plus.x=field.x+fieldw+gap;}
    /* Declare controls in their visual order: focus traversal and same-frame
     * field text follow the start/around/end placement, as in CPUI. */
    if(o.steppers!=CP_STEPPERS_END){if(number_button(u,id,minus,false,value,lo,hi,step,integer_step,kind,o.size))stepped=true;if(o.steppers==CP_STEPPERS_START&&number_button(u,id,plus,true,value,lo,hi,step,integer_step,kind,o.size))stepped=true;if(stepped)number_format(state,*value,kind,decimals);}
    size_t field_start=cp_access_build_count(u);bool edited=cp_text_input_ex(u,id,field,state->text,sizeof state->text,(cp_edit_options){0});u->input=saved;if(edited){number_value parsed;if(number_parse(state->text,&parsed,kind))*value=number_clamp(parsed,lo,hi,kind);}
    if(o.label)cp_access_annotate_field(u,field_start,o.label,NULL,0);
    cp_access_set_details(u,resolved,(cp_access_details){.step=kind? (double)integer_step:step});
    if(o.steppers==CP_STEPPERS_END&&number_button(u,id,minus,false,value,lo,hi,step,integer_step,kind,o.size))stepped=true;
    if(o.steppers!=CP_STEPPERS_START&&number_button(u,id,plus,true,value,lo,hi,step,integer_step,kind,o.size))stepped=true;
    cp_access_set_numeric(u,resolved,CP_ACCESS_SPINBUTTON,number_double(*value,kind),number_double(lo,kind),number_double(hi,kind),kind?(double)integer_step:step);if(stepped||u->focus!=resolved)number_format(state,*value,kind,decimals);u->disabled=disabled;bool changed=!number_equal(original,*value,kind);if(changed)u->repaint=true;return changed;
}
bool cp_number_input_ex(cp_ui *u,uint64_t id,cp_rect r,double *value,double lo,double hi,cp_number_options o){if(!value)return false;bounds(&lo,&hi);number_value v={.f=*value};bool changed=number_widget(u,id,r,&v,(number_value){.f=lo},(number_value){.f=hi},0,0,o);if(changed)*value=v.f;return changed;}
bool cp_number_input_i64(cp_ui *u,uint64_t id,cp_rect r,int64_t *value,int64_t lo,int64_t hi,uint64_t step,cp_number_options o){if(!value)return false;if(lo>hi){int64_t t=lo;lo=hi;hi=t;}number_value v={.i=*value};bool changed=number_widget(u,id,r,&v,(number_value){.i=lo},(number_value){.i=hi},step,1,o);if(changed)*value=v.i;return changed;}
bool cp_number_input_u64(cp_ui *u,uint64_t id,cp_rect r,uint64_t *value,uint64_t lo,uint64_t hi,uint64_t step,cp_number_options o){if(!value)return false;if(lo>hi){uint64_t t=lo;lo=hi;hi=t;}number_value v={.u=*value};bool changed=number_widget(u,id,r,&v,(number_value){.u=lo},(number_value){.u=hi},step,2,o);if(changed)*value=v.u;return changed;}
