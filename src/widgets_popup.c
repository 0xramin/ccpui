#include "c_port_widgets.h"
#include "c_port_draw.h"
#include "c_port_edit.h"
#include "c_port_access.h"
#include "c_port_style.h"
#include "c_port_scene.h"
#include "c_port_effects.h"
#include "c_port_theme.h"
#include "control_visual.h"
#include "menu_internal.h"
#include "grapheme.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include <stdlib.h>
static uint64_t sub(uint64_t id,uint64_t slot){uint64_t result=cp_id_u64(id,slot);return result?result:1;}
static bool close_button(cp_ui *u,uint64_t id,cp_rect rect){size_t from=cp_access_build_count(u);bool clicked=cp_button_ex(u,id,rect,u->locale.close,(cp_button_options){.variant=CP_BUTTON_GHOST,.size=CP_SIZE_SMALL,.icon="Close",.icon_only=true});cp_access_annotate_field(u,from,u->locale.close,NULL,0);return clicked;}
static bool inside(cp_rect r,float x,float y){return x>=r.x&&y>=r.y&&x<r.x+r.w&&y<r.y+r.h;}
static const float POPUP_REVEAL=5.0f/3.0f;
static const float DIALOG_RISE=8.0f;
typedef enum {POPUP_ANIM_FADE,POPUP_ANIM_DIALOG,POPUP_ANIM_SHEET_LEFT,POPUP_ANIM_SHEET_RIGHT,POPUP_ANIM_SHEET_TOP,POPUP_ANIM_SHEET_BOTTOM,POPUP_ANIM_DRAWER} popup_anim_kind;
typedef struct {
    uint64_t restore_focus;
    bool restore_focus_visible,was_open,settled_open,capturing;
    bool *open_ptr;
    cp_rect last_rect,layer_rect;
    size_t overlay_mark;
    float fade,dx,dy,anim_factor,shadow_blur,shadow_y,radius,drawer_drag;
    uint32_t shadow_color;
    popup_anim_kind anim_kind;
    cp_layer layer;
} popup_state;
static void popup_drop(void *data,void *user){(void)user;popup_state *s=data;cp_layer_dispose(&s->layer);}
static popup_state *popup_get_state(cp_ui *u,uint64_t resolved){
    uint64_t saved=u->scope;unsigned depth=u->scope_depth;u->scope=0;u->scope_depth=0;
    popup_state *s=cp_local(u,sub(resolved,UINT64_C(0x706f707570)),sizeof *s,NULL,popup_drop,NULL);
    u->scope=saved;u->scope_depth=depth;return s;
}
static float popup_fade_with(cp_ui *u,uint64_t resolved,bool on,float factor){
    uint64_t saved=u->scope;unsigned depth=u->scope_depth;u->scope=0;u->scope_depth=0;
    float fade=cp_control_fade_slower(u,sub(resolved,0x70666164),on,factor);
    u->scope=saved;u->scope_depth=depth;return fade;
}
static cp_rect popup_box_bounds(cp_rect r){return (cp_rect){r.x-1.0f,r.y-1.0f,r.w+2.0f,r.h+2.0f};}
static uint32_t popup_modal_shadow(const cp_ui *u){
    float a=fminf(1.0f,((float)(u->theme.shadow>>24)/255.0f)*2.5f);
    return cp_control_alpha(u->theme.shadow,a);
}
static void popup_anim_offset(popup_anim_kind kind,cp_rect r,float fade,float drawer_drag,float *out_dx,float *out_dy){
    float away=1.0f-fade;
    switch(kind){
    case POPUP_ANIM_DIALOG:*out_dx=0.0f;*out_dy=away*DIALOG_RISE;break;
    case POPUP_ANIM_SHEET_LEFT:*out_dx=-away*(r.w+8.0f);*out_dy=0.0f;break;
    case POPUP_ANIM_SHEET_RIGHT:*out_dx=away*(r.w+8.0f);*out_dy=0.0f;break;
    case POPUP_ANIM_SHEET_TOP:*out_dx=0.0f;*out_dy=-away*(r.h+8.0f);break;
    case POPUP_ANIM_SHEET_BOTTOM:*out_dx=0.0f;*out_dy=away*(r.h+8.0f);break;
    case POPUP_ANIM_DRAWER:*out_dx=0.0f;*out_dy=away*fmaxf(r.h-drawer_drag,0.0f);break;
    default:*out_dx=0.0f;*out_dy=0.0f;break;
    }
}
static cp_popup_token popup_begin_anim(cp_ui *u,uint64_t id,cp_rect r,cp_rect keep_rect,bool *open,bool modal,bool keep_focus,float radius,popup_anim_kind anim_kind,float anim_factor,float shadow_blur,float shadow_y,uint32_t shadow_color,float drawer_drag,float scrim_scale){
    cp_popup_token token={u->canvas->clip,u->popup_scope,false};
    if(!open)return token;
    uint64_t resolved=cp_ui_id(u,id);
    popup_state *state=popup_get_state(u,resolved);if(!state)return token;
    bool first_open=!state->was_open,top_modal=!u->modal_id||u->modal_id==resolved;
    bool by_escape=false,by_outside=false;
    if(*open&&state->was_open&&top_modal){
        if(u->input.escape){by_escape=true;*open=false;u->input_used=true;u->input.escape=false;}
        else if(!modal&&(u->input.pressed||u->input.secondary_pressed)&&!inside(r,u->input.mouse_x,u->input.mouse_y)&&!(keep_rect.w>0.0f&&inside(keep_rect,u->input.mouse_x,u->input.mouse_y))){by_outside=true;*open=false;u->input_used=true;}
    }
    if(!*open){
        if(state->was_open&&u->modal_id==resolved){u->modal_id=token.previous_scope;u->modal_seen=u->modal_id!=0;u->repaint=true;}
        if(state->was_open&&(modal||by_escape)){u->focus=state->restore_focus;u->focus_seen=true;u->focus_visible=state->restore_focus_visible;u->focus_claimed=true;u->repaint=true;}
        else if(by_outside){u->focus=0;u->focus_visible=false;u->repaint=true;}
        if(state->was_open&&state->settled_open&&cp_scene_has_recorder(u->canvas)){
            cp_scene_overlay_capture_previous(u->canvas,resolved,popup_box_bounds(state->last_rect),&state->layer,&state->layer_rect);
        }
        state->was_open=false;state->settled_open=false;state->capturing=false;
        float factor=state->anim_factor>0.0f?state->anim_factor:anim_factor;
        float fade=popup_fade_with(u,resolved,false,factor);
        if(fade>0.0f){
            float dx=0.0f,dy=0.0f;
            popup_anim_offset(state->anim_kind,state->last_rect,fade,state->drawer_drag,&dx,&dy);
            cp_scene_overlay_begin(u->canvas);cp_scene_overlay_set_owner(u->canvas,0);
            cp_irect saved_clip=u->canvas->clip;u->canvas->clip=(cp_irect){0,0,u->canvas->width,u->canvas->height};
            if(modal){float sa=((float)(u->theme.scrim>>24)/255.0f)*scrim_scale;cp_fill_rect(u->canvas,(cp_rect){0,0,u->canvas->width/u->canvas->scale,u->canvas->height/u->canvas->scale},cp_control_alpha(u->theme.scrim,sa*fade));}
            uint32_t sc=state->shadow_color?state->shadow_color:u->theme.shadow;
            float sb=state->shadow_blur>0.0f?state->shadow_blur:16.0f;
            float sha=((float)(sc>>24)/255.0f)*fade;
            cp_shadow(u->canvas,(cp_rect){state->last_rect.x+dx,state->last_rect.y+dy+state->shadow_y,state->last_rect.w,state->last_rect.h},state->radius,sb,cp_control_alpha(sc,sha));
            if(state->layer.pixels&&state->layer.width>0&&state->layer_rect.w>0&&state->layer_rect.h>0){
                cp_rect dst={state->layer_rect.x+dx,state->layer_rect.y+dy,state->layer_rect.w,state->layer_rect.h};
                cp_layer_draw(u->canvas,dst,&state->layer,fade);
            }
            cp_clip_pop(u->canvas,saved_clip);cp_scene_overlay_end(u->canvas);
        }
        return token;
    }
    if(!isfinite(r.x)||!isfinite(r.y)||!isfinite(r.w)||!isfinite(r.h)||r.w<=0||r.h<=0)return token;
    if(!state->was_open){
        state->restore_focus=u->focus;state->restore_focus_visible=u->focus_visible;
        if(!keep_focus){u->focus=0;u->focus_next=true;u->first_focus=0;u->last_item=0;}
        state->was_open=true;
    }
    state->open_ptr=open;
    if(!cp_key_begin(u,sub(id,0x73636f7065)))return token;
    cp_access_put_resolved(u,(cp_access_node){resolved,u->popup_scope,modal?CP_ACCESS_DIALOG:CP_ACCESS_GROUP,r,modal?"Dialog":"Popup","",0,0,0,0});
    if(first_open||!u->modal_id||u->modal_id==resolved){u->modal_id=resolved;u->modal_seen=true;}
    u->popup_scope=resolved;
    float fade=popup_fade_with(u,resolved,true,anim_factor);
    float dx=0.0f,dy=0.0f;
    popup_anim_offset(anim_kind,r,fade,drawer_drag,&dx,&dy);
    state->fade=fade;state->dx=dx;state->dy=dy;state->last_rect=r;
    state->anim_kind=anim_kind;state->anim_factor=anim_factor;
    state->shadow_blur=shadow_blur;state->shadow_y=shadow_y;
    state->shadow_color=shadow_color;state->radius=radius;state->drawer_drag=drawer_drag;
    cp_scene_overlay_begin(u->canvas);cp_scene_overlay_set_owner(u->canvas,0);
    u->canvas->clip=(cp_irect){0,0,u->canvas->width,u->canvas->height};
    if(modal){float sa=((float)(u->theme.scrim>>24)/255.0f)*scrim_scale;cp_fill_rect(u->canvas,(cp_rect){0,0,u->canvas->width/u->canvas->scale,u->canvas->height/u->canvas->scale},cp_control_alpha(u->theme.scrim,sa*fade));}
    cp_shadow(u->canvas,(cp_rect){r.x+dx,r.y+dy+shadow_y,r.w,r.h},radius,shadow_blur,cp_control_alpha(shadow_color,((float)(shadow_color>>24)/255.0f)*fade));
    cp_scene_overlay_set_owner(u->canvas,resolved);
    if(fade<1.0f&&cp_scene_has_recorder(u->canvas)){state->overlay_mark=cp_scene_overlay_mark(u->canvas);state->capturing=true;state->settled_open=false;}
    else{state->capturing=false;state->settled_open=true;}
    cp_rounded_box(u->canvas,r,radius,1.0f,u->theme.surface,u->theme.border);
    cp_clip_push(u->canvas,r);token.open=true;return token;
}
static cp_popup_token popup_begin_ex(cp_ui *u,uint64_t id,cp_rect r,cp_rect keep_rect,bool *open,bool modal,bool keep_focus,float radius){
    if(modal)return popup_begin_anim(u,id,r,keep_rect,open,true,keep_focus,radius,POPUP_ANIM_DIALOG,POPUP_REVEAL,32.0f,12.0f,popup_modal_shadow(u),0.0f,1.0f);
    return popup_begin_anim(u,id,r,keep_rect,open,false,keep_focus,radius,POPUP_ANIM_FADE,1.0f,16.0f,0.0f,u->theme.shadow,0.0f,1.0f);
}
cp_popup_token cp_popup_begin(cp_ui *u,uint64_t id,cp_rect r,bool *open,bool modal){
    return popup_begin_ex(u,id,r,(cp_rect){0},open,modal,false,u->theme.radius_lg);
}
void cp_popup_end(cp_ui *u,cp_popup_token token){
    if(!token.open)return;
    uint64_t resolved=u->popup_scope;
    popup_state *state=popup_get_state(u,resolved);
    if(!u->modal_seen){u->modal_id=u->popup_scope;u->modal_seen=true;u->repaint=true;}
    cp_key_end(u);u->popup_scope=token.previous_scope;cp_clip_pop(u->canvas,token.previous_clip);
    if(state&&state->capturing&&cp_scene_has_recorder(u->canvas)){
        cp_rect lr={0};
        if(cp_scene_overlay_capture_current(u->canvas,state->overlay_mark,popup_box_bounds(state->last_rect),&state->layer,&lr)){
            state->layer_rect=lr;
            cp_irect sc=u->canvas->clip;u->canvas->clip=(cp_irect){0,0,u->canvas->width,u->canvas->height};
            cp_layer_draw(u->canvas,(cp_rect){lr.x+state->dx,lr.y+state->dy,lr.w,lr.h},&state->layer,state->fade);
            cp_clip_pop(u->canvas,sc);
        }
        state->capturing=false;
    }
    if(state&&state->open_ptr&&!*state->open_ptr){
        if(u->modal_id==resolved){u->modal_id=token.previous_scope;u->modal_seen=u->modal_id!=0;}
        u->repaint=true;
    }
    if(state)state->open_ptr=NULL;
    cp_scene_overlay_end(u->canvas);
}
static cp_rect anchored(cp_ui *u,cp_rect anchor,float width,float height){
    float vw=u->canvas->width/u->canvas->scale,vh=u->canvas->height/u->canvas->scale;
    if(width>vw-8)width=fmaxf(vw-8,1);if(height>vh-8)height=fmaxf(vh-8,1);
    float x=fmaxf(4,fminf(anchor.x,vw-width-4)),y=anchor.y+anchor.h+4;
    if(y+height>vh-4&&anchor.y-height-4>=4)y=anchor.y-height-4;
    y=fmaxf(4,fminf(y,vh-height-4));return (cp_rect){x,y,width,height};
}
typedef struct {const char *label,*lead_icon,*trail_icon;bool muted_label,open,has_swatch,mono_sm_label,pointer_cursor;uint32_t swatch;float pad_x;} popup_trig_cfg;
static bool popup_trigger(cp_ui *u,uint64_t id,cp_rect r,popup_trig_cfg cfg){
    cp_response resp=cp_respond(u,id,r);
    if(cfg.pointer_cursor&&(resp.hovered||resp.pressed))u->cursor=CP_CURSOR_POINTER;
    cp_access_put_resolved(u,(cp_access_node){resp.id,u->popup_scope,CP_ACCESS_BUTTON,r,cfg.label?cfg.label:"","",0,0,0,(cfg.open?CP_ACCESS_EXPANDED:0)|(u->disabled?CP_ACCESS_DISABLED:0)});
    float hover=cp_control_fade(u,sub(id,UINT64_C(0x74726967686f76)),resp.hovered&&!u->disabled);
    float ring=cp_control_fade(u,sub(id,UINT64_C(0x7472696772696e)),resp.focused&&u->focus_visible);
    float focus_border=cfg.open?1.0f:((resp.focused&&u->focus_visible)?0.5f:0.0f);
    cp_field_frame(u,u->canvas,r,hover,focus_border,ring,u->invalid);
    cp_theme t=u->theme;float px=cfg.pad_x>0.0f?cfg.pad_x:t.spacing*1.5f,gap=8.0f,icon_sz=t.font_size+2.0f;
    float lx=r.x+px,rx=r.x+r.w-px;
    if(cfg.trail_icon){const cp_icon *ti=cp_icon_find(cfg.trail_icon);if(ti){cp_icon_draw_snapped(u->canvas,ti,(cp_rect){rx-icon_sz,r.y+(r.h-icon_sz)*0.5f,icon_sz,icon_sz},t.muted);rx-=icon_sz+gap;}}
    if(cfg.has_swatch){float sw=16.0f;cp_rounded_box(u->canvas,(cp_rect){lx,r.y+(r.h-sw)*0.5f,sw,sw},t.radius_sm,1.0f,cfg.swatch,t.border);lx+=sw+gap;}
    if(cfg.lead_icon){const cp_icon *li=cp_icon_find(cfg.lead_icon);if(li){cp_icon_draw_snapped(u->canvas,li,(cp_rect){lx,r.y+(r.h-icon_sz)*0.5f,icon_sz,icon_sz},t.muted);lx+=icon_sz+gap;}}
    cp_rect tr={lx,r.y,fmaxf(1.0f,rx-lx),r.h};
    cp_font_desc saved=u->font;float sz=cfg.mono_sm_label?t.font_size_sm:t.font_size;
    if(cfg.mono_sm_label)cp_set_font(u,"Consolas",saved.weight,false);
    cp_control_text_aligned(u,u->canvas,tr,cfg.label?cfg.label:"",sz,cfg.muted_label?t.muted:t.text,0);
    if(cfg.mono_sm_label)cp_set_font(u,saved.family,saved.weight,saved.italic);
    return resp.clicked;
}
static void draw_option_check(cp_canvas *c,cp_rect r,float pad_x,uint32_t accent){
    float x0=r.x+r.w-pad_x-10.0f,y0=r.y+(r.h-8.0f)*0.5f;
    cp_line(c,(cp_point){x0+1.0f,y0+4.0f},(cp_point){x0+4.0f,y0+7.0f},1.5f,accent);
    cp_line(c,(cp_point){x0+4.0f,y0+7.0f},(cp_point){x0+9.0f,y0+1.0f},1.5f,accent);
}
static bool option_row(cp_ui *u,uint64_t id,cp_rect r,const char *label,bool selected,bool disabled,bool lit,bool follow_hover,bool *hovered_out){
    bool old_en=cp_ui_set_enabled(u,!u->disabled&&!disabled);
    cp_response resp=cp_respond_ex(u,id,r,false);
    cp_ui_set_enabled(u,old_en);
    cp_theme t=u->theme;float pad_x=t.spacing;
    bool hov_now=resp.hovered&&!disabled&&!u->disabled;
    if(hovered_out)*hovered_out=hov_now;
    float hov=cp_control_fade(u,sub(id,UINT64_C(0x6f7074686f)),!disabled&&(lit||(follow_hover&&hov_now))&&!u->disabled);
    if(hov>0.0f)cp_rounded(u->canvas,r,t.radius_sm,cp_control_alpha(t.hover,hov));
    float check_space=selected?(10.0f+8.0f):0.0f;
    cp_rect tr={r.x+pad_x,r.y,fmaxf(r.w-2.0f*pad_x-check_space,1.0f),r.h};
    uint32_t fg=(disabled||u->disabled)?cp_control_alpha(t.text,t.disabled_opacity):t.text;
    cp_control_text_aligned(u,u->canvas,tr,label?label:"",t.font_size,fg,0);
    if(selected)draw_option_check(u->canvas,r,pad_x,disabled?cp_control_alpha(t.accent,t.disabled_opacity):t.accent);
    cp_access_put(u,id,CP_ACCESS_LISTITEM,r,label?label:"","",0,0,0,(selected?CP_ACCESS_SELECTED:0)|((disabled||u->disabled)?CP_ACCESS_DISABLED:0));
    return !disabled&&resp.clicked;
}
typedef struct {float offset;size_t active;bool key_nav,was_open;} list_state;
typedef struct {const char *const *items;const bool *disabled;size_t *selected;bool *open;bool changed;uint64_t id;size_t active;bool key_nav,*hovered_any;} select_data;
static size_t list_first_enabled(size_t count,const bool *disabled,size_t prefer,bool *has_any){
    if(prefer<count&&!(disabled&&disabled[prefer])){*has_any=true;return prefer;}
    for(size_t i=0;i<count;i++)if(!(disabled&&disabled[i])){*has_any=true;return i;}
    *has_any=false;return 0;
}
static size_t list_step_enabled(size_t count,const bool *disabled,size_t from,int dir){
    if(!count)return 0;
    if(dir>0){for(size_t i=from+1;i<count;i++)if(!(disabled&&disabled[i]))return i;}
    else if(dir<0){for(size_t i=from;i>0;i--)if(!(disabled&&disabled[i-1]))return i-1;}
    return from;
}
static void select_row(cp_ui *u,size_t index,cp_rect r,void *user){
    select_data *d=user;bool dis=d->disabled&&d->disabled[index];bool hovered=false;
    if(option_row(u,sub(d->id,index+10),r,d->items[index],*d->selected==index,dis,d->key_nav&&index==d->active,true,&hovered)){d->changed=*d->selected!=index;*d->selected=index;*d->open=false;}
    if(hovered&&d->hovered_any)*d->hovered_any=true;
}
bool cp_select_ex(cp_ui *u,uint64_t id,cp_rect r,const char *const *items,size_t count,size_t *selected,bool *open,cp_option_list_options options){
    if(!items||!count||!selected||!open||count>1000000)return false;
    const char *label=*selected<count?items[*selected]:"Select";
    if(popup_trigger(u,id,r,(popup_trig_cfg){.label=label,.trail_icon="ChevronDown",.muted_label=(*selected>=count),.open=*open}))*open=!*open;
    list_state *s=cp_local(u,sub(id,0x73656c656374),sizeof *s,NULL,NULL,NULL);if(!s)return false;
    float row_h=fmaxf(u->theme.row_height,ceilf(u->theme.font_size*1.45f)),pad=4.0f,list_max=cp_theme_taller_rows(u->theme,240.0f);
    cp_rect popup=anchored(u,r,r.w,fminf((float)count*row_h,list_max)+2.0f*pad);
    cp_popup_token token=popup_begin_ex(u,sub(id,1),popup,r,open,false,false,u->theme.radius);bool changed=false;
    if(token.open){
        bool has_any=false;
        if(!s->was_open){s->active=list_first_enabled(count,options.disabled,*selected,&has_any);s->key_nav=false;}
        else{has_any=false;for(size_t i=0;i<count;i++)if(!(options.disabled&&options.disabled[i])){has_any=true;break;}}
        if(has_any&&(options.disabled&&options.disabled[s->active]))s->active=list_first_enabled(count,options.disabled,*selected,&has_any);
        bool enter_pick=false,stepped=false;
        if(!u->disabled&&has_any){
            size_t kc=u->input.key_count;if(kc>32)kc=32;
            if(kc){
                for(size_t k=0;k<kc;k++){
                    cp_key_event ev=u->input.keys[k];
                    bool nomod=(ev.mods&(CP_MOD_CTRL|CP_MOD_ALT|CP_MOD_CMD))==0;
                    if(nomod&&ev.key==CP_KEY_DOWN){s->active=list_step_enabled(count,options.disabled,s->active,1);s->key_nav=true;stepped=true;}
                    else if(nomod&&ev.key==CP_KEY_UP){s->active=list_step_enabled(count,options.disabled,s->active,-1);s->key_nav=true;stepped=true;}
                    else if(nomod&&ev.key==CP_KEY_ENTER){enter_pick=true;}
                }
            }else{
                if(u->input.down_key){s->active=list_step_enabled(count,options.disabled,s->active,1);s->key_nav=true;stepped=true;}
                if(u->input.up){s->active=list_step_enabled(count,options.disabled,s->active,-1);s->key_nav=true;stepped=true;}
                if(u->input.enter){enter_pick=true;}
            }
        }
        if(stepped){
            float list_h=fmaxf(popup.h-2.0f*pad,1.0f),top=(float)s->active*row_h,bot=top+row_h;
            if(top<s->offset)s->offset=top;else if(bot>s->offset+list_h)s->offset=fmaxf(0.0f,bot-list_h);
            u->repaint=true;
        }
        if(enter_pick&&has_any&&s->active<count&&!(options.disabled&&options.disabled[s->active])){
            changed=*selected!=s->active;*selected=s->active;*open=false;u->repaint=true;
        }
        bool hovered_any=false;
        select_data data={items,options.disabled,selected,open,false,id,s->active,s->key_nav,&hovered_any};
        cp_virtual_list(u,sub(id,2),(cp_rect){popup.x+pad,popup.y+pad,popup.w-2.0f*pad,popup.h-2.0f*pad},count,row_h,&s->offset,select_row,&data);
        if(hovered_any)s->key_nav=false;
        changed|=data.changed;cp_popup_end(u,token);
    }
    s->was_open=*open;
    return changed;
}
bool cp_select(cp_ui *u,uint64_t id,cp_rect r,const char *const *items,size_t count,size_t *selected,bool *open){
    return cp_select_ex(u,id,r,items,count,selected,open,(cp_option_list_options){0});
}
static bool match(const char *text,const char *query){
    return cp_utf8_contains_folded(text,query);
}
static void sync_query(char *query,size_t capacity,const char *label){
    if(!query||!capacity)return;
    if(!label)label="";
    size_t n=strlen(label);
    if(n>=capacity)n=capacity-1;
    memcpy(query,label,n);query[n]=0;
}
static void draw_combo_chevron(cp_canvas *c,cp_rect r,float px,uint32_t color){
    float w=10.0f,h=6.0f,x0=r.x+r.w-px-w,y0=r.y+(r.h-h)*0.5f;
    cp_line(c,(cp_point){x0+1.0f,y0+1.0f},(cp_point){x0+w*0.5f,y0+h-1.0f},1.5f,color);
    cp_line(c,(cp_point){x0+w*0.5f,y0+h-1.0f},(cp_point){x0+w-1.0f,y0+1.0f},1.5f,color);
}
typedef struct {size_t *indices;size_t capacity,active;float offset,last_mx,last_my;bool typed,was_open,was_focused,select_all_next,reveal,pointer_init;} combo_state;
static void combo_drop(void *data,void *user){(void)user;combo_state *s=data;free(s->indices);}
static size_t combo_first_enabled(const size_t *indices,size_t visible,const bool *disabled,size_t prefer_item,bool *has_any){
    for(size_t i=0;i<visible;i++)if(indices[i]==prefer_item&&!(disabled&&disabled[indices[i]])){*has_any=true;return i;}
    for(size_t i=0;i<visible;i++)if(!(disabled&&disabled[indices[i]])){*has_any=true;return i;}
    *has_any=false;return 0;
}
static size_t combo_step_enabled(const size_t *indices,size_t visible,const bool *disabled,size_t from,int dir){
    if(!visible)return 0;
    if(dir>0){for(size_t i=from+1;i<visible;i++)if(!(disabled&&disabled[indices[i]]))return i;}
    else if(dir<0){for(size_t i=from;i>0;i--)if(!(disabled&&disabled[indices[i-1]]))return i-1;}
    return from;
}
typedef struct {const char *const *items;const bool *disabled;size_t *selected;bool *open;bool changed;uint64_t id;const size_t *indices;size_t *active;bool moved;uint64_t input_resolved;bool *select_all_next,*typed;} combo_data;
static void combo_row(cp_ui *u,size_t index,cp_rect r,void *user){
    combo_data *d=user;size_t item_idx=d->indices[index];bool dis=d->disabled&&d->disabled[item_idx];bool hovered=false;
    if(option_row(u,sub(d->id,item_idx+10),r,d->items[item_idx],*d->selected==item_idx,dis,!dis&&index==*d->active,false,&hovered)){
        d->changed=*d->selected!=item_idx;*d->selected=item_idx;*d->open=false;*d->typed=false;
        u->focus=d->input_resolved;u->focus_seen=true;u->focus_claimed=true;*d->select_all_next=true;u->repaint=true;
    }
    if(hovered&&!dis&&d->moved&&*d->active!=index){*d->active=index;u->repaint=true;}
}
bool cp_combobox_ex(cp_ui *u,uint64_t id,cp_rect r,const char *const *items,size_t count,size_t *selected,bool *open,char *query,size_t capacity,cp_option_list_options options){
    if(!items||!selected||!open||!query||!capacity||count>1000000||count>SIZE_MAX/sizeof(size_t))return false;
    combo_state *s=cp_local(u,sub(id,0x636f6d626f),sizeof *s,NULL,combo_drop,NULL);if(!s)return false;
    if(s->capacity<count){size_t *p=realloc(s->indices,count*sizeof *p);if(!p){u->failed=true;return false;}s->indices=p;s->capacity=count;}
    uint64_t popup_key=sub(id,1),input_key=sub(id,2),list_key=sub(id,3),chev_key=sub(id,4);
    uint64_t popup_resolved=cp_ui_id(u,popup_key),input_resolved=cp_ui_id(u,input_key);
    const char *selected_label=*selected<count?items[*selected]:"";
    if(!*open||!s->typed){s->typed=false;sync_query(query,capacity,selected_label);}
    uint64_t saved_scope=u->popup_scope;
    if(*open&&u->modal_id==popup_resolved)u->popup_scope=popup_resolved;
    cp_theme t=u->theme;float px=t.spacing*1.5f,gap=8.0f,chev_w=10.0f;
    float chev_zone_w=fminf(px+chev_w+gap*0.5f,r.w);
    cp_rect text_r={r.x+px,r.y,fmaxf(r.w-px-chev_zone_w,1.0f),r.h};
    cp_rect chev_r={r.x+r.w-chev_zone_w,r.y,chev_zone_w,r.h};
    cp_rect text_area={r.x,r.y,fmaxf(r.w-chev_zone_w,1.0f),r.h};
    bool eligible=!u->disabled&&(!u->modal_id||u->popup_scope==u->modal_id);
    if(eligible&&!*open&&!u->input_used&&u->input.pressed&&cp_hit(u,text_area)){
        *open=true;s->typed=false;s->select_all_next=true;s->reveal=true;s->active=(*selected<count)?*selected:0;
        u->focus=input_resolved;u->focus_seen=true;u->focus_claimed=true;u->repaint=true;
    }
    cp_response chev_resp=cp_respond_ex(u,chev_key,chev_r,false);
    if(chev_resp.hovered&&!u->disabled)u->cursor=CP_CURSOR_POINTER;
    if(chev_resp.clicked){
        *open=!*open;u->focus=input_resolved;u->focus_seen=true;u->focus_claimed=true;
        if(*open){s->typed=false;sync_query(query,capacity,selected_label);s->active=(*selected<count)?*selected:0;s->select_all_next=true;s->reveal=true;}
        u->repaint=true;
    }
    bool focused=eligible&&u->focus==input_resolved;
    if(focused&&!s->was_focused)s->select_all_next=true;
    size_t visible=0;
    if(s->typed&&query[0]){for(size_t i=0;i<count;i++)if(match(items[i],query))s->indices[visible++]=i;}
    else{for(size_t i=0;i<count;i++)s->indices[visible++]=i;}
    bool has_enabled=false;
    if(visible>0){
        if(s->active>=visible||(options.disabled&&options.disabled[s->indices[s->active]])){
            s->active=combo_first_enabled(s->indices,visible,options.disabled,*selected,&has_enabled);
        }else{
            has_enabled=true;
        }
    }else s->active=0;
    bool changed=false;
    cp_input orig_in=u->input,filtered_in=u->input;
    if(focused){
        size_t kc=filtered_in.key_count;if(kc>32)kc=32;
        size_t write_k=0;
        for(size_t k=0;k<kc;k++){
            cp_key_event ev=filtered_in.keys[k];
            bool nomod=(ev.mods&(CP_MOD_CTRL|CP_MOD_ALT|CP_MOD_CMD))==0;
            if(nomod&&ev.key==CP_KEY_UP){
                if(!*open){*open=true;s->active=combo_first_enabled(s->indices,visible,options.disabled,*selected,&has_enabled);s->select_all_next=true;}
                else if(has_enabled)s->active=combo_step_enabled(s->indices,visible,options.disabled,s->active,-1);
                s->reveal=true;u->repaint=true;continue;
            }
            if(nomod&&ev.key==CP_KEY_DOWN){
                if(!*open){*open=true;s->active=combo_first_enabled(s->indices,visible,options.disabled,*selected,&has_enabled);s->select_all_next=true;}
                else if(has_enabled)s->active=combo_step_enabled(s->indices,visible,options.disabled,s->active,1);
                s->reveal=true;u->repaint=true;continue;
            }
            if(nomod&&ev.key==CP_KEY_ENTER&&*open){
                if(visible>0&&s->active<visible&&!(options.disabled&&options.disabled[s->indices[s->active]])){
                    size_t pick=s->indices[s->active];
                    changed|=(*selected!=pick);*selected=pick;*open=false;s->typed=false;
                    sync_query(query,capacity,items[pick]);s->select_all_next=true;
                }else if(visible==0)*open=false;
                u->repaint=true;continue;
            }
            if(nomod&&ev.key==CP_KEY_ESCAPE&&*open)continue;
            filtered_in.keys[write_k++]=ev;
        }
        filtered_in.key_count=write_k;
        if(kc==0){
            if(filtered_in.up){
                if(!*open){*open=true;s->active=combo_first_enabled(s->indices,visible,options.disabled,*selected,&has_enabled);s->select_all_next=true;}
                else if(has_enabled)s->active=combo_step_enabled(s->indices,visible,options.disabled,s->active,-1);
                s->reveal=true;u->repaint=true;
            }
            if(filtered_in.down_key){
                if(!*open){*open=true;s->active=combo_first_enabled(s->indices,visible,options.disabled,*selected,&has_enabled);s->select_all_next=true;}
                else if(has_enabled)s->active=combo_step_enabled(s->indices,visible,options.disabled,s->active,1);
                s->reveal=true;u->repaint=true;
            }
            if(filtered_in.enter&&*open){
                if(visible>0&&s->active<visible&&!(options.disabled&&options.disabled[s->indices[s->active]])){
                    size_t pick=s->indices[s->active];
                    changed|=(*selected!=pick);*selected=pick;*open=false;s->typed=false;
                    sync_query(query,capacity,items[pick]);s->select_all_next=true;
                }else if(visible==0)*open=false;
                u->repaint=true;
            }
        }
        filtered_in.up=false;filtered_in.down_key=false;
        if(*open){filtered_in.enter=false;filtered_in.escape=false;}
    }
    bool hovered_trig=eligible&&(cp_hit(u,r));
    float hov=cp_control_fade(u,sub(id,UINT64_C(0x636d62686f)),hovered_trig);
    float ring=cp_control_fade(u,sub(id,UINT64_C(0x636d627269)),focused||*open);
    cp_field_frame(u,u->canvas,r,hov,(focused||*open)?1.0f:0.0f,ring,u->invalid);
    bool do_select_all=s->select_all_next;s->select_all_next=false;
    u->input=filtered_in;
    bool text_changed=cp_text_input_ex(u,input_key,text_r,query,capacity,(cp_edit_options){.bare=true,.select_all=do_select_all,.placeholder=u->locale.search});
    u->input=orig_in;
    if(text_changed){
        s->typed=true;s->offset=0;s->reveal=true;*open=true;u->repaint=true;
        visible=0;
        if(query[0]){for(size_t i=0;i<count;i++)if(match(items[i],query))s->indices[visible++]=i;}
        else{for(size_t i=0;i<count;i++)s->indices[visible++]=i;}
        s->active=combo_first_enabled(s->indices,visible,options.disabled,count,&has_enabled);
    }
    draw_combo_chevron(u->canvas,r,px,t.muted);
    u->popup_scope=saved_scope;
    float pad=4.0f,row_h=fmaxf(t.row_height,ceilf(t.font_size*1.45f)),list_max=cp_theme_taller_rows(t,240.0f);
    float content_h=visible>0?(float)visible*row_h:(row_h+16.0f);
    float popup_h=fminf(content_h,list_max)+2.0f*pad;
    cp_rect popup=anchored(u,r,r.w,popup_h);
    if(s->reveal&&visible>0){
        float list_h=fmaxf(popup.h-2.0f*pad,1.0f),top=(float)s->active*row_h,bot=top+row_h;
        if(top<s->offset)s->offset=top;
        else if(bot>s->offset+list_h)s->offset=fmaxf(0.0f,bot-list_h);
        s->reveal=false;
    }
    cp_popup_token token=popup_begin_ex(u,popup_key,popup,r,open,false,true,t.radius);
    if(token.open){
        bool moved=s->pointer_init&&(u->input.mouse_x!=s->last_mx||u->input.mouse_y!=s->last_my);
        s->last_mx=u->input.mouse_x;s->last_my=u->input.mouse_y;s->pointer_init=true;
        cp_rect list_r={popup.x+pad,popup.y+pad,popup.w-2.0f*pad,popup.h-2.0f*pad};
        if(visible>0){
            combo_data data={items,options.disabled,selected,open,false,id,s->indices,&s->active,moved,input_resolved,&s->select_all_next,&s->typed};
            cp_virtual_list(u,list_key,list_r,visible,row_h,&s->offset,combo_row,&data);
            changed|=data.changed;
            if(!*open)sync_query(query,capacity,*selected<count?items[*selected]:"");
        }else{
            cp_control_text_aligned(u,u->canvas,list_r,u->locale.no_results,t.font_size_sm,t.muted,1);
        }
        cp_popup_end(u,token);
    }else if(s->was_open&&!*open){
        s->typed=false;
        sync_query(query,capacity,*selected<count?items[*selected]:"");
    }
    s->was_open=*open;
    s->was_focused=(u->focus==input_resolved);
    return changed;
}
bool cp_combobox(cp_ui *u,uint64_t id,cp_rect r,const char *const *items,size_t count,size_t *selected,bool *open,char *query,size_t capacity){
    return cp_combobox_ex(u,id,r,items,count,selected,open,query,capacity,(cp_option_list_options){0});
}
typedef struct {cp_date visible;bool initialized;} date_state;
bool cp_date_picker_ex(cp_ui *u,uint64_t id,cp_rect r,cp_date *value,bool *open,cp_calendar_options options){
    if(!value||!open)return false;char label[11];cp_date_format(*value,label);
    if(popup_trigger(u,id,r,(popup_trig_cfg){.label=label,.lead_icon="Calendar",.open=*open}))*open=!*open;
    date_state *s=cp_local(u,sub(id,0x64617465),sizeof *s,NULL,NULL,NULL);if(!s)return false;
    if(!s->initialized){s->visible=(cp_date){value->year,value->month,1};s->initialized=true;}
    cp_rect popup=anchored(u,r,280,280);cp_popup_token token=cp_popup_begin(u,sub(id,1),popup,open,false);bool changed=false;
    if(token.open){changed=cp_calendar_ex(u,sub(id,2),(cp_rect){popup.x+8,popup.y+8,popup.w-16,popup.h-16},&s->visible,value,options);if(changed)*open=false;cp_popup_end(u,token);}return changed;
}
bool cp_date_picker(cp_ui *u,uint64_t id,cp_rect r,cp_date *value,bool *open){
    return cp_date_picker_ex(u,id,r,value,open,(cp_calendar_options){0});
}
cp_size cp_color_picker_size(cp_ui *u,bool alpha){
    if(!u)return (cp_size){0,0};
    cp_theme t=u->theme;cp_font_desc saved=u->font;
    cp_set_font(u,"Consolas",saved.weight,false);
    const char *sample=alpha?"#2563EBFF":"#2563EB";
    float tw=u->text_backend?u->text_backend(u->text_user,u->canvas,(cp_rect){0,0,1000,t.control_height},sample,t.font_size_sm,t.text,false):(float)strlen(sample)*t.font_size_sm*0.6f;
    cp_set_font(u,saved.family,saved.weight,saved.italic);
    float px=t.spacing,gap=8.0f,sw=16.0f;
    return (cp_size){px*2.0f+sw+gap+ceilf(fmaxf(tw,0.0f))+2.0f,t.control_height};
}
bool cp_color_picker_button(cp_ui *u,uint64_t id,cp_rect r,cp_color *color,bool *open,bool alpha){
    if(!u||!color||!open)return false;
    unsigned cr=(unsigned)roundf(fminf(1.0f,fmaxf(0.0f,color->r))*255.0f);
    unsigned cg=(unsigned)roundf(fminf(1.0f,fmaxf(0.0f,color->g))*255.0f);
    unsigned cb=(unsigned)roundf(fminf(1.0f,fmaxf(0.0f,color->b))*255.0f);
    unsigned ca=(unsigned)roundf(fminf(1.0f,fmaxf(0.0f,color->a))*255.0f);
    char hex[16];
    if(alpha)snprintf(hex,sizeof hex,"#%02X%02X%02X%02X",cr,cg,cb,ca);
    else snprintf(hex,sizeof hex,"#%02X%02X%02X",cr,cg,cb);
    if(popup_trigger(u,id,r,(popup_trig_cfg){.label=hex,.open=*open,.has_swatch=true,.mono_sm_label=true,.swatch=cp_color_argb(*color),.pad_x=u->theme.spacing}))*open=!*open;
    cp_rect popup=anchored(u,r,248.0f,246.0f);
    cp_popup_token token=cp_popup_begin(u,sub(id,1),popup,open,false);
    bool changed=false;
    if(token.open){
        changed=cp_color_picker(u,sub(id,2),(cp_rect){popup.x+12.0f,popup.y+12.0f,popup.w-24.0f,popup.h-24.0f},color);
        cp_popup_end(u,token);
    }
    return changed;
}
bool cp_dialog(cp_ui *u,uint64_t id,cp_rect r,const char *title,bool *open,cp_row_callback body,void *user){
    uint64_t resolved=cp_ui_id(u,id),parent=u->popup_scope;
    cp_popup_token token=cp_popup_begin(u,id,r,open,true);if(!token.open)return false;
    cp_access_put_resolved(u,(cp_access_node){resolved,parent,CP_ACCESS_DIALOG,r,title,"",0,0,0,0});
    cp_label(u,(cp_rect){r.x+16,r.y+8,r.w-64,34},title,u->theme.text);
    if(close_button(u,sub(id,0x636c6f7365),(cp_rect){r.x+r.w-42,r.y+8,32,32}))*open=false;
    if(body)body(u,0,(cp_rect){r.x+16,r.y+52,r.w-32,r.h-68},user);cp_popup_end(u,token);return *open;
}
cp_menu_item_options cp_menu_entry_options(const cp_menu_entry *e){return (cp_menu_item_options){e->icon,e->description,e->shortcut,e->danger,e->action,e->toggle};}
cp_menu_item_options cp_menu_node_options(const cp_menu_node *e){return (cp_menu_item_options){e->icon,e->description,e->shortcut,e->danger,e->action,e->toggle};}
bool cp_menu_enabled(cp_ui *u,bool enabled,uint64_t action){return enabled&&(!action||cp_action_enabled(u,action));}
static cp_shortcut menu_shortcut(cp_ui *u,cp_menu_item_options o){cp_shortcut key=o.shortcut;if(!key.key&&o.action&&u->keymap)cp_keymap_keys(u->keymap,o.action,&key,1);return key;}
/* The Windows Display representation of upstream Shortcut, distinct from its
 * persistence syntax. An explicit shortcut is display-only, just like CPUI. */
