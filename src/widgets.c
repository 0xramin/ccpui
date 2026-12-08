#include "c_port_widgets.h"
#include "c_port_control_options.h"
#include "c_port_draw.h"
#include "c_port_edit.h"
#include "c_port_access.h"
#include "c_port_style.h"
#include "control_visual.h"
#include "scroll_glide.h"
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
                if(at!=start){g->target=g->last[at];u->focus=g->target;u->focus_visible=true;u->repaint=true;}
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
    choice_paint p={.label=label,.on=cp_animate_value(u,sub(id,0x72616431),on?1.f:0.f,cp_motion_make(u->theme.motion)),.hover=cp_control_fade(u,sub(id,0x72616432),response.hovered),.ring=cp_control_fade(u,sub(id,0x72616433),response.focused&&u->focus_visible)};cp_control_visual(u,id,r,u->disabled?u->theme.disabled_opacity:1,choice_painter,&p);return changed;
}
bool cp_switch(cp_ui *u,uint64_t id,cp_rect r,const char *label,bool *value){
    if(!u||!value||!label||!valid(r))return false;cp_response response=cp_respond(u,id,r);if(response.clicked)*value=!*value;cp_access_put(u,id,CP_ACCESS_SWITCH,r,label,"",0,0,0,*value?CP_ACCESS_CHECKED:0);
    choice_paint p={.label=label,.on=cp_animate_value(u,sub(id,0x73776931),*value?1.f:0.f,cp_motion_make(u->theme.motion)),.hover=cp_control_fade(u,sub(id,0x73776932),response.hovered),.press=cp_control_fade(u,sub(id,0x73776933),response.pressed),.ring=cp_control_fade(u,sub(id,0x73776934),response.focused&&u->focus_visible),.toggle=true};cp_control_visual(u,id,r,u->disabled?u->theme.disabled_opacity:1,choice_painter,&p);return response.clicked;
}
bool cp_toggle(cp_ui *u,uint64_t id,cp_rect r,const char *label,bool *value){return cp_toggle_ex(u,id,r,label,value,(cp_toggle_options){0});}
bool cp_range_slider(cp_ui *u,uint64_t id,cp_rect r,float *low,float *high,float min,float max){if(!low||!high)return false;double a=*low,b=*high;bool changed=cp_range_slider_ex(u,id,r,&a,&b,min,max,(cp_slider_options){0});if(changed){*low=(float)a;*high=(float)b;}return changed;}
bool cp_number_input(cp_ui *u,uint64_t id,cp_rect r,double *value,double min,double max,double step){return cp_number_input_ex(u,id,r,value,min,max,(cp_number_options){.step=step});}
static cp_color hsv(float h,float s,float v,float a){
    h=(h-floorf(h))*6;int sector=(int)h;float f=h-sector,p=v*(1-s),q=v*(1-s*f),t=v*(1-s*(1-f));
    switch(sector%6){case 0:return (cp_color){v,t,p,a};case 1:return (cp_color){q,v,p,a};case 2:return (cp_color){p,v,t,a};case 3:return (cp_color){p,q,v,a};case 4:return (cp_color){t,p,v,a};default:return (cp_color){v,p,q,a};}
}
typedef struct {float h,s,v;cp_color last;bool initialized;uint8_t *sv_rgba;int sv_w,sv_h;float sv_hue;char hex[16];uint32_t last_argb;} picker_state;
static void drop_picker(void *data,void *user){(void)user;picker_state *p=data;free(p->sv_rgba);p->sv_rgba=NULL;}
static void draw_color_knob(cp_canvas *c,cp_point at,uint32_t fill){
    const float KNOB=7.5f;
    cp_circle(c,at,KNOB+1.0f,0x2e000000u);
    cp_circle(c,at,KNOB,0xffffffffu);
    cp_circle(c,at,KNOB-3.0f,fill|0xff000000u);
}
static int hex_nibble(char ch){
    if(ch>='0'&&ch<='9')return ch-'0';
    if(ch>='a'&&ch<='f')return ch-'a'+10;
    if(ch>='A'&&ch<='F')return ch-'A'+10;
    return -1;
}
static bool parse_hex_color(const char *s,float default_a,cp_color *out){
    if(!s)return false;if(*s=='#')s++;
    size_t len=strlen(s);if(len!=3&&len!=6&&len!=8)return false;
    uint32_t v=0;
    for(size_t i=0;i<len;i++){int d=hex_nibble(s[i]);if(d<0)return false;v=(v<<4)|(uint32_t)d;}
    if(len==3){
        unsigned r=(v>>8)&15,g=(v>>4)&15,b=v&15;
        *out=(cp_color){(r*17)/255.0f,(g*17)/255.0f,(b*17)/255.0f,default_a};
    }else if(len==6){
        *out=(cp_color){((v>>16)&255)/255.0f,((v>>8)&255)/255.0f,(v&255)/255.0f,default_a};
    }else{
        *out=(cp_color){((v>>24)&255)/255.0f,((v>>16)&255)/255.0f,((v>>8)&255)/255.0f,(v&255)/255.0f};
    }
    return true;
}
static void rgb_to_hsv(cp_color c,float *h,float *s,float *v){
    float mx=fmaxf(c.r,fmaxf(c.g,c.b)),mn=fminf(c.r,fminf(c.g,c.b)),d=mx-mn;
    *v=clamp(mx,0,1);*s=mx>0?clamp(d/mx,0,1):0;
    if(d>0){float hh=mx==c.r?(c.g-c.b)/d:mx==c.g?2+(c.b-c.r)/d:4+(c.r-c.g)/d;*h=hh/6.0f;if(*h<0)*h+=1.0f;}
}
bool cp_color_picker(cp_ui *u,uint64_t id,cp_rect r,cp_color *color){
    if(!color||!valid(r)||r.w<40||r.h<100||!isfinite(color->r)||!isfinite(color->g)||!isfinite(color->b)||!isfinite(color->a))return false;
    picker_state *p=cp_local(u,sub(id,0x636f6c6f72),sizeof *p,NULL,drop_picker,NULL);if(!p)return false;
    if(!p->initialized||memcmp(color,&p->last,sizeof *color)){rgb_to_hsv(*color,&p->h,&p->s,&p->v);p->initialized=true;}
    cp_color old=*color;float old_h=p->h,old_s=p->s,old_v=p->v;
    const float BAR=10.0f,BAR_H=16.0f,KNOB=7.5f,GAP=8.0f;
    float hex_h=clamp(u->theme.control_height_sm,22.0f,28.0f);
    bool show_hex=r.h>=130.0f&&r.w>=90.0f;
    float bars_total=2.0f*BAR_H+(show_hex?hex_h+3.0f*GAP:2.0f*GAP);
    cp_rect sv={r.x,r.y,r.w,fmaxf(r.h-bars_total,24.0f)};
    cp_rect hue_r={r.x,sv.y+sv.h+GAP,r.w,BAR_H};
    cp_rect alpha_r={r.x,hue_r.y+hue_r.h+GAP,r.w,BAR_H};
    cp_rect hex_r={r.x,alpha_r.y+alpha_r.h+GAP,r.w,hex_h};
    uint32_t around=u->popup_scope?u->theme.surface:u->theme.background;

    cp_response response=cp_respond(u,sub(id,1),sv);
    cp_access_put(u,sub(id,1),CP_ACCESS_CUSTOM,sv,u->locale.saturation_brightness,"",0,0,0,CP_ACCESS_DRAGGABLE);
    if(!u->disabled&&u->active==response.id&&(u->input.down||u->input.released)&&!u->input.cancel){p->s=clamp((u->input.mouse_x-sv.x)/sv.w,0,1);p->v=1-clamp((u->input.mouse_y-sv.y)/sv.h,0,1);}
    if(response.focused){float st=u->input.shift?0.10f:0.01f;p->s=clamp(p->s+st*((u->input.right?1:0)-(u->input.left?1:0)),0,1);p->v=clamp(p->v+st*((u->input.up?1:0)-(u->input.down_key?1:0)),0,1);}

    cp_response hres=cp_respond(u,sub(id,2),hue_r);
    cp_access_put(u,sub(id,2),CP_ACCESS_SLIDER,hue_r,u->locale.hue,"",p->h*360.0f,0.0f,360.0f,CP_ACCESS_DRAGGABLE);
    if(!u->disabled&&u->active==hres.id&&(u->input.down||u->input.released)&&!u->input.cancel)p->h=clamp((u->input.mouse_x-hue_r.x)/hue_r.w,0,1);
    if(hres.focused){float st=(u->input.shift?10.0f:1.0f)/360.0f;if(u->input.left||u->input.down_key)p->h=clamp(p->h-st,0,1);if(u->input.right||u->input.up)p->h=clamp(p->h+st,0,1);if(u->input.home)p->h=0;if(u->input.end)p->h=1;}

    cp_response ares=cp_respond(u,sub(id,3),alpha_r);
    cp_access_put(u,sub(id,3),CP_ACCESS_SLIDER,alpha_r,u->locale.opacity,"",color->a*100.0f,0.0f,100.0f,CP_ACCESS_DRAGGABLE);
    if(!u->disabled&&u->active==ares.id&&(u->input.down||u->input.released)&&!u->input.cancel)color->a=clamp((u->input.mouse_x-alpha_r.x)/alpha_r.w,0,1);
    if(ares.focused){float st=u->input.shift?0.10f:0.01f;if(u->input.left||u->input.down_key)color->a=clamp(color->a-st,0,1);if(u->input.right||u->input.up)color->a=clamp(color->a+st,0,1);if(u->input.home)color->a=0;if(u->input.end)color->a=1;}

    int cols=(int)fminf(128,ceilf(sv.w)),rows=(int)fminf(128,ceilf(sv.h));if(cols<1)cols=1;if(rows<1)rows=1;
    if(!p->sv_rgba||p->sv_w!=cols||p->sv_h!=rows||fabsf(p->sv_hue-p->h)>1e-6f){
        if(!p->sv_rgba||p->sv_w!=cols||p->sv_h!=rows){size_t bytes=(size_t)cols*(size_t)rows*4;uint8_t *next=realloc(p->sv_rgba,bytes);if(!next)u->failed=true;else{p->sv_rgba=next;p->sv_w=cols;p->sv_h=rows;}}
        if(p->sv_rgba&&p->sv_w==cols&&p->sv_h==rows){
            for(int y=0;y<rows;y++)for(int x=0;x<cols;x++){uint32_t argb=cp_color_argb(hsv(p->h,(x+0.5f)/cols,1-(y+0.5f)/rows,1));uint8_t *px=p->sv_rgba+((size_t)y*(size_t)cols+(size_t)x)*4;px[0]=(uint8_t)((argb>>16)&255);px[1]=(uint8_t)((argb>>8)&255);px[2]=(uint8_t)(argb&255);px[3]=255;}
            p->sv_hue=p->h;
        }
    }
    if(p->sv_rgba)cp_image(u->canvas,sv,p->sv_rgba,cols,rows,cols*4,1.0f);
    cp_round_corners(u->canvas,sv,u->theme.radius,around);
    if(response.focused&&u->focus_visible)cp_control_stroke(u->canvas,sv,u->theme.radius,2.0f,u->theme.ring);
    uint32_t solid_argb=cp_color_argb(hsv(p->h,p->s,p->v,1));
    draw_color_knob(u->canvas,(cp_point){sv.x+clamp(p->s*sv.w,KNOB,fmaxf(sv.w-KNOB,KNOB)),sv.y+clamp((1-p->v)*sv.h,KNOB,fmaxf(sv.h-KNOB,KNOB))},solid_argb);

    uint8_t hue_rgba[128*4];
    for(int x=0;x<128;x++){uint32_t a=cp_color_argb(hsv((x+0.5f)/128.0f,1,1,1));hue_rgba[x*4+0]=(uint8_t)((a>>16)&255);hue_rgba[x*4+1]=(uint8_t)((a>>8)&255);hue_rgba[x*4+2]=(uint8_t)(a&255);hue_rgba[x*4+3]=255;}
    cp_rect hue_pill={hue_r.x,hue_r.y+(BAR_H-BAR)*0.5f,hue_r.w,BAR};
    cp_image(u->canvas,hue_pill,hue_rgba,128,1,128*4,1.0f);
    cp_round_corners(u->canvas,hue_pill,BAR*0.5f,around);
    if(hres.focused&&u->focus_visible)cp_control_stroke(u->canvas,hue_r,KNOB,2.0f,u->theme.ring);
    draw_color_knob(u->canvas,(cp_point){hue_r.x+clamp(p->h*hue_r.w,KNOB,fmaxf(hue_r.w-KNOB,KNOB)),hue_r.y+BAR_H*0.5f},cp_color_argb(hsv(p->h,1,1,1)));

    cp_rect alpha_pill={alpha_r.x,alpha_r.y+(BAR_H-BAR)*0.5f,alpha_r.w,BAR};
    cp_checker(u->canvas,alpha_pill,BAR*0.5f,0xffffffffu,0xffd4d4d8u);
    cp_color_stop astops[2]={{0.0f,solid_argb&0x00ffffffu},{1.0f,solid_argb|0xff000000u}};
    cp_gradient agrad={CP_GRADIENT_LINEAR,{alpha_pill.x,alpha_pill.y},{alpha_pill.x+alpha_pill.w,alpha_pill.y},astops,2};
    const float pr[4]={BAR*0.5f,BAR*0.5f,BAR*0.5f,BAR*0.5f};
    cp_fill_gradient(u->canvas,alpha_pill,pr,&agrad);
    cp_round_corners(u->canvas,alpha_pill,BAR*0.5f,around);
    if(ares.focused&&u->focus_visible)cp_control_stroke(u->canvas,alpha_r,KNOB,2.0f,u->theme.ring);
    draw_color_knob(u->canvas,(cp_point){alpha_r.x+clamp(color->a*alpha_r.w,KNOB,fmaxf(alpha_r.w-KNOB,KNOB)),alpha_r.y+BAR_H*0.5f},cp_control_mix(0xffffffffu,solid_argb,clamp(color->a,0,1)));

    bool slider_changed=old_h!=p->h||old_s!=p->s||old_v!=p->v||old.a!=color->a;
    if(slider_changed)*color=hsv(p->h,p->s,p->v,clamp(color->a,0,1));
    bool changed=slider_changed;

    if(show_hex){
        uint32_t cur_argb=cp_color_argb(*color);
        cp_rect prev_r={hex_r.x,hex_r.y,hex_h,hex_h};
        cp_rect inp_r={hex_r.x+hex_h+8.0f,hex_r.y,fmaxf(hex_r.w-hex_h-8.0f,1.0f),hex_h};
        cp_checker(u->canvas,prev_r,hex_h*0.25f,0xffffffffu,0xffd4d4d8u);
        cp_rounded(u->canvas,prev_r,u->theme.radius,cur_argb);
        cp_round_corners(u->canvas,prev_r,u->theme.radius,around);
        {const float pvr[4]={u->theme.radius,u->theme.radius,u->theme.radius,u->theme.radius};cp_border_styled(u->canvas,prev_r,pvr,1.0f,u->theme.border,CP_BORDER_SOLID,0,0);}
        uint64_t hex_id=cp_ui_id(u,sub(id,4));
        if(u->focus!=hex_id||slider_changed||p->last_argb!=cur_argb||!p->hex[0]){
            snprintf(p->hex,sizeof p->hex,"#%02X%02X%02X%02X",(cur_argb>>16)&255,(cur_argb>>8)&255,cur_argb&255,(cur_argb>>24)&255);
            p->last_argb=cur_argb;
        }
        cp_font_desc saved_font=u->font;float saved_sz=u->theme.font_size;
        cp_set_font(u,"Consolas",saved_font.weight,false);
        u->theme.font_size=u->theme.font_size_sm;
        bool hex_edited=cp_text_input(u,sub(id,4),inp_r,p->hex,sizeof p->hex);
        u->theme.font_size=saved_sz;
        cp_set_font(u,saved_font.family,saved_font.weight,saved_font.italic);
        if(hex_edited){
            cp_color parsed={0};
            if(parse_hex_color(p->hex,color->a,&parsed)){
                *color=parsed;rgb_to_hsv(parsed,&p->h,&p->s,&p->v);
                p->last_argb=cp_color_argb(*color);changed=true;
            }
        }
    }
    p->last=*color;return changed;
}
typedef struct {float scroll_x;cp_wheel_glide glide;size_t last_selected;bool initialized;} tabs_state;
static void tabs_reveal(tabs_state *st,float x0,float w,float view_w,float max_sx){
    if(x0<st->scroll_x)st->scroll_x=x0;
    else if(x0+w>st->scroll_x+view_w)st->scroll_x=x0+w-view_w;
    st->scroll_x=clamp(st->scroll_x,0.0f,max_sx);
    cp_wheel_glide_settle(&st->glide);
}
cp_tabs_result cp_tabs_ex(cp_ui *u,uint64_t id,cp_rect r,const char *const *labels,size_t count,size_t *selected,cp_tabs_options options){
    cp_tabs_result res={false,SIZE_MAX};
    if(!u||!u->canvas||!labels||!selected||!count||!valid(r)||count>1000000||count>SIZE_MAX/(2*sizeof(float)))return res;
    if(*selected>=count){
        size_t fallback=0;
        for(size_t i=count;i>0;i--)if(!(options.disabled&&options.disabled[i-1])){fallback=i-1;break;}
        *selected=fallback;
    }
    tabs_state *st=cp_local(u,sub(id,UINT64_C(0x7461627374617465)),sizeof *st,NULL,NULL,NULL);
    float stack_geom[128],*geom=count<=64?stack_geom:malloc(count*2*sizeof(float));
    if(!geom){u->failed=true;return res;}
    float *widths=geom,*xpos=geom+count,total_nat=0.0f;
    for(size_t i=0;i<count;i++){
        float tw=(labels[i]&&u->text_backend)?u->text_backend(u->text_user,u->canvas,(cp_rect){0,0,10000.0f,r.h},labels[i],u->theme.font_size,u->theme.text,false):(labels[i]?(float)strlen(labels[i])*u->theme.font_size*0.55f:0.0f);
        if(!isfinite(tw)||tw<0.0f)tw=0.0f;
        widths[i]=fmaxf(tw+24.0f+(options.closable?22.0f:0.0f),48.0f);
        total_nat+=widths[i];
    }
    bool overflow=total_nat>r.w;
    float cur_x=0.0f;
    if(!overflow){
        float ew=r.w/(float)count;
        for(size_t i=0;i<count;i++){widths[i]=ew;xpos[i]=cur_x;cur_x+=ew;}
        if(st){st->scroll_x=0.0f;cp_wheel_glide_settle(&st->glide);}
    }else{
        for(size_t i=0;i<count;i++){xpos[i]=cur_x;cur_x+=widths[i];}
    }
    float max_sx=overflow?fmaxf(total_nat-r.w,0.0f):0.0f;
    if(st){
        if(!st->initialized||st->last_selected!=*selected){
            if(overflow)tabs_reveal(st,xpos[*selected],widths[*selected],r.w,max_sx);
            st->last_selected=*selected;st->initialized=true;
        }
        if(cp_wheel_should_settle(u))cp_wheel_glide_settle(&st->glide);
        if(overflow&&!u->disabled&&(!u->modal_id||u->popup_scope==u->modal_id)&&cp_hit(u,r)){
            float hw=u->input.wheel_x!=0.0f?u->input.wheel_x:u->input.wheel;
            bool from_x=u->input.wheel_x!=0.0f;
            if(hw!=0.0f){
                float step_px=cp_wheel_step_px(u,r.w,true,true),delta=-hw*step_px;
                if(cp_wheel_is_notch(hw)&&u->theme.motion>0.0f){
                    if((delta<0.0f&&st->scroll_x>0.0f)||(delta>0.0f&&st->scroll_x<max_sx)||st->glide.active){
                        cp_wheel_glide_notch(&st->glide,delta,u->input.wheel_time,u->time,u->dt);
                        if(from_x)u->input.wheel_x=0.0f;else u->input.wheel=0.0f;
                        u->repaint=true;
                    }
                }else{
                    cp_wheel_glide_settle(&st->glide);
                    st->scroll_x=clamp(st->scroll_x+delta,0.0f,max_sx);
                    if(from_x)u->input.wheel_x=0.0f;else u->input.wheel=0.0f;
                    u->repaint=true;
                }
            }
            if(u->input.scroll_px_x!=0.0f){cp_wheel_glide_settle(&st->glide);st->scroll_x=clamp(st->scroll_x+u->input.scroll_px_x,0.0f,max_sx);u->input.scroll_px_x=0.0f;u->repaint=true;}
        }
        st->scroll_x=clamp(st->scroll_x,0.0f,max_sx);
        if(overflow&&!u->disabled&&(!u->modal_id||u->popup_scope==u->modal_id))cp_wheel_glide_advance(&st->glide,u,&st->scroll_x,max_sx);
        else cp_wheel_glide_settle(&st->glide);
    }
    float draw_sx=(overflow&&st&&u->canvas->scale>0.0f)?roundf(st->scroll_x*u->canvas->scale)/u->canvas->scale:(overflow&&st?st->scroll_x:0.0f);
    cp_access_group group=cp_access_group_begin(u,id,CP_ACCESS_TABLIST,r,"",CP_ACCESS_SELECTION_CONTAINER|CP_ACCESS_SELECTION_REQUIRED);
    cp_irect bar_clip=cp_clip_push(u->canvas,r);
    bool moved=false,del_key=u->input.delete_key;
    for(size_t k=0;k<u->input.key_count&&k<32;k++){
        if(u->input.keys[k].key==CP_KEY_DELETE&&!(u->input.keys[k].mods&(CP_MOD_CTRL|CP_MOD_ALT|CP_MOD_CMD)))del_key=true;
    }
    for(size_t i=0;i<count;i++){
        bool dis=options.disabled&&options.disabled[i];
        cp_rect tab={r.x+xpos[i]-draw_sx,r.y,widths[i],r.h};
        cp_rect close_r={tab.x+tab.w-20.0f,tab.y+(tab.h-16.0f)*0.5f,16.0f,16.0f};
        cp_response cr={0};
        if(options.closable&&!dis){
            cr=cp_respond_ex(u,sub(id,UINT64_C(0x746162636c)+i),close_r,false);
            if(cr.hovered)u->cursor=CP_CURSOR_POINTER;
        }
        bool old_en=cp_ui_set_enabled(u,!u->disabled&&!dis);
        cp_response response=cp_respond(u,sub(id,i+1),tab);
        cp_ui_set_enabled(u,old_en);
        if(cr.clicked&&res.closed==SIZE_MAX){res.closed=i;u->repaint=true;}
        if(options.closable&&!dis&&!u->disabled&&(!u->modal_id||u->popup_scope==u->modal_id)&&u->input.middle_released&&cp_hit(u,tab)&&res.closed==SIZE_MAX){res.closed=i;u->repaint=true;}
        if(options.closable&&!dis&&response.focused&&del_key&&res.closed==SIZE_MAX){res.closed=i;u->repaint=true;}
        if(!dis&&response.clicked&&*selected!=i){*selected=i;res.changed=true;}
        cp_access_put(u,sub(id,i+1),CP_ACCESS_TAB,tab,labels[i],"",0,0,0,(*selected==i?CP_ACCESS_SELECTED:0)|(dis?CP_ACCESS_DISABLED:0));
        if(response.focused&&!moved&&(u->input.right||u->input.left)){
            int dir=u->input.right?1:-1;size_t next=i;
            for(size_t step=0;step<count;step++){next=(next+count+(size_t)dir)%count;if(!(options.disabled&&options.disabled[next]))break;}
            if(!(options.disabled&&options.disabled[next])&&next!=*selected){*selected=next;u->focus=cp_ui_id(u,sub(id,next+1));u->focus_seen=true;u->focus_visible=true;u->repaint=true;res.changed=true;moved=true;}
        }
        float hov=cp_control_fade(u,sub(id,UINT64_C(0x74616268)+i),response.hovered&&!dis&&!u->disabled);
        if(hov>0.0f)cp_rounded(u->canvas,tab,u->theme.radius_sm,cp_control_alpha(u->theme.hover,hov));
        uint32_t fg=dis?cp_control_alpha(u->theme.muted,u->theme.disabled_opacity):cp_control_mix(u->theme.muted,u->theme.text,fmaxf(i==*selected?1.0f:0.0f,hov));
        cp_rect text_r={tab.x+6.0f,tab.y,fmaxf(tab.w-(options.closable?26.0f:12.0f),1.0f),tab.h};
        cp_control_text_aligned(u,u->canvas,text_r,labels[i],u->theme.font_size,fg,1);
        if(options.closable){
            if(!dis&&cr.hovered)cp_rounded(u->canvas,close_r,u->theme.radius_sm,u->theme.hover);
            uint32_t cc=dis?cp_control_alpha(u->theme.muted,u->theme.disabled_opacity):(cr.hovered?u->theme.text:u->theme.muted);
            cp_icon_draw_snapped(u->canvas,cp_icon_find("Close"),(cp_rect){close_r.x+3.0f,close_r.y+3.0f,10.0f,10.0f},cc);
            if(!dis)cp_tooltip(u,sub(id,UINT64_C(0x7461626374)+i),close_r,u->locale.close,0.5f);
        }
    }
    if(overflow&&st&&(res.changed||st->last_selected!=*selected)){
        tabs_reveal(st,xpos[*selected],widths[*selected],r.w,max_sx);
        st->last_selected=*selected;
        draw_sx=u->canvas->scale>0.0f?roundf(st->scroll_x*u->canvas->scale)/u->canvas->scale:st->scroll_x;
    }
    float ix=cp_animate_length(u,sub(id,UINT64_C(0x7461626978)),xpos[*selected],5.0f/3.0f),iw=cp_animate_length(u,sub(id,UINT64_C(0x7461626977)),widths[*selected],5.0f/3.0f);
    cp_fill_rect(u->canvas,cp_snap_rule((cp_rect){r.x+ix-draw_sx,r.y+r.h-2.0f,iw,2.0f},u->canvas->scale),u->theme.accent);
    cp_clip_pop(u->canvas,bar_clip);
    cp_access_group_end(u,group);
    for(size_t i=0;i<count;i++){cp_access_flags(u,cp_ui_id(u,sub(id,i+1)),CP_ACCESS_SELECTED,*selected==i?CP_ACCESS_SELECTED:0);cp_access_set_position(u,cp_ui_id(u,sub(id,i+1)),count,i+1,0);}
    if(geom!=stack_geom)free(geom);
    return res;
}
bool cp_tabs(cp_ui *u,uint64_t id,cp_rect r,const char *const *labels,size_t count,size_t *selected){
    return cp_tabs_ex(u,id,r,labels,count,selected,(cp_tabs_options){0}).changed;
}
bool cp_toggle_group(cp_ui *u,uint64_t id,cp_rect r,const char *const *labels,size_t count,bool *selected){
    if(!labels||!selected||!count||count>1000000)return false;bool changed=false;
    for(size_t i=0;i<count;i++)changed|=cp_toggle(u,sub(id,i+1),(cp_rect){r.x+r.w*(float)i/(float)count,r.y,r.w/(float)count-2,r.h},labels[i],selected+i);return changed;
}
static void draw_chevron(cp_canvas *c,cp_rect box,float angle,uint32_t color){
    float s=sinf(angle),cs=cosf(angle),cx=box.x+box.w*0.5f,cy=box.y+box.h*0.5f;
    cp_point a={cx+(-2.0f)*cs-(-4.0f)*s,cy+(-2.0f)*s+(-4.0f)*cs};
    cp_point b={cx+2.0f*cs,cy+2.0f*s};
    cp_point d={cx+(-2.0f)*cs-4.0f*s,cy+(-2.0f)*s+4.0f*cs};
    cp_line(c,a,b,1.5f,color);
    cp_line(c,b,d,1.5f,color);
}
static cp_response accordion_header_respond(cp_ui *u,uint64_t id,cp_rect header,const char *label,bool *open){
    cp_response response=cp_respond(u,id,header);
    if(response.clicked)*open=!*open;
    if(response.focused&&u->input.right)*open=true;
    if(response.focused&&u->input.left)*open=false;
    if(!u->disabled&&u->input.access_expand==response.id&&*open!=u->input.access_expanded){*open=u->input.access_expanded;u->repaint=true;}
    cp_access_put(u,id,CP_ACCESS_BUTTON,header,label,"",0,0,0,*open?CP_ACCESS_EXPANDED:CP_ACCESS_COLLAPSED);
    return response;
}
static void accordion_header_draw(cp_ui *u,uint64_t id,cp_rect header,const char *label,cp_response response,float rev){
    cp_rect item_box={header.x,header.y+4.0f,header.w,fmaxf(header.h-8.0f,1.0f)};
    float hov=cp_control_fade(u,sub(id,0x6163686f),response.hovered&&!u->disabled);
    if(hov>0.0f)cp_rounded(u->canvas,item_box,u->theme.radius_sm,cp_control_alpha(u->theme.hover,hov));
    float ring=cp_control_fade(u,sub(id,0x61637269),response.focused&&u->focus_visible);
    if(ring>0.0f)cp_control_stroke(u->canvas,item_box,u->theme.radius_sm,2.0f,cp_control_alpha(u->theme.ring,ring));
    float pad=u->theme.spacing,arrow_sz=10.0f;
    cp_font_desc prev_font=u->font;
    cp_set_font(u,prev_font.family,500,prev_font.italic);
    cp_label(u,(cp_rect){header.x+pad,header.y,fmaxf(header.w-pad*2.0f-arrow_sz-8.0f,1.0f),header.h},label,u->theme.text);
    cp_set_font(u,prev_font.family,prev_font.weight,prev_font.italic);
    cp_rect ar={header.x+header.w-pad-arrow_sz,header.y+(header.h-arrow_sz)*0.5f,arrow_sz,arrow_sz};
    draw_chevron(u->canvas,ar,1.57079632679f+rev*3.14159265359f,u->theme.muted);
}
bool cp_collapsible(cp_ui *u,uint64_t id,cp_rect header,const char *label,bool *open){
    if(!open)return false;cp_response response=cp_respond(u,id,header);
    if(response.clicked)*open=!*open;if(response.focused&&u->input.right)*open=true;if(response.focused&&u->input.left)*open=false;
    if(!u->disabled&&u->input.access_expand==response.id&&*open!=u->input.access_expanded){*open=u->input.access_expanded;u->repaint=true;}
    cp_access_put(u,id,CP_ACCESS_BUTTON,header,label,"",0,0,0,*open?CP_ACCESS_EXPANDED:CP_ACCESS_COLLAPSED);
    float hov=cp_control_fade(u,sub(id,0x636f6c68),response.hovered&&!u->disabled);
    if(hov>0.0f)cp_rounded(u->canvas,header,u->theme.radius_sm,cp_control_alpha(u->theme.hover,hov));
    float ring=cp_control_fade(u,sub(id,0x636f6c72),response.focused&&u->focus_visible);
    if(ring>0.0f)cp_control_stroke(u->canvas,header,u->theme.radius_sm,2.0f,cp_control_alpha(u->theme.ring,ring));
    float turn=cp_animate_value(u,sub(id,0x636f6c74),*open?1.0f:0.0f,cp_motion_make(u->theme.motion*(5.0f/3.0f)));
    draw_chevron(u->canvas,(cp_rect){header.x,header.y+(header.h-16.0f)*0.5f,16.0f,16.0f},turn*1.57079632679f,u->theme.muted);
    header.x+=24.0f;header.w=fmaxf(header.w-24.0f,1.0f);cp_label(u,header,label,u->theme.text);return *open;
}
bool cp_accordion(cp_ui *u,uint64_t id,cp_rect r,const char *const *labels,size_t n,int *open_item){
    if(!labels||!open_item||!n||n>1000000)return false;int before=*open_item;
    for(size_t i=0;i<n;i++){
        bool open=before==(int)i,previous=open;
        cp_rect row={r.x,r.y+r.h*(float)i/(float)n,r.w,r.h/(float)n};
        if(i>0)cp_fill_rect(u->canvas,(cp_rect){row.x,row.y,row.w,1.0f},u->theme.border);
        cp_response resp=accordion_header_respond(u,sub(id,i+1),row,labels[i],&open);
        if(open!=previous){*open_item=open?(int)i:-1;u->repaint=true;}
        float rev=cp_animate_value(u,sub(id,UINT64_C(0x616363)+i),open?1.0f:0.0f,cp_motion_make(u->theme.motion*(5.0f/3.0f)));
        accordion_header_draw(u,sub(id,i+1),row,labels[i],resp,rev);
    }
    return before!=*open_item;
}
bool cp_accordion_ex(cp_ui *u,uint64_t id,cp_rect r,const char *const *labels,const char *const *bodies,size_t n,int *open_item){
    if(!labels||!open_item||!n||n>1000000)return false;
    if(!bodies)return cp_accordion(u,id,r,labels,n,open_item);
    float header_h=fminf(u->theme.row_height+8.0f,r.h/(float)n),body_max=fmaxf(0.0f,r.h-header_h*(float)n),cur_y=r.y;
    float pad=u->theme.spacing,body_w=fmaxf(r.w-2.0f*pad,1.0f);
    float line_h=ceilf(u->theme.font_size_sm*1.45f),bottom_pad=u->theme.spacing+2.0f;
    int before=*open_item;
    for(size_t i=0;i<n;i++){
        if(i>0)cp_fill_rect(u->canvas,(cp_rect){r.x,cur_y,r.w,1.0f},u->theme.border);
        bool open=before==(int)i,previous=open;
        cp_rect hdr={r.x,cur_y,r.w,header_h};
        cp_response resp=accordion_header_respond(u,sub(id,i+1),hdr,labels[i],&open);
        if(open!=previous){*open_item=open?(int)i:-1;u->repaint=true;}
        float rev=cp_animate_value(u,sub(id,UINT64_C(0x616363)+i),open?1.0f:0.0f,cp_motion_make(u->theme.motion*(5.0f/3.0f)));
        accordion_header_draw(u,sub(id,i+1),hdr,labels[i],resp,rev);
        cur_y+=header_h;
        float nat_h=line_h+bottom_pad;
        if(bodies[i]&&*bodies[i]){
            int nl=1;for(const char *p=bodies[i];*p;p++)if(*p=='\n')nl++;
            float tw=u->text_backend?u->text_backend(u->text_user,u->canvas,(cp_rect){0,0,100000,line_h},bodies[i],u->theme.font_size_sm,u->theme.muted,false):(float)strlen(bodies[i])*u->theme.font_size_sm*0.55f;
            int wlines=(int)ceilf(fmaxf(tw,1.0f)/body_w);if(wlines<1)wlines=1;
            int lines=nl>wlines?nl:wlines;
            nat_h=(float)lines*line_h+bottom_pad;
        }
        float bh=fminf(nat_h,body_max)*rev;
        if(bh>1.0f&&bodies[i]){
            cp_rect clip_r={r.x,cur_y,r.w,bh};
            cp_rect br={r.x+pad,cur_y,body_w,fminf(line_h,bh)};
            cp_irect prev=cp_clip_push(u->canvas,clip_r);
            cp_control_text(u,u->canvas,br,bodies[i],u->theme.font_size_sm,cp_control_alpha(u->theme.muted,rev));
            cp_clip_pop(u->canvas,prev);
            cur_y+=bh;
        }
    }
    return before!=*open_item;
}
void cp_badge(cp_ui *u,cp_rect r,const char *s,cp_tone tone){uint32_t c=cp_tone_color(u,tone);cp_rounded(u->canvas,r,fminf(r.w,r.h)*0.5f,alpha(c,0.16f));cp_control_text_aligned(u,u->canvas,(cp_rect){r.x+8,r.y,fmaxf(r.w-16,1),r.h},s,u->theme.font_size_sm,c,1);}
void cp_alert(cp_ui *u,cp_rect r,const char *title,const char *body,cp_tone tone){
    uint32_t c=cp_tone_color(u,tone);cp_rounded(u->canvas,r,u->theme.radius,alpha(c,0.1f));cp_fill_rect(u->canvas,(cp_rect){r.x,r.y,3,r.h},c);
    text_inset(u,(cp_rect){r.x,r.y,r.w,fminf(32,r.h)},title,c);if(body&&r.h>32)text_inset(u,(cp_rect){r.x,r.y+32,r.w,r.h-32},body,u->theme.text);
}
void cp_kbd(cp_ui *u,cp_rect r,const char *label){
    if(!u||!u->canvas||!valid(r))return;
    cp_rounded(u->canvas,r,u->theme.radius_sm,u->theme.hover);
    if(!label||!*label)return;
    cp_font_desc saved=u->font;
    cp_set_font(u,saved.family,500,false);
    cp_control_text_aligned(u,u->canvas,(cp_rect){r.x+4,r.y,fmaxf(r.w-8,1),r.h},label,u->theme.font_size_sm,u->theme.muted,1);
    cp_set_font(u,saved.family,saved.weight,saved.italic);
}
cp_size cp_text_size(cp_ui *u,const char *utf8,float font_size,int weight){
    if(!u)return (cp_size){0,0};
    float sz=font_size>0.0f?font_size:u->theme.font_size;
    float h=ceilf(sz*1.35f);
    if(!utf8||!*utf8)return (cp_size){0.0f,h};
    cp_font_desc saved=u->font;bool ch_w=weight>0&&weight!=saved.weight;
    if(ch_w)cp_set_font(u,saved.family,weight,saved.italic);
    float w=u->text_backend?u->text_backend(u->text_user,u->canvas,(cp_rect){0,0,100000,h},utf8,sz,u->theme.text,false):(float)strlen(utf8)*sz*0.5f;
    if(ch_w)cp_set_font(u,saved.family,saved.weight,saved.italic);
    return (cp_size){(!isfinite(w)||w<0.0f)?0.0f:ceilf(w),h};
}
cp_size cp_badge_size(cp_ui *u,const char *label){
    if(!u)return (cp_size){0,0};
    cp_size t=cp_text_size(u,label,u->theme.font_size_sm,0);
    return (cp_size){t.w+16.0f,t.h+4.0f};
}
cp_size cp_kbd_size(cp_ui *u,const char *label){
    if(!u)return (cp_size){0,0};
    float cap=u->theme.font_size_sm+8.0f;
    cp_size t=cp_text_size(u,label,u->theme.font_size_sm,500);
    return (cp_size){fmaxf(cap,t.w+10.0f),cap};
}
cp_size cp_switch_size(cp_ui *u,const char *label){
    if(!u)return (cp_size){0,0};
    cp_size t=cp_text_size(u,label,u->theme.font_size,0);
    return (cp_size){36.0f+(t.w>0.0f?8.0f+t.w:0.0f),fmaxf(20.0f,t.h)};
}
cp_size cp_checkbox_size(cp_ui *u,const char *label){
    if(!u)return (cp_size){0,0};
    float d=u->theme.font_size+2.0f;cp_size t=cp_text_size(u,label,u->theme.font_size,0);
    return (cp_size){d+(t.w>0.0f?8.0f+t.w:0.0f),fmaxf(d,t.h)};
}
cp_size cp_radio_size(cp_ui *u,const char *label){return cp_checkbox_size(u,label);}
void cp_empty(cp_ui *u,cp_rect r,const char *title,const char *description){
    cp_icon_draw_snapped(u->canvas,cp_icon_find("Inbox"),(cp_rect){r.x+r.w*0.5f-20,r.y+r.h*0.5f-60,40,40},u->theme.muted);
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
void cp_separator(cp_ui *u,cp_rect r){cp_fill_rect(u->canvas,cp_snap_rule(r,u->canvas->scale),u->theme.border);}
void cp_vertical_separator(cp_ui *u,cp_rect r){
    if(!u||!u->canvas||!valid(r))return;
    cp_rect bar=r.w>1.0f?(cp_rect){r.x+(r.w-1.0f)*0.5f,r.y,1.0f,r.h}:r;
    cp_fill_rect(u->canvas,cp_snap_rule(bar,u->canvas->scale),u->theme.border);
}
bool cp_sidebar_item(cp_ui *u,uint64_t id,cp_rect r,const char *label,bool selected){
    cp_response response=cp_respond(u,id,r);cp_theme t=u->theme;
    float on=cp_animate_value(u,sub(id,UINT64_C(0x736964656f6e)),selected?1.f:0.f,cp_motion_make(t.motion));
    float hov=cp_control_fade(u,sub(id,UINT64_C(0x73696465686f)),response.hovered&&!u->disabled);
    float ring=cp_control_fade(u,sub(id,UINT64_C(0x736964657269)),response.focused&&u->focus_visible);
    float lit=fmaxf(on,hov*0.5f);
    if(lit>0.0f)cp_rounded(u->canvas,r,t.radius_sm,cp_control_alpha(t.hover,lit));
    if(ring>0.0f)cp_control_stroke(u->canvas,(cp_rect){r.x-1.5f,r.y-1.5f,r.w+3.0f,r.h+3.0f},t.radius_sm+1.5f,2.0f,cp_control_alpha(t.ring,ring));
    cp_access_put(u,id,CP_ACCESS_LISTITEM,r,label,"",0,0,0,selected?CP_ACCESS_SELECTED:0);
    text_inset(u,r,label,t.text);return response.clicked;
}
void cp_avatar(cp_ui *u,cp_rect r,const char *initials,uint32_t background){cp_circle(u->canvas,(cp_point){r.x+r.w*0.5f,r.y+r.h*0.5f},fminf(r.w,r.h)*0.5f,background);cp_control_text_aligned(u,u->canvas,r,initials,u->theme.font_size,u->theme.text,1);}
static bool same_date(cp_date a,cp_date b){return a.year==b.year&&a.month==b.month&&a.day==b.day;}
static bool date_allowed(cp_date d,cp_calendar_options o){
    int64_t ds=cp_date_days(d);
    if(o.has_min&&ds<cp_date_days(o.min))return false;
    if(o.has_max&&ds>cp_date_days(o.max))return false;
    int wd=cp_date_weekday(d);
    if(wd>=0&&wd<7&&(o.disabled_weekdays&(1u<<wd)))return false;
    if(o.disabled_dates){for(size_t i=0;i<o.disabled_date_count;i++)if(same_date(d,o.disabled_dates[i]))return false;}
    if(o.is_disabled&&o.is_disabled(d,o.disabled_user))return false;
    return true;
}
static cp_date date_clamp(cp_date d,cp_calendar_options o){int64_t ds=cp_date_days(d);if(o.has_min&&ds<cp_date_days(o.min))return o.min;if(o.has_max&&ds>cp_date_days(o.max))return o.max;return d;}
static bool calendar_impl(cp_ui *u,uint64_t id,cp_rect r,cp_date *month,cp_date *selected,cp_date start,cp_date end,bool ranged,cp_calendar_options opt){
    if(!month||!selected||!valid(r)||r.w<140||r.h<140||!cp_date_month_days(month->year,month->month))return false;
    month->day=1;cp_rect previous={r.x,r.y,32,28},next={r.x+r.w-32,r.y,32,28};
    size_t before=cp_access_build_count(u);if(cp_button_ex(u,sub(id,1),previous,u->locale.previous_month,(cp_button_options){.variant=CP_BUTTON_GHOST,.size=CP_SIZE_SMALL,.icon="ChevronLeft",.icon_only=true}))*month=cp_date_add_months(*month,-1);
    cp_tooltip(u,sub(id,0x63616c7431),previous,u->locale.previous_month,0.5f);
    cp_access_annotate_field(u,before,u->locale.previous_month,NULL,0);before=cp_access_build_count(u);
    if(cp_button_ex(u,sub(id,2),next,u->locale.next_month,(cp_button_options){.variant=CP_BUTTON_GHOST,.size=CP_SIZE_SMALL,.icon="ChevronRight",.icon_only=true}))*month=cp_date_add_months(*month,1);
    cp_tooltip(u,sub(id,0x63616c7432),next,u->locale.next_month,0.5f);
    cp_access_annotate_field(u,before,u->locale.next_month,NULL,0);
    char name[512];cp_locale_month_heading(&u->locale,month->year,month->month,name,sizeof name);
    cp_font_desc saved_font=u->font;cp_set_font(u,saved_font.family,600,saved_font.italic);
    cp_control_text_aligned(u,u->canvas,(cp_rect){r.x+36,r.y,r.w-72,28},name,u->theme.font_size,u->theme.text,1);
    cp_set_font(u,saved_font.family,saved_font.weight,saved_font.italic);
    int first=u->locale.week_starts_on_sunday?6:0;float cell_w=r.w/7.0f,cell_h=(r.h-56.0f)/6.0f;
    for(int i=0;i<7;i++)cp_control_text_aligned(u,u->canvas,(cp_rect){r.x+i*cell_w,r.y+28,cell_w-2.0f,28.0f},u->locale.weekdays[(i+first)%7],u->theme.font_size_sm,u->theme.muted,1);
    int offset=(cp_date_weekday(*month)-first+7)%7;int64_t grid_start=cp_date_days(*month)-offset;
    cp_date today=cp_date_today();bool changed=false,nav_moved=false;
    int64_t rlo=cp_date_days(start),rhi=cp_date_days(end);if(rlo>rhi){int64_t sw=rlo;rlo=rhi;rhi=sw;}
    for(int at=0;at<42;at++){
        cp_date date=cp_date_from_days(grid_start+at);int64_t days=cp_date_days(date);
        bool outside=(date.year!=month->year||date.month!=month->month),allowed=date_allowed(date,opt);
        cp_rect cell={r.x+(at%7)*cell_w,r.y+56.0f+(at/7)*cell_h,cell_w-2.0f,cell_h-2.0f};
        uint64_t cid=sub(id,(uint64_t)days+UINT64_C(1000000));
        bool old_en=cp_ui_set_enabled(u,!u->disabled&&allowed);
        cp_response response=cp_respond(u,cid,cell);
        cp_ui_set_enabled(u,old_en);
        char accessible_date[11];cp_date_format(date,accessible_date);cp_access_put(u,cid,CP_ACCESS_BUTTON,cell,accessible_date,"",0,0,0,(same_date(*selected,date)?CP_ACCESS_SELECTED:0)|(!allowed?CP_ACCESS_DISABLED:0));
        if(response.clicked&&allowed){changed=ranged||!same_date(*selected,date);*selected=date;if(outside){*month=(cp_date){date.year,date.month,1};u->repaint=true;}}
        bool is_end=ranged?(days==rlo||days==rhi):same_date(*selected,date);
        bool in_range=ranged&&days>rlo&&days<rhi;
        if(ranged&&rlo!=rhi&&(is_end||in_range)){
            float bi=3.0f,bx=r.x+(at%7)*cell_w,bw=cell_w;
            if(days==rlo){bx+=cell_w*0.5f;bw=cell_w*0.5f;}else if(days==rhi){bw=cell_w*0.5f;}
            cp_fill_rect(u->canvas,(cp_rect){bx,cell.y+bi,bw,fmaxf(cell.h-2*bi,1.0f)},alpha(u->theme.accent,0.20f));
        }
        float sel_f=cp_control_fade(u,sub(cid,1),is_end);
        float hov_f=cp_control_fade(u,sub(cid,2),!is_end&&allowed&&response.hovered);
        if(sel_f>0.0f)cp_rounded(u->canvas,cell,u->theme.radius_sm,cp_control_alpha(u->theme.accent,sel_f));
        else if(hov_f>0.0f)cp_rounded(u->canvas,cell,u->theme.radius_sm,cp_control_alpha(u->theme.hover,hov_f));
        bool is_today=same_date(date,today);
        uint32_t fg=is_end?u->theme.accent_foreground:is_today?u->theme.accent:outside?u->theme.muted:u->theme.text;
        if(!allowed)fg=cp_control_alpha(fg,u->theme.disabled_opacity);
        char number[8];snprintf(number,sizeof number,"%d",date.day);
        if(is_today)cp_set_font(u,saved_font.family,600,saved_font.italic);
        cp_control_text_aligned(u,u->canvas,cell,number,u->theme.font_size,fg,1);
        if(is_today){cp_set_font(u,saved_font.family,saved_font.weight,saved_font.italic);if(cell.h>=22.0f)cp_circle(u->canvas,(cp_point){cell.x+cell.w*0.5f,cell.y+cell.h-4.0f},1.5f,is_end?u->theme.accent_foreground:u->theme.accent);}
        if(response.focused&&!nav_moved){
            cp_date target=date;bool step_k=false;int col=at%7,dir=0;
            if(u->input.left){target=cp_date_add_days(date,-1);step_k=true;dir=-1;}
            else if(u->input.right){target=cp_date_add_days(date,1);step_k=true;dir=1;}
            else if(u->input.up){target=cp_date_add_days(date,-7);step_k=true;dir=-1;}
            else if(u->input.down_key){target=cp_date_add_days(date,7);step_k=true;dir=1;}
            else if(u->input.home){target=cp_date_add_days(date,-col);step_k=true;dir=1;}
            else if(u->input.end){target=cp_date_add_days(date,6-col);step_k=true;dir=-1;}
            if(step_k){
                target=date_clamp(target,opt);
                for(int tries=0;tries<366&&!date_allowed(target,opt);tries++){
                    cp_date cand=date_clamp(cp_date_add_days(target,dir),opt);
                    if(same_date(cand,target))break;
                    target=cand;
                }
                if(date_allowed(target,opt)){*selected=target;*month=(cp_date){selected->year,selected->month,1};u->focus=cp_ui_id(u,sub(id,(uint64_t)cp_date_days(*selected)+UINT64_C(1000000)));u->focus_seen=true;u->focus_visible=true;u->repaint=true;changed=true;}
                nav_moved=true;
            }
        }
    }return changed;
}
bool cp_calendar_ex(cp_ui *u,uint64_t id,cp_rect r,cp_date *month,cp_date *selected,cp_calendar_options opt){return calendar_impl(u,id,r,month,selected,(cp_date){1,1,1},(cp_date){1,1,1},false,opt);}
bool cp_calendar(cp_ui *u,uint64_t id,cp_rect r,cp_date *month,cp_date *selected){return cp_calendar_ex(u,id,r,month,selected,(cp_calendar_options){0});}
bool cp_calendar_range_ex(cp_ui *u,uint64_t id,cp_rect r,cp_date *month,cp_date *start,cp_date *end,bool *choosing,cp_calendar_options opt){
    if(!start||!end||!choosing)return false;cp_date clicked=*choosing?*end:*start;
    if(!calendar_impl(u,id,r,month,&clicked,*start,*end,true,opt))return false;
    if(!*choosing){*start=*end=clicked;*choosing=true;}else{*end=clicked;if(cp_date_days(*end)<cp_date_days(*start)){cp_date swap=*start;*start=*end;*end=swap;}*choosing=false;}return true;
}
bool cp_calendar_range(cp_ui *u,uint64_t id,cp_rect r,cp_date *month,cp_date *start,cp_date *end,bool *choosing){return cp_calendar_range_ex(u,id,r,month,start,end,choosing,(cp_calendar_options){0});}
bool cp_segmented(cp_ui *u,uint64_t id,cp_rect r,const cp_segment_item *items,size_t count,size_t *selected){
    if(!u||!u->canvas||!items||!selected||!count||count>1000000||!valid(r))return false;
    if(*selected>=count)*selected=0;
    bool changed=false,moved=false;
    float inset=3.0f,inner_w=fmaxf(r.w-inset*2.0f,1.0f),inner_h=fmaxf(r.h-inset*2.0f,1.0f),seg_w=inner_w/(float)count;
    cp_rounded(u->canvas,r,u->theme.radius,u->theme.hover);
    cp_access_group group=cp_access_group_begin(u,id,CP_ACCESS_GROUP,r,"",CP_ACCESS_SELECTION_CONTAINER|CP_ACCESS_SELECTION_REQUIRED);
    for(size_t i=0;i<count;i++){
        cp_rect seg={r.x+inset+seg_w*(float)i,r.y+inset,seg_w,inner_h};
        cp_response resp=cp_respond(u,sub(id,i+1),seg);
        if(resp.clicked&&*selected!=i){*selected=i;changed=true;}
        if(resp.focused){
            if(!moved){
                size_t next=*selected;
                if(u->input.right||u->input.down_key)next=(i+1)%count;
                else if(u->input.left||u->input.up)next=(i+count-1)%count;
                else if(u->input.home)next=0;
                else if(u->input.end)next=count-1;
                if(next!=*selected){*selected=next;u->focus=cp_ui_id(u,sub(id,next+1));u->focus_seen=true;u->focus_visible=true;u->repaint=true;changed=true;moved=true;}
            }
        }
    }
    float reveal=5.0f/3.0f;
    float ix=cp_animate_length(u,sub(id,UINT64_C(0x73656778)),r.x+inset+seg_w*(float)(*selected),reveal);
    float iw=cp_animate_length(u,sub(id,UINT64_C(0x73656777)),seg_w,reveal);
    cp_rect card={ix,r.y+inset,iw,inner_h};
    float card_r=u->theme.radius_sm;
    cp_shadow(u->canvas,(cp_rect){card.x,card.y+1.0f,card.w,card.h},card_r,4.0f,u->theme.shadow);
    cp_rounded(u->canvas,card,card_r,u->theme.surface);
    for(size_t i=0;i<count;i++){
        cp_rect seg={r.x+inset+seg_w*(float)i,r.y+inset,seg_w,inner_h};
        const char *label=items[i].label?items[i].label:"";
        bool checked=(*selected==i);
        bool seg_hovered=!u->disabled&&!u->input.touch&&cp_hit(u,seg);
        bool seg_focused=!u->disabled&&(!u->modal_id||u->popup_scope==u->modal_id)&&u->focus==cp_ui_id(u,sub(id,i+1));
        float ring=cp_control_fade(u,sub(id,UINT64_C(0x73656772)+i),seg_focused&&u->focus_visible);
        if(ring>0.0f)cp_control_stroke(u->canvas,(cp_rect){seg.x-1.5f,seg.y-1.5f,seg.w+3.0f,seg.h+3.0f},card_r+1.5f,2.0f,cp_control_alpha(u->theme.ring,ring));
        cp_access_put(u,sub(id,i+1),CP_ACCESS_RADIO,seg,label,"",0,0,0,checked?CP_ACCESS_CHECKED:0);
        float on=cp_animate_value(u,sub(id,UINT64_C(0x7365676f)+i),checked?1.0f:0.0f,cp_motion_make(u->theme.motion));
        float hov=cp_animate_value(u,sub(id,UINT64_C(0x73656768)+i),seg_hovered?1.0f:0.0f,cp_motion_make(u->theme.motion));
        uint32_t fg=cp_control_mix(u->theme.muted,u->theme.text,fmaxf(on,hov));
        float bw=items[i].badge&&*items[i].badge?fminf(34.0f,seg.w*0.35f):0.0f;
        if(bw>12.0f){
            cp_badge(u,(cp_rect){seg.x+seg.w-bw-4.0f,seg.y+(seg.h-18.0f)*0.5f,bw,18.0f},items[i].badge,checked?CP_ACCENT:CP_NEUTRAL);
            seg.w=fmaxf(seg.w-bw-6.0f,0.0f);
        }
        bool has_icon=items[i].icon&&*items[i].icon;
        float isz=has_icon?fminf(16.0f,inner_h-4.0f):0.0f,gap=has_icon?6.0f:0.0f;
        float tw=u->text_backend?u->text_backend(u->text_user,u->canvas,(cp_rect){0,0,seg.w,seg.h},label,u->theme.font_size,fg,false):(float)strlen(label)*7.0f;
        float total=fminf(seg.w,isz+gap+tw),sx=seg.x+fmaxf(0.0f,(seg.w-total)*0.5f);
        if(has_icon){cp_icon_draw_snapped(u->canvas,cp_icon_find(items[i].icon),(cp_rect){sx,seg.y+(seg.h-isz)*0.5f,isz,isz},fg);sx+=isz+gap;}
        cp_control_text(u,u->canvas,(cp_rect){sx,seg.y,fmaxf(1.0f,seg.x+seg.w-sx),seg.h},label,u->theme.font_size,fg);
    }
    cp_access_group_end(u,group);
    for(size_t i=0;i<count;i++){
        uint64_t sid=cp_ui_id(u,sub(id,i+1));
        cp_access_flags(u,sid,CP_ACCESS_CHECKED,*selected==i?CP_ACCESS_CHECKED:0);
        cp_access_set_position(u,sid,count,i+1,0);
    }
    return changed;
}
