#include "c_port_style.h"
#include "c_port_theme.h"
#include "c_port_access.h"
#include "c_port_draw.h"
#include "control_visual.h"
#include <math.h>
#include <string.h>
typedef struct {float from,to,progress,shown;uint64_t frame;bool ready;} animation;
static float step(cp_ui *u,animation *a,float target,cp_motion motion,bool length){
    if(!a->ready){a->from=a->to=a->shown=target;a->progress=1;a->ready=true;a->frame=u->frame;return target;}
    bool starts=target!=a->to;float dt=(starts||a->frame!=u->frame)?u->dt:0;a->frame=u->frame;
    if(starts){a->from=a->shown;a->to=target;a->progress=0;}
    float seconds=u->theme.motion>0?motion.seconds:0;
    float duration=length?seconds:seconds*fabsf(a->to-a->from);
    if(!(duration>0)||!isfinite(duration))a->progress=1;
    else if(isfinite(dt)&&dt>0)a->progress=fminf(1,a->progress+dt/duration);
    a->shown=a->progress>=1?a->to:a->from+(a->to-a->from)*cp_easing_at(motion.easing,a->progress);
    if(a->shown!=target)u->repaint=true;return a->shown;
}
static animation *local(cp_ui *u,uint64_t id){return cp_local(u,cp_id_u64(id,0x616e696d76616c),sizeof(animation),NULL,NULL,NULL);}
float cp_animate_value(cp_ui *u,uint64_t id,float target,cp_motion motion){if(!u||!isfinite(target))return target;animation *a=local(u,id);return a?step(u,a,target,motion,false):target;}
float cp_control_fade_slower(cp_ui *u,uint64_t id,bool on,float factor){if(!u)return on?1.f:0.f;animation *a=local(u,id);if(!a)return on?1.f:0.f;if(!a->ready){a->from=a->to=a->shown=0;a->progress=1;a->ready=true;a->frame=u->frame;}return step(u,a,on?1.f:0.f,cp_motion_make(u->theme.motion*factor),false);}
float cp_control_fade(cp_ui *u,uint64_t id,bool on){return cp_control_fade_slower(u,id,on,1.0f);}
float cp_animate_length(cp_ui *u,uint64_t id,float target,float factor){if(!u||!isfinite(target))return target;animation *a=local(u,id);return a?step(u,a,target,cp_motion_make(u->theme.motion*factor),true):target;}
void cp_repaint_after(cp_ui *u,float seconds){if(!u||isnan(seconds))return;if(seconds<=0)u->repaint=true;else if(seconds<u->wake_after)u->wake_after=seconds;}
cp_style_token cp_style_push(const cp_ui *u){return (cp_style_token){u->theme,u->font,u->locale,u->disabled,u->invalid,u->frame,u->translation_revision};}
bool cp_style_pop(cp_ui *u,cp_style_token t){if(!u||t.frame!=u->frame)return false;if(!cp_set_font(u,t.font.family,t.font.weight,t.font.italic))return false;u->theme=t.theme;u->locale=t.locale;u->translation_revision=t.translation_revision;u->disabled=t.disabled;u->invalid=t.invalid;return true;}
typedef struct {cp_theme from,to,shown;animation blend;bool ready;} theme_animation;
cp_theme cp_animate_theme(cp_ui *u,uint64_t id,cp_theme target,float seconds){
    theme_animation *a=cp_local(u,cp_id_u64(id,0x7468656d65616e),sizeof *a,NULL,NULL,NULL);if(!a)return target;
    if(!a->ready){a->from=a->to=a->shown=target;a->ready=true;step(u,&a->blend,1,cp_motion_make(seconds),true);return target;}
    if(memcmp(&a->to,&target,sizeof target)){a->from=a->shown;a->to=target;a->blend=(animation){0,1,0,0,u->frame-1,true};}
    float t=step(u,&a->blend,1,cp_motion_make(seconds),true);a->shown=cp_theme_blend(a->from,target,t);return a->shown;
}
float cp_control_height(cp_theme t,cp_control_size size){return size==CP_SIZE_SMALL?t.control_height_sm:size==CP_SIZE_LARGE?t.control_height_lg:t.control_height;}
static uint32_t mix(uint32_t a,uint32_t b,float amount){cp_color x={(a>>16&255)/255.f,(a>>8&255)/255.f,(a&255)/255.f,(a>>24)/255.f},y={(b>>16&255)/255.f,(b>>8&255)/255.f,(b&255)/255.f,(b>>24)/255.f};return cp_color_argb(cp_color_mix(x,y,amount));}
static uint32_t opacity(uint32_t c,float a){a=fminf(1,fmaxf(0,a));return (c&0xffffff)|((uint32_t)((c>>24)*a)<<24);}
static void stroke(cp_canvas *c,cp_rect r,float radius,float width,uint32_t color){cp_stroke edges[8];cp_stroke_rounded(r,fmaxf(0,radius),edges);cp_stroke_draw(c,edges,8,width,color);}
typedef struct {const char *label;cp_button_options options;uint32_t bg,text,border;float ring;} button_paint;
static void button_painter(cp_ui *u,cp_canvas *c,cp_rect r,void *user){button_paint *p=user;cp_button_options o=p->options;cp_theme t=u->theme;const char *label=p->label;uint32_t bg=p->bg,text=p->text,border=p->border;float ring=p->ring;
    cp_rounded_box(c,r,t.radius,border?1.0f:0.0f,bg,border);
    if(ring>0)stroke(c,(cp_rect){r.x-2,r.y-2,r.w+4,r.h+4},t.radius+2,2,opacity(t.ring,ring));
    float font=o.size==CP_SIZE_SMALL?t.font_size_sm:o.size==CP_SIZE_LARGE?t.font_size+1:t.font_size,icon=font+2,gap=t.spacing*.75f;
    bool has_icon=o.loading||o.icon,icon_only=o.icon_only&&has_icon;float label_width=0;
    if(!icon_only&&u->text_backend)label_width=u->text_backend(u->text_user,c,r,label,font,text,false);
    float padding=o.variant==CP_BUTTON_LINK?2:t.spacing*(o.size==CP_SIZE_SMALL?1.25f:o.size==CP_SIZE_LARGE?2.25f:1.75f);
    float room=fmaxf(0,r.w-2*padding),extras=(has_icon?icon:0)+(!icon_only&&o.icon_end?icon:0);
    if(!icon_only){if(has_icon)extras+=gap;if(o.icon_end)extras+=gap;label_width=fminf(label_width,fmaxf(0,room-extras));}
    float total=icon_only?icon:extras+label_width,x=r.x+(r.w-total)*.5f;
    cp_irect clip=cp_clip_push(c,r);
    if(has_icon){cp_rect ir={x,r.y+(r.h-icon)*.5f,icon,icon};if(o.loading){uint32_t old=u->theme.text;u->theme.text=text;cp_canvas *old_canvas=u->canvas;u->canvas=c;cp_spinner(u,ir,CP_NEUTRAL);u->canvas=old_canvas;u->theme.text=old;}else cp_icon_draw_snapped(c,cp_icon_find(o.icon),ir,text);x+=icon+gap;}
    if(!icon_only){cp_control_text(u,c,(cp_rect){x,r.y,label_width,r.h},label,font,text);x+=label_width+gap;if(o.icon_end)cp_icon_draw_snapped(c,cp_icon_find(o.icon_end),(cp_rect){x,r.y+(r.h-icon)*.5f,icon,icon},text);}
    cp_clip_pop(c,clip);
}
cp_size cp_button_size(cp_ui *u,const char *label,cp_button_options o){
    if(!u)return (cp_size){0,0};
    cp_theme t=u->theme;float h=cp_control_height(t,o.size);
    float font=o.size==CP_SIZE_SMALL?t.font_size_sm:o.size==CP_SIZE_LARGE?t.font_size+1.0f:t.font_size;
    float icon=font+2.0f,gap=t.spacing*0.75f;
    bool has_icon=o.loading||o.icon,icon_only=o.icon_only&&has_icon;
    if(icon_only)return (cp_size){h,h};
    float tw=(label&&u->text_backend)?u->text_backend(u->text_user,u->canvas,(cp_rect){0,0,10000,h},label,font,t.text,false):(label?(float)strlen(label)*font*0.5f:0.0f);
    float padding=o.variant==CP_BUTTON_LINK?2.0f:t.spacing*(o.size==CP_SIZE_SMALL?1.25f:o.size==CP_SIZE_LARGE?2.25f:1.75f);
    float extras=(has_icon?icon:0.0f)+(o.icon_end?icon:0.0f);
    if(has_icon)extras+=gap;if(o.icon_end)extras+=gap;
    return (cp_size){ceilf(padding*2.0f+extras+fmaxf(tw,0.0f)),h};
}
bool cp_button_ex(cp_ui *u,uint64_t id,cp_rect r,const char *label,cp_button_options o){
    if(!u||!u->canvas||!label||!isfinite(r.w)||!isfinite(r.h)||r.w<=0||r.h<=0)return false;
    bool previous=u->disabled;u->disabled|=o.disabled||o.loading;
    cp_response response=cp_respond(u,id,r);cp_access_put_resolved(u,(cp_access_node){response.id,u->popup_scope,CP_ACCESS_BUTTON,r,label,"",0,0,0,u->disabled?CP_ACCESS_DISABLED:0});
    cp_theme t=u->theme;float hover=cp_animate_value(u,cp_id_u64(id,0x686f766572),response.hovered&&!u->disabled?1.f:0.f,cp_motion_make(t.motion));
    float ring=cp_control_fade(u,cp_id_u64(id,0x72696e67),response.focused&&u->focus_visible);
    uint32_t bg=t.secondary,over=mix(bg,t.secondary_foreground,.05f),down=mix(bg,t.secondary_foreground,.1f),text=t.secondary_foreground,border=0;
    switch(o.variant){case CP_BUTTON_PRIMARY:bg=t.accent;over=t.accent_hover;down=t.accent_active;text=t.accent_foreground;break;
    case CP_BUTTON_DANGER:bg=t.danger;over=t.danger_hover;down=t.danger_active;text=t.danger_foreground;break;
    case CP_BUTTON_OUTLINE:bg=t.surface;over=t.hover;down=mix(t.hover,t.text,.06f);text=t.text;border=t.border_strong;break;
    case CP_BUTTON_GHOST:bg=t.hover&0xffffff;over=t.hover;down=mix(t.hover,t.text,.06f);text=t.text;break;
    case CP_BUTTON_LINK:bg=over=down=t.hover&0xffffff;text=mix(t.accent,t.accent_hover,hover);break;default:break;}
    bg=response.pressed?down:mix(bg,over,hover);float dim=u->disabled&&!o.loading?t.disabled_opacity:1;
    button_paint paint={label,o,bg,text,border,ring};cp_control_visual(u,id,r,dim,button_painter,&paint);u->disabled=previous;return response.clicked;
}