static void menu_shortcut_text(cp_shortcut key,char out[128]){
    static const char *names[]={"Backspace","Delete","Left","Right","Up","Down","Home","End","Enter","Tab","Space","Esc","PageUp","PageDown","F1","F2","F3","F4","F5","F6","F7","F8","F9","F10","F11","F12"};
    out[0]=0;if(!key.key)return;if(key.mods&CP_MOD_CMD)strcat(out,"Cmd+");if(key.mods&CP_MOD_CTRL)strcat(out,"Ctrl+");if(key.mods&CP_MOD_ALT)strcat(out,"Alt+");if(key.mods&CP_MOD_SHIFT)strcat(out,"Shift+");
    if(key.key>=CP_KEY_BACKSPACE&&key.key<=CP_KEY_F12)strcat(out,names[key.key-CP_KEY_BACKSPACE]);
    else if(key.key<=0x10ffff){char scalar[8]={0},upper[32]={0};size_t n=grapheme_encode_utf8(key.key,scalar,sizeof scalar-1);scalar[n]=0;grapheme_to_uppercase_utf8(scalar,n,upper,sizeof upper);strcat(out,upper);}
}
static float menu_measure(cp_ui *u,const char *s,float size){if(!s)return 0;float w=u->text_backend?u->text_backend(u->text_user,u->canvas,(cp_rect){0},s,size,u->theme.text,false):(float)strlen(s)*size*.5f;return isfinite(w)&&w>0?w:0;}
static uint64_t menu_hash(uint64_t hash,const void *bytes,size_t n){const unsigned char *p=bytes;for(size_t i=0;i<n;i++)hash=(hash^p[i])*UINT64_C(1099511628211);return hash;}
static uint64_t menu_string_hash(uint64_t hash,const char *s){return s?menu_hash(hash,s,strlen(s)+1):menu_hash(hash,"",1);}
void cp_menu_layout_dispose(cp_menu_layout *layout){free(layout->rows);memset(layout,0,sizeof *layout);}
float cp_menu_layout_top(const cp_menu_layout *layout,size_t index){return index<layout->count?layout->rows[index].top:layout->height;}
size_t cp_menu_layout_first(const cp_menu_layout *layout,float offset){size_t lo=0,hi=layout->count;while(lo<hi){size_t mid=lo+(hi-lo)/2;const cp_menu_metric *r=layout->rows+mid;if(r->top+r->height<=offset)lo=mid+1;else hi=mid;}return lo;}
bool cp_menu_layout_prepare(cp_ui *u,cp_menu_layout *layout,const void *items,size_t count,bool nodes){
    if(count>layout->capacity){if(count>SIZE_MAX/sizeof(cp_menu_metric)){u->failed=true;return false;}cp_menu_metric *p=realloc(layout->rows,count*sizeof *p);if(!p){u->failed=true;return false;}memset(p+layout->capacity,0,(count-layout->capacity)*sizeof *p);layout->rows=p;layout->capacity=count;}
    bool icons=false;for(size_t i=0;i<count;i++){const char *icon=nodes?((const cp_menu_node *)items)[i].icon:((const cp_menu_entry *)items)[i].icon;if(icon&&*icon){icons=true;break;}}
    uint64_t base=UINT64_C(14695981039346656037);base=menu_hash(base,&u->theme.font_size,sizeof(float));base=menu_hash(base,&u->theme.font_size_sm,sizeof(float));base=menu_hash(base,&u->theme.row_height,sizeof(float));base=menu_hash(base,&u->text_revision,sizeof u->text_revision);base=menu_string_hash(base,u->font.family);base=menu_hash(base,&u->font.weight,sizeof u->font.weight);base=menu_hash(base,&u->font.italic,sizeof u->font.italic);base=menu_hash(base,&icons,sizeof icons);
    float top=0,width=184,small=u->theme.font_size_sm>0?u->theme.font_size_sm:u->theme.font_size*.875f;
    for(size_t i=0;i<count;i++){
        const char *label;bool separator,checked,branch=false;cp_menu_item_options o;
        if(nodes){const cp_menu_node *e=(const cp_menu_node *)items+i;label=e->label;separator=e->separator;checked=e->checked;branch=e->children&&e->count;o=cp_menu_node_options(e);}
        else{const cp_menu_entry *e=(const cp_menu_entry *)items+i;label=e->label;separator=e->separator;checked=e->checked;o=cp_menu_entry_options(e);}
        cp_shortcut key=menu_shortcut(u,o);uint64_t hash=menu_string_hash(base,label);hash=menu_string_hash(hash,o.description);hash=menu_hash(hash,&key.key,sizeof key.key);hash=menu_hash(hash,&key.mods,sizeof key.mods);hash=menu_hash(hash,&separator,sizeof separator);hash=menu_hash(hash,&checked,sizeof checked);hash=menu_hash(hash,&o.toggle,sizeof o.toggle);hash=menu_hash(hash,&branch,sizeof branch);cp_menu_metric *r=layout->rows+i;
        if(r->hash!=hash){
            r->height=separator?9:fmaxf(u->theme.row_height>0?u->theme.row_height:28,o.description?u->theme.font_size*1.25f+small*1.25f+13:0);
            char shortcut[128];menu_shortcut_text(key,shortcut);r->width=separator?0:16+fmaxf(menu_measure(u,label,u->theme.font_size),menu_measure(u,o.description,small))+(icons?u->theme.font_size+10:0)+(shortcut[0]?menu_measure(u,shortcut,small)+24:0)+((checked||o.toggle)?18:0)+(branch?26:0);r->hash=hash;
        }
        r->top=top;top+=r->height;width=fmaxf(width,r->width);
    }
    layout->height=top;layout->width=width;layout->icons=icons;layout->count=count;return true;
}
typedef struct {const char *label;cp_menu_item_options options;char shortcut[128];bool checked,icons,branch;float lit;} menu_paint;
static void menu_painter(cp_ui *u,cp_canvas *c,cp_rect r,void *user){
    menu_paint *p=user;cp_theme t=u->theme;uint32_t color=p->options.danger?t.danger:t.text;float small=t.font_size_sm>0?t.font_size_sm:t.font_size*.875f;
    if(p->lit>0)cp_rounded(c,r,t.radius_sm,cp_control_alpha(t.hover,p->lit));float left=r.x+8,right=r.x+r.w-8;
    if(p->branch){right-=18;cp_icon_draw_snapped(c,cp_icon_find("ChevronRight"),(cp_rect){right,r.y+(r.h-18)*.5f,18,18},t.muted);right-=8;}
    if(p->checked||p->options.toggle){right-=10;if(p->checked){float y=r.y+(r.h-8)*.5f;cp_line(c,(cp_point){right+1,y+4},(cp_point){right+4,y+7},1.5f,t.accent);cp_line(c,(cp_point){right+4,y+7},(cp_point){right+9,y+1},1.5f,t.accent);}right-=8;}
    if(p->shortcut[0]){float width=menu_measure(u,p->shortcut,small);right-=width;cp_control_text(u,c,(cp_rect){right,r.y,width,r.h},p->shortcut,small,t.muted);right-=24;}
    if(p->icons){float size=t.font_size+2;cp_icon_draw_snapped(c,cp_icon_find(p->options.icon),(cp_rect){left,r.y+(r.h-size)*.5f,size,size},color);left+=size+8;}
    cp_rect clip={left,r.y,fmaxf(right-left,0),r.h};cp_irect old=cp_clip_push(c,clip);
    if(p->options.description){float main_height=t.font_size*1.25f,small_height=small*1.25f,y=r.y+(r.h-main_height-small_height-1)*.5f;cp_control_text(u,c,(cp_rect){left,y,clip.w,main_height},p->label,t.font_size,color);cp_control_text(u,c,(cp_rect){left,y+main_height+1,clip.w,small_height},p->options.description,small,t.muted);}
    else cp_control_text(u,c,clip,p->label,t.font_size,color);cp_clip_pop(c,old);
}
cp_response cp_menu_row_control(cp_ui *u,uint64_t id,cp_rect r,const char *label,bool enabled,bool checked,cp_menu_item_options options,bool reserve_icon,bool branch){
    enabled=cp_menu_enabled(u,enabled,options.action);bool old=cp_ui_set_enabled(u,!u->disabled&&enabled);cp_response response=cp_respond_menu(u,id,r);
    cp_access_put_resolved(u,(cp_access_node){.id=response.id,.parent=u->popup_scope,.role=options.toggle?CP_ACCESS_MENUITEM_CHECKBOX:CP_ACCESS_MENUITEM,.rect=r,.name=label,.value="",.flags=(checked?CP_ACCESS_CHECKED:0)|(!enabled?CP_ACCESS_DISABLED:0),.description=options.description});
    menu_paint paint={.label=label,.options=options,.checked=checked,.icons=reserve_icon,.branch=branch};menu_shortcut_text(menu_shortcut(u,options),paint.shortcut);cp_access_set_details(u,response.id,(cp_access_details){.shortcut=paint.shortcut});
    paint.lit=cp_animate_value(u,sub(id,0x6d656e75686f7665),response.hovered||response.focused?1.f:0.f,cp_motion_make(u->theme.motion));cp_control_visual(u,sub(id,0x6d656e757061696e),r,u->disabled?u->theme.disabled_opacity:1,menu_painter,&paint);cp_ui_set_enabled(u,old);
    if(response.clicked&&options.action)cp_action_trigger(u,options.action);return response;
}
bool cp_menu_item_ex(cp_ui *u,uint64_t id,cp_rect r,const char *label,bool enabled,bool checked,cp_menu_item_options options){return cp_menu_row_control(u,id,r,label,enabled,checked,options,options.icon&&*options.icon,false).clicked;}
bool cp_menu_item(cp_ui *u,uint64_t id,cp_rect r,const char *label,bool enabled,bool checked){return cp_menu_item_ex(u,id,r,label,enabled,checked,(cp_menu_item_options){0});}
typedef struct {float offset;cp_menu_layout layout;} menu_list_state;
static void menu_list_drop(void *data,void *user){(void)user;menu_list_state *s=data;cp_menu_layout_dispose(&s->layout);}
static bool menu_enabled(cp_ui *u,const cp_menu_entry *items,size_t i){return cp_menu_enabled(u,items[i].enabled,items[i].action)&&!items[i].separator;}
static size_t menu_step(cp_ui *u,const cp_menu_entry *items,size_t count,size_t from,int step){
    if(!count)return SIZE_MAX;if(from>=count)from=step<0?0:count-1;
    for(size_t tried=0;tried<count;tried++){from=step<0?(from?from-1:count-1):(from+1)%count;if(menu_enabled(u,items,from))return from;}return SIZE_MAX;
}
/* Windows named editing keys are menu commands; Control maps Left/Right to
 * word movement and Control+Space does not produce an editing key. */
static uint32_t menu_queue_key(cp_key_event event){uint32_t key=event.key;if((event.mods&CP_MOD_CMD)||((event.mods&CP_MOD_CTRL)&&(key==CP_KEY_LEFT||key==CP_KEY_RIGHT||key==CP_KEY_SPACE)))return 0;switch(key){case CP_KEY_UP:case CP_KEY_DOWN:case CP_KEY_HOME:case CP_KEY_END:case CP_KEY_ENTER:case CP_KEY_SPACE:case CP_KEY_ESCAPE:return key;default:return 0;}}
static int menu(cp_ui *u,uint64_t id,cp_rect anchor,const cp_menu_entry *entries,size_t n,bool *open){
    if(!entries||n>1000000||!open)return -1;
    menu_list_state *s=cp_local(u,sub(id,0x6d656e756c697374),sizeof *s,NULL,menu_list_drop,NULL);if(!s)return -1;
    if(*open&&!cp_menu_layout_prepare(u,&s->layout,entries,n,false))return -1;
    float available=fmaxf(u->canvas->height/u->canvas->scale-8,1),height=fminf(s->layout.height+8,fminf(300,available)),gutter=s->layout.height>height-8?12.f:0.f;
    bool queued=u->input.key_count>0,saved_escape=u->input.escape;uint32_t keys[32];size_t key_count=0;
    if(queued){u->input.escape=false;for(size_t k=0;k<u->input.key_count&&k<32;k++){uint32_t key=menu_queue_key(u->input.keys[k]);if(key){keys[key_count++]=key;if(key==CP_KEY_ESCAPE)u->input.escape=true;}}}
    cp_rect r=anchored(u,anchor,fmaxf(anchor.w,s->layout.width+8+gutter),height);cp_popup_token token=cp_popup_begin(u,id,r,open,false);int selected=-1;if(!token.open){u->input.escape=saved_escape;return selected;}
    cp_access_put_resolved(u,(cp_access_node){.id=u->popup_scope,.parent=token.previous_scope,.role=CP_ACCESS_MENU,.rect=r,.name="",.value=""});
    bool saved_activate=u->input.activate;
    bool activate=false,moving=false;size_t current=SIZE_MAX;
    for(size_t i=0;i<n;i++)if(menu_enabled(u,entries,i)&&u->focus==cp_ui_id(u,sub(id,i+2))){current=i;break;}
    if(queued){
        u->input.activate=false;
        for(size_t k=0;k<key_count&&!u->disabled;k++){
            uint32_t key=keys[k];
            if(key==CP_KEY_UP||key==CP_KEY_DOWN){
                int step=0;do{step+=keys[k]==CP_KEY_UP?-1:1;if(k+1>=key_count||(keys[k+1]!=CP_KEY_UP&&keys[k+1]!=CP_KEY_DOWN))break;k++;}while(true);
                if(step){if(current>=n)current=menu_step(u,entries,n,SIZE_MAX,step<0?-1:1);else while(step){current=menu_step(u,entries,n,current,step<0?-1:1);step+=step<0?1:-1;}moving=true;}
            }else if(key==CP_KEY_HOME){current=menu_step(u,entries,n,SIZE_MAX,1);moving=true;}
            else if(key==CP_KEY_END){current=menu_step(u,entries,n,SIZE_MAX,-1);moving=true;}
            else if(key==CP_KEY_ENTER||key==CP_KEY_SPACE)activate=true;
        }
    }else{
        moving=u->input.up||u->input.down_key||u->input.home||u->input.end;
        if(moving){if(u->input.home)current=menu_step(u,entries,n,SIZE_MAX,1);else if(u->input.end)current=menu_step(u,entries,n,SIZE_MAX,-1);else current=menu_step(u,entries,n,current,u->input.up?-1:1);}
    }
    if(moving&&current!=SIZE_MAX){u->focus=cp_ui_id(u,sub(id,current+2));u->focus_next=false;u->focus_seen=true;u->repaint=true;float view_height=fmaxf(r.h-8,0),top=cp_menu_layout_top(&s->layout,current),bottom=top+s->layout.rows[current].height;if(top<s->offset)s->offset=top;if(bottom>s->offset+view_height)s->offset=bottom-view_height;}
    if(queued)u->input.activate=activate;
    cp_scroll_token scroll=cp_scroll_begin_ex(u,sub(id,1),(cp_rect){r.x+4,r.y+4,r.w-8,r.h-8},s->layout.height,&s->offset,(cp_scroll_options){.smooth_wheel=true,.overlay_bar=true});
    if(scroll.open){
        size_t first=cp_menu_layout_first(&s->layout,scroll.offset);
        for(size_t i=first;i<n&&s->layout.rows[i].top<scroll.offset+r.h-8;i++){cp_menu_metric m=s->layout.rows[i];cp_rect item={r.x+4,r.y+4+m.top-scroll.offset,r.w-8-gutter,m.height};
            if(entries[i].separator)cp_separator(u,(cp_rect){item.x+6,item.y+4,item.w-12,1});
            else if(cp_menu_row_control(u,sub(id,i+2),item,entries[i].label,entries[i].enabled,entries[i].checked,cp_menu_entry_options(entries+i),s->layout.icons,false).clicked){selected=(int)i;if(!entries[i].toggle&&!entries[i].keep_open)*open=false;}
        }cp_scroll_end(u,scroll);
    }
    cp_popup_end(u,token);if(queued)u->input.activate=saved_activate;u->input.escape=saved_escape;return selected;
}
int cp_dropdown_menu(cp_ui *u,uint64_t id,cp_rect anchor,const cp_menu_entry *items,size_t n,bool *open){return menu(u,id,anchor,items,n,open);}
int cp_context_menu(cp_ui *u,uint64_t id,cp_rect r,const cp_menu_entry *items,size_t n,bool *open){return menu(u,id,(cp_rect){r.x,r.y,fmaxf(r.w,0),0},items,n,open);}
typedef struct {float since;bool hovering;cp_rect last_rect;char last_label[256];} tooltip_state;
void cp_tooltip(cp_ui *u,uint64_t id,cp_rect anchor,const char *label,float delay){
    tooltip_state *s=cp_local(u,sub(id,0x746f6f6c746970),sizeof *s,NULL,NULL,NULL);if(!s)return;
    bool hovered=label&&*label&&!u->input.touch&&!u->input.down&&cp_hit(u,anchor);
    if(!hovered)s->hovering=false;
    else if(!s->hovering){s->hovering=true;s->since=u->time;}
    float dly=fmaxf(delay,0.0f);
    bool rested=hovered&&(u->time-s->since>=dly);
    if(hovered&&!rested){float rem=fmaxf(dly-(u->time-s->since),0.001f);if(rem<u->wake_after)u->wake_after=rem;}
    float sz=u->theme.font_size_sm>0.0f?u->theme.font_size_sm:u->theme.font_size;
    if(rested){
        float tw=u->text_backend?u->text_backend(u->text_user,u->canvas,anchor,label,sz,u->theme.tooltip_foreground,false):(float)strlen(label)*sz*0.55f;
        float width=fmaxf(tw+16.0f,24.0f),height=roundf(sz*1.35f+8.0f);
        s->last_rect=anchored(u,anchor,width,height);
        snprintf(s->last_label,sizeof s->last_label,"%s",label);
    }
    float fade=cp_control_fade(u,sub(id,0x74666164),rested);
    if(fade<=0.0f||s->last_rect.w<=0.0f||!s->last_label[0])return;
    cp_rect r=s->last_rect;
    if(rested)cp_access_put(u,sub(id,0x746970),CP_ACCESS_TOOLTIP,r,s->last_label,"",0,0,0,CP_ACCESS_READONLY);
    cp_scene_overlay_begin(u->canvas);cp_irect prev=u->canvas->clip;u->canvas->clip=(cp_irect){0,0,u->canvas->width,u->canvas->height};
    cp_shadow(u->canvas,r,u->theme.radius_sm,8,cp_control_alpha(u->theme.shadow,((float)(u->theme.shadow>>24)/255.0f)*fade));
    cp_rounded(u->canvas,r,u->theme.radius_sm,cp_control_alpha(u->theme.tooltip,fade));
    cp_control_text_aligned(u,u->canvas,(cp_rect){r.x+8,r.y,fmaxf(r.w-16,1),r.h},s->last_label,sz,cp_control_alpha(u->theme.tooltip_foreground,fade),1);
    cp_clip_pop(u->canvas,prev);cp_scene_overlay_end(u->canvas);
}
typedef struct {
    bool open,hovering_trigger,hovering_card,was_open,settled_open,capturing;
    float enter_time,leave_time,fade;
    cp_rect last_rect,layer_rect;
    size_t overlay_mark;
    cp_layer layer;
} hover_card_state;
static void hover_card_drop(void *data,void *user){(void)user;hover_card_state *s=data;cp_layer_dispose(&s->layer);}
static hover_card_state *hover_card_get_state(cp_ui *u,uint64_t resolved){
    uint64_t saved=u->scope;unsigned depth=u->scope_depth;u->scope=0;u->scope_depth=0;
    hover_card_state *s=cp_local(u,sub(resolved,UINT64_C(0x686f76657263)),sizeof *s,NULL,hover_card_drop,NULL);
    u->scope=saved;u->scope_depth=depth;return s;
}
static float hover_card_fade(cp_ui *u,uint64_t resolved,bool on){
    uint64_t saved=u->scope;unsigned depth=u->scope_depth;u->scope=0;u->scope_depth=0;
    float f=cp_control_fade(u,sub(resolved,UINT64_C(0x6863666164)),on);
    u->scope=saved;u->scope_depth=depth;return f;
}
cp_hover_card_token cp_hover_card_begin(cp_ui *u,uint64_t id,cp_rect trigger,float width,float height,float open_delay,float close_delay){
    cp_hover_card_token token={0};
    if(!u||!u->canvas||!isfinite(width)||!isfinite(height)||width<=0||height<=0)return token;
    uint64_t resolved=cp_ui_id(u,id);
    hover_card_state *s=hover_card_get_state(u,resolved);if(!s)return token;
    if(open_delay<=0)open_delay=0.5f;if(close_delay<=0)close_delay=0.15f;
    cp_rect card=anchored(u,trigger,width,height);
    float mx=u->input.mouse_x,my=u->input.mouse_y;
    bool over_trigger=!u->input.touch&&(!u->modal_id||u->popup_scope==u->modal_id)&&inside(trigger,mx,my);
    bool over_card=s->open&&!u->input.touch&&inside(card,mx,my);
    float bx0=fminf(trigger.x,card.x),bx1=fmaxf(trigger.x+trigger.w,card.x+card.w);
    float by0=fminf(trigger.y+trigger.h,card.y+card.h),by1=fmaxf(trigger.y,card.y);
    bool in_bridge=s->open&&!u->input.touch&&by1>=by0&&(by1-by0)<=12.0f&&mx>=bx0&&mx<bx1&&my>=by0&&my<=by1;
    if(!s->open){
        if(over_trigger){
            if(!s->hovering_trigger){s->hovering_trigger=true;s->enter_time=u->time;}
            if(u->time-s->enter_time>=open_delay){s->open=true;s->hovering_card=true;u->repaint=true;}
            else u->wake_after=fminf(u->wake_after,fmaxf(open_delay-(u->time-s->enter_time),0.001f));
        }else s->hovering_trigger=false;
    }else{
        if(u->input.escape){s->open=false;s->hovering_trigger=s->hovering_card=false;u->input.escape=false;u->repaint=true;}
        else if(over_trigger||over_card||in_bridge){s->hovering_card=true;}
        else{
            if(s->hovering_card||s->hovering_trigger){s->hovering_card=s->hovering_trigger=false;s->leave_time=u->time;}
            if(u->time-s->leave_time>=close_delay){s->open=false;u->repaint=true;}
            else u->wake_after=fminf(u->wake_after,fmaxf(close_delay-(u->time-s->leave_time),0.001f));
        }
    }
    token.popup.previous_clip=u->canvas->clip;
    token.popup.previous_scope=resolved;
    token.card=card;
    if(!s->open){
        if(s->was_open&&s->settled_open&&cp_scene_has_recorder(u->canvas)){
            cp_scene_overlay_capture_previous(u->canvas,resolved,popup_box_bounds(s->last_rect),&s->layer,&s->layer_rect);
        }
        s->was_open=false;s->settled_open=false;s->capturing=false;
        float fade=hover_card_fade(u,resolved,false);
        if(fade>0.0f){
            cp_scene_overlay_begin(u->canvas);cp_scene_overlay_set_owner(u->canvas,0);
            cp_irect saved_clip=u->canvas->clip;u->canvas->clip=(cp_irect){0,0,u->canvas->width,u->canvas->height};
            cp_shadow(u->canvas,s->last_rect,u->theme.radius_lg,16.0f,cp_control_alpha(u->theme.shadow,((float)(u->theme.shadow>>24)/255.0f)*fade));
            if(s->layer.pixels&&s->layer.width>0&&s->layer_rect.w>0&&s->layer_rect.h>0){
                cp_layer_draw(u->canvas,s->layer_rect,&s->layer,fade);
            }
            cp_clip_pop(u->canvas,saved_clip);cp_scene_overlay_end(u->canvas);
        }
        return token;
    }
    s->was_open=true;s->last_rect=card;
    float fade=hover_card_fade(u,resolved,true);
    s->fade=fade;
    cp_scene_overlay_begin(u->canvas);cp_scene_overlay_set_owner(u->canvas,0);
    u->canvas->clip=(cp_irect){0,0,u->canvas->width,u->canvas->height};
    cp_shadow(u->canvas,card,u->theme.radius_lg,16.0f,cp_control_alpha(u->theme.shadow,((float)(u->theme.shadow>>24)/255.0f)*fade));
    cp_scene_overlay_set_owner(u->canvas,resolved);
    if(fade<1.0f&&cp_scene_has_recorder(u->canvas)){s->overlay_mark=cp_scene_overlay_mark(u->canvas);s->capturing=true;s->settled_open=false;}
    else{s->capturing=false;s->settled_open=true;}
    cp_rounded_box(u->canvas,card,u->theme.radius_lg,1.0f,u->theme.surface,u->theme.border);
    cp_clip_push(u->canvas,card);
    token.popup.open=true;
    return token;
}
void cp_hover_card_end(cp_ui *u,cp_hover_card_token token){
    if(!token.popup.open)return;
    hover_card_state *s=hover_card_get_state(u,token.popup.previous_scope);
    cp_clip_pop(u->canvas,token.popup.previous_clip);
    if(s&&s->capturing&&cp_scene_has_recorder(u->canvas)){
        cp_rect lr={0};
        if(cp_scene_overlay_capture_current(u->canvas,s->overlay_mark,popup_box_bounds(s->last_rect),&s->layer,&lr)){
            s->layer_rect=lr;
            cp_irect sc=u->canvas->clip;u->canvas->clip=(cp_irect){0,0,u->canvas->width,u->canvas->height};
            cp_layer_draw(u->canvas,lr,&s->layer,s->fade);
            cp_clip_pop(u->canvas,sc);
        }
        s->capturing=false;
    }
    cp_scene_overlay_end(u->canvas);
}
bool cp_resizable_ex(cp_ui *u,uint64_t id,cp_rect r,bool horizontal,float *size,cp_resizable_options options,cp_rect *first,cp_rect *second){
    if(!u||!u->canvas||!size||!first||!second||!isfinite(*size)||!isfinite(options.min_size)||!isfinite(options.max_size)||!isfinite(options.min_rest))return false;
    float length=horizontal?r.w:r.h;if(!isfinite(length)||length<=8.0f||!isfinite(r.x)||!isfinite(r.y)||!isfinite(r.w)||!isfinite(r.h)||r.w<=0.0f||r.h<=0.0f)return false;
    float avail=length-8.0f,lo=fmaxf(0.0f,options.min_size),hi_rest=fmaxf(0.0f,avail-fmaxf(0.0f,options.min_rest));
    float hi=options.max_size>0.0f?fminf(options.max_size,hi_rest):hi_rest;if(lo>hi)lo=hi;
    float old=*size;*size=fminf(hi,fmaxf(lo,*size));
    float at=options.size_second?(avail-*size):*size;
    cp_rect handle=horizontal?(cp_rect){r.x+at,r.y,8.0f,r.h}:(cp_rect){r.x,r.y+at,r.w,8.0f};
    cp_response response=cp_respond(u,id,handle);cp_access_flags(u,response.id,CP_ACCESS_DRAGGABLE,CP_ACCESS_DRAGGABLE);
    if(response.hovered||response.pressed)u->cursor=horizontal?CP_CURSOR_RESIZE_H:CP_CURSOR_RESIZE_V;
    if(!u->disabled&&u->active==response.id&&(u->input.down||u->input.released)&&!u->input.cancel){
        float mouse=horizontal?u->input.mouse_x-r.x:u->input.mouse_y-r.y;
        *size=fminf(hi,fmaxf(lo,options.size_second?(length-mouse-4.0f):(mouse-4.0f)));
    }
    if(response.focused){
        float delta=8.0f*(float)((u->input.right||u->input.down_key?1:0)-(u->input.left||u->input.up?1:0));
        if(options.size_second)delta=-delta;
        *size=fminf(hi,fmaxf(lo,*size+delta));
    }
    at=options.size_second?(avail-*size):*size;
    *first=horizontal?(cp_rect){r.x,r.y,at,r.h}:(cp_rect){r.x,r.y,r.w,at};
    *second=horizontal?(cp_rect){r.x+at+8.0f,r.y,length-at-8.0f,r.h}:(cp_rect){r.x,r.y+at+8.0f,r.w,length-at-8.0f};
    cp_rect div=horizontal?(cp_rect){r.x+at+3.0f,r.y,2.0f,r.h}:(cp_rect){r.x,r.y+at+3.0f,r.w,2.0f};
    cp_fill_rect(u->canvas,cp_snap_rule(div,u->canvas->scale),response.hovered||response.pressed?u->theme.accent:u->theme.border);
    return old!=*size;
}
bool cp_resizable(cp_ui *u,uint64_t id,cp_rect r,bool horizontal,float *fraction,float min,float max,cp_rect *first,cp_rect *second){
    if(!fraction||!first||!second||!isfinite(*fraction)||!isfinite(min)||!isfinite(max)||min<0||max>1||min>max)return false;
    float length=horizontal?r.w:r.h;if(!isfinite(length)||length<=8)return false;float old=*fraction;*fraction=fminf(max,fmaxf(min,*fraction));
    float at=(length-8)*(*fraction);cp_rect handle=horizontal?(cp_rect){r.x+at,r.y,8,r.h}:(cp_rect){r.x,r.y+at,r.w,8};cp_response response=cp_respond(u,id,handle);cp_access_flags(u,response.id,CP_ACCESS_DRAGGABLE,CP_ACCESS_DRAGGABLE);if(response.hovered||response.pressed)u->cursor=horizontal?CP_CURSOR_RESIZE_H:CP_CURSOR_RESIZE_V;
    if(!u->disabled&&u->active==response.id&&(u->input.down||u->input.released)&&!u->input.cancel){float mouse=horizontal?u->input.mouse_x-r.x:u->input.mouse_y-r.y;*fraction=fminf(max,fmaxf(min,(mouse-4)/(length-8)));}
    if(response.focused)*fraction=fminf(max,fmaxf(min,*fraction+0.01f*((u->input.right||u->input.down_key?1:0)-(u->input.left||u->input.up?1:0))));
    at=(length-8)*(*fraction);*first=horizontal?(cp_rect){r.x,r.y,at,r.h}:(cp_rect){r.x,r.y,r.w,at};*second=horizontal?(cp_rect){r.x+at+8,r.y,length-at-8,r.h}:(cp_rect){r.x,r.y+at+8,r.w,length-at-8};
    cp_rect div=horizontal?(cp_rect){r.x+at+3,r.y,2,r.h}:(cp_rect){r.x,r.y+at+3,r.w,2};
    cp_fill_rect(u->canvas,cp_snap_rule(div,u->canvas->scale),response.hovered||response.pressed?u->theme.accent:u->theme.border);return old!=*fraction;
}
bool cp_toast_push(cp_toasts *t,const char *message,cp_tone tone,double now,double seconds){
    if(!t||!message||!isfinite(now)||!isfinite(seconds)||!isfinite(now+seconds)||seconds<=0)return false;
    size_t bytes=strlen(message)+1;char *copy=malloc(bytes);if(!copy)return false;memcpy(copy,message,bytes);
    if(t->count==16){free((void *)t->items[0].message);memmove(t->items,t->items+1,15*sizeof *t->items);t->count=15;}
    t->items[t->count++]=(cp_toast){copy,tone,now+seconds};return true;
}
void cp_toast_draw(cp_ui *u,cp_toasts *t,cp_rect viewport){
    if(!t)return;size_t keep=0;for(size_t i=0;i<t->count;i++)if(t->items[i].expires>u->time)t->items[keep++]=t->items[i];else free((void *)t->items[i].message);t->count=keep;
    if(!t->count)return;
    cp_scene_overlay_begin(u->canvas);cp_irect prev_clip=u->canvas->clip;u->canvas->clip=(cp_irect){0,0,u->canvas->width,u->canvas->height};
    cp_theme th=u->theme;float width=fminf(340.0f,fmaxf(viewport.w-24.0f,120.0f)),y=viewport.y+viewport.h-64.0f;size_t remove_idx=SIZE_MAX;
    for(size_t i=t->count;i-->0;){
        const char *msg=t->items[i].message?t->items[i].message:"";
        uint64_t key=cp_id_bytes(UINT64_C(0x746f617374),msg,strlen(msg));
        key=cp_id_bytes(key,&t->items[i].expires,sizeof t->items[i].expires);
        key=cp_id_bytes(key,&t->items[i].message,sizeof t->items[i].message);
        if(!key)key=1;
        float fade=cp_control_fade_slower(u,sub(key,0x74666164),true,POPUP_REVEAL);
        double rem=t->items[i].expires-u->time;
        double out_dur=(double)th.motion*(double)POPUP_REVEAL;
        if(out_dur>0.0&&rem<out_dur&&rem>0.0){
            float out=cp_easing_at((cp_easing){CP_EASE_OUT,0,0,0,0},(float)(rem/out_dur));
            fade=fminf(fade,out);u->repaint=true;
        }
        float slide=(1.0f-fade)*24.0f;
        cp_rect r={viewport.x+viewport.w-width-12.0f,y+slide,width,48.0f};
        uint32_t bg=cp_control_alpha(th.surface,fade),border=cp_control_alpha(th.border,fade);
        uint32_t sh=cp_control_alpha(th.shadow,((th.shadow>>24)/255.0f)*fade);
        cp_shadow(u->canvas,r,th.radius_lg,16.0f,sh);cp_rounded_box(u->canvas,r,th.radius_lg,1.0f,bg,border);
        cp_access_put(u,key,CP_ACCESS_ALERT,r,msg,"",0,0,0,CP_ACCESS_READONLY);
        cp_access_set_details(u,cp_ui_id(u,key),(cp_access_details){.live=CP_ACCESS_LIVE_POLITE});
        uint32_t tone_c=t->items[i].tone==CP_NEUTRAL?th.muted:cp_tone_color(u,t->items[i].tone);
        const char *icon_name=t->items[i].tone==CP_SUCCESS?"Check":t->items[i].tone==CP_WARNING?"Warning":t->items[i].tone==CP_DANGER?"Alert":"Info";
        const cp_icon *ic=cp_icon_find(icon_name);float lx=r.x+14.0f;
        if(ic){cp_icon_draw_snapped(u->canvas,ic,(cp_rect){lx,r.y+15.0f,18.0f,18.0f},cp_control_alpha(tone_c,fade));lx+=26.0f;}
        cp_rect close_r={r.x+r.w-32.0f,r.y+12.0f,24.0f,24.0f};
        cp_response cr=cp_respond_menu(u,sub(key,0x74636c73),close_r);
        if(cr.hovered)cp_rounded(u->canvas,close_r,th.radius_sm,cp_control_alpha(th.hover,fade));
        cp_icon_draw_snapped(u->canvas,cp_icon_find("Close"),(cp_rect){close_r.x+5.0f,close_r.y+5.0f,14.0f,14.0f},cp_control_alpha(th.muted,fade));
        if(cr.clicked)remove_idx=i;
        cp_control_text_aligned(u,u->canvas,(cp_rect){lx,r.y,fmaxf(1.0f,close_r.x-4.0f-lx),r.h},msg,th.font_size,cp_control_alpha(th.text,fade),0);
        y-=56.0f;
    }
    if(remove_idx<t->count){free((void *)t->items[remove_idx].message);memmove(t->items+remove_idx,t->items+remove_idx+1,(t->count-remove_idx-1)*sizeof *t->items);t->count--;u->repaint=true;}
    cp_clip_pop(u->canvas,prev_clip);cp_scene_overlay_end(u->canvas);
    for(size_t i=0;i<t->count;i++)u->wake_after=fminf(u->wake_after,fmaxf((float)(t->items[i].expires-u->time),0.001f));
}
void cp_toasts_dispose(cp_toasts *t){if(t){for(size_t i=0;i<t->count;i++)free((void *)t->items[i].message);memset(t,0,sizeof *t);}}
bool cp_field(cp_ui *u,uint64_t id,cp_rect r,const char *label,char *value,size_t capacity,cp_validator validate,void *user){
    cp_label(u,(cp_rect){r.x,r.y,r.w,24},label,u->theme.text);size_t start=cp_access_build_count(u);cp_rect input={r.x,r.y+28,r.w,fmaxf(28,r.h-52)};bool changed=cp_text_input(u,id,input,value,capacity);
    const char *error=validate?validate(value,user):NULL;cp_access_annotate_field(u,start,label,error,error?CP_ACCESS_INVALID:0);
    if(error){cp_stroke outline[8];cp_stroke_rounded((cp_rect){input.x+.5f,input.y+.5f,input.w-1,input.h-1},u->theme.radius,outline);cp_stroke_draw(u->canvas,outline,8,1,cp_tone_color(u,CP_DANGER));cp_label(u,(cp_rect){r.x,r.y+r.h-22,r.w,22},error,cp_tone_color(u,CP_DANGER));}return changed;
}

static cp_panel_token panel_begin_anim(cp_ui *u,uint64_t id,cp_rect r,const char *title,bool *open,bool grip,popup_anim_kind anim_kind,float radius,float drawer_drag,float scrim_scale){
    cp_panel_token token={0};token.panel=r;token.body=(cp_rect){r.x+16,r.y+(grip?72:52),fmaxf(r.w-32,0),fmaxf(r.h-(grip?88:68),0)};
    if(!open)return token;
    uint64_t resolved=cp_ui_id(u,id),parent=u->popup_scope;
    popup_state *state=popup_get_state(u,resolved);
    if(!state)return token;
    if(*open&&state->was_open&&(!u->modal_id||u->modal_id==resolved)&&u->input.pressed&&!inside(r,u->input.mouse_x,u->input.mouse_y)){*open=false;u->input_used=true;u->repaint=true;}
    token.popup=popup_begin_anim(u,id,r,(cp_rect){0},open,true,false,radius,anim_kind,POPUP_REVEAL,32.0f,anim_kind==POPUP_ANIM_DRAWER?-4.0f:12.0f,popup_modal_shadow(u),drawer_drag,scrim_scale);
    if(!token.popup.open)return token;
    cp_access_put_resolved(u,(cp_access_node){resolved,parent,CP_ACCESS_DIALOG,r,title?title:"Panel","",0,0,0,0});
    cp_label(u,(cp_rect){r.x+16,r.y+(grip?28:8),fmaxf(r.w-72,0),32},title?title:"Panel",u->theme.text);
    if(close_button(u,sub(id,0x636c6f7365),(cp_rect){r.x+r.w-42,r.y+(grip?28:8),32,32}))*open=false;
    return token;
}
cp_panel_token cp_sheet_begin(cp_ui *u,uint64_t id,cp_side side,float size,const char *title,bool *open){
    if(!u||!u->canvas||side<CP_SIDE_LEFT||side>CP_SIDE_BOTTOM||!isfinite(size)||size<=0)return (cp_panel_token){0};
    float w=u->canvas->width/u->canvas->scale,h=u->canvas->height/u->canvas->scale;cp_rect r={8,8,fmaxf(w-16,1),fmaxf(h-16,1)};
    if(side==CP_SIDE_LEFT||side==CP_SIDE_RIGHT){r.w=fminf(size,fmaxf(w-48,1));if(side==CP_SIDE_RIGHT)r.x=w-r.w-8;}
    else{r.h=fminf(size,fmaxf(h-48,1));if(side==CP_SIDE_BOTTOM)r.y=h-r.h-8;}
    popup_anim_kind kind=side==CP_SIDE_LEFT?POPUP_ANIM_SHEET_LEFT:side==CP_SIDE_RIGHT?POPUP_ANIM_SHEET_RIGHT:side==CP_SIDE_TOP?POPUP_ANIM_SHEET_TOP:POPUP_ANIM_SHEET_BOTTOM;
    return panel_begin_anim(u,id,r,title,open,false,kind,u->theme.radius_lg,0.0f,1.0f);
}
typedef struct {bool dragging;float start,offset;} drawer_state;
cp_panel_token cp_drawer_begin(cp_ui *u,uint64_t id,float width,float height,const char *title,bool *open){
    if(!u||!u->canvas||!open||!isfinite(width)||!isfinite(height)||width<=0||height<88)return (cp_panel_token){0};
    drawer_state *s=cp_local(u,sub(id,0x64726167),sizeof *s,NULL,NULL,NULL);if(!s)return (cp_panel_token){0};
    float w=u->canvas->width/u->canvas->scale,h=u->canvas->height/u->canvas->scale;width=fminf(width,fmaxf(w-16,1));height=fminf(height,fmaxf(h-16,1));
    if(!*open){s->offset=0;s->dragging=false;}
    if(s->dragging){s->offset=fmaxf(0,u->input.mouse_y-s->start);u->repaint=true;
        if(u->input.cancel){s->dragging=false;s->offset=0;}
        else if(u->input.released){s->dragging=false;if(s->offset>fminf(120,height/3))*open=false;}
    }else if(s->offset>0){if(u->theme.motion<=0)s->offset=0;else{s->offset=cp_animate(s->offset,0,18.0f,u->dt);if(s->offset<0.5f)s->offset=0;}u->repaint=true;}
    cp_rect r={(w-width)*0.5f,h-height+s->offset,width,height};
    float scrim_scale=1.0f-fminf(1.0f,s->offset/fmaxf(height,1.0f));
    cp_panel_token token=panel_begin_anim(u,id,r,title,open,true,POPUP_ANIM_DRAWER,u->theme.radius_lg*1.5f,s->offset,scrim_scale);
    if(token.popup.open){cp_response grip=cp_respond(u,sub(id,0x68616e646c65),(cp_rect){r.x,r.y,r.w,20});cp_access_flags(u,grip.id,CP_ACCESS_DRAGGABLE,CP_ACCESS_DRAGGABLE);
        if(grip.pressed&&!s->dragging){s->dragging=true;s->start=u->input.mouse_y-s->offset;}
        cp_rounded(u->canvas,(cp_rect){r.x+r.w*0.5f-18,r.y+8,36,4},2,u->theme.muted);
    }return token;
}
void cp_panel_end(cp_ui *u,cp_panel_token token){cp_popup_end(u,token.popup);}
cp_alert_result cp_alert_dialog(cp_ui *u,uint64_t id,const char *title,const char *description,const char *cancel,const char *confirm,bool danger,bool *open){
    if(!u||!u->canvas||!open)return CP_ALERT_NONE;bool was=*open;float w=u->canvas->width/u->canvas->scale,h=u->canvas->height/u->canvas->scale;
    float width=fminf(420,fmaxf(w-32,1)),height=fminf(200,fmaxf(h-32,1));cp_rect r={(w-width)*0.5f,(h-height)*0.5f,width,height};
    uint64_t resolved=cp_ui_id(u,id),parent=u->popup_scope;cp_popup_token token=cp_popup_begin(u,id,r,open,true);
    if(!token.open)return was&&!*open?CP_ALERT_CANCELLED:CP_ALERT_NONE;
    cp_access_put_resolved(u,(cp_access_node){resolved,parent,CP_ACCESS_DIALOG,r,title,"",0,0,0,0});
    cp_label(u,(cp_rect){r.x+16,r.y+12,r.w-32,32},title,u->theme.text);if(description)cp_label(u,(cp_rect){r.x+16,r.y+50,r.w-32,52},description,u->theme.muted);
    cp_alert_result result=CP_ALERT_NONE;float button=fmaxf((r.w-48)*0.5f,1);
    if(cp_button(u,sub(id,1),(cp_rect){r.x+16,r.y+r.h-52,button,36},cancel?cancel:u->locale.cancel)){*open=false;result=CP_ALERT_CANCELLED;}
    if(cp_button_ex(u,sub(id,2),(cp_rect){r.x+32+button,r.y+r.h-52,button,36},confirm?confirm:u->locale.ok,(cp_button_options){.variant=danger?CP_BUTTON_DANGER:CP_BUTTON_PRIMARY})){*open=false;result=CP_ALERT_CONFIRMED;}
    cp_popup_end(u,token);return result;
}
typedef struct {cp_date visible;bool initialized,choosing;} range_picker_state;
bool cp_date_range_picker_ex(cp_ui *u,uint64_t id,cp_rect r,cp_date *start,cp_date *end,bool *open,cp_calendar_options options){
    if(!start||!end||!open)return false;char a[11],b[11],label[32];cp_date_format(*start,a);cp_date_format(*end,b);snprintf(label,sizeof label,"%s / %s",a,b);
    if(popup_trigger(u,id,r,(popup_trig_cfg){.label=label,.lead_icon="Calendar",.open=*open}))*open=!*open;
    range_picker_state *s=cp_local(u,sub(id,0x72616e6765),sizeof *s,NULL,NULL,NULL);if(!s)return false;
    if(!s->initialized){s->visible=(cp_date){start->year,start->month,1};s->initialized=true;}
    cp_rect popup=anchored(u,r,300,300);cp_popup_token token=cp_popup_begin(u,sub(id,1),popup,open,false);bool changed=false;
    if(token.open){bool choosing=s->choosing;changed=cp_calendar_range_ex(u,sub(id,2),(cp_rect){popup.x+8,popup.y+8,popup.w-16,popup.h-16},&s->visible,start,end,&s->choosing,options);if(choosing&&!s->choosing)*open=false;cp_popup_end(u,token);}
    return changed;
}
bool cp_date_range_picker(cp_ui *u,uint64_t id,cp_rect r,cp_date *start,cp_date *end,bool *open){
    return cp_date_range_picker_ex(u,id,r,start,end,open,(cp_calendar_options){0});
}
void cp_avatar_group(cp_ui *u,cp_rect r,const char *const *initials,const uint32_t *backgrounds,size_t count,size_t limit){
    if(!u||!initials||r.w<=0||r.h<=0||!isfinite(r.w)||!isfinite(r.h))return;
    float size=fminf(r.h,r.w),step=size*0.72f;if(step<=0)return;double slots=fmax(1,floor(((double)r.w-size)/step)+1);size_t fit=count;if(slots<(double)fit)fit=(size_t)slots;
    size_t shown=count;if(shown>limit)shown=limit;bool more=shown<count;
    if(shown>fit||(more&&shown==fit)){shown=fit>1?fit-1:0;more=shown<count;}
    for(size_t i=0;i<shown;i++){cp_rect circle={r.x+(float)i*step,r.y,size,size};cp_circle(u->canvas,(cp_point){circle.x+size/2,circle.y+size/2},size/2,u->theme.background);circle.x+=2;circle.y+=2;circle.w-=4;circle.h-=4;cp_avatar(u,circle,initials[i],backgrounds?backgrounds[i]:u->theme.accent);}
    if(more){char label[32];snprintf(label,sizeof label,"+%zu",count-shown);cp_avatar(u,(cp_rect){r.x+(float)shown*step,r.y,size,size},label,u->theme.surface);}
}
