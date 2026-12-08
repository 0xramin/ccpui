/* New immediate-mode C API. Experimental; see STATUS.csv for parity limits. */
#include "c_port.h"
#include "c_port_widgets.h"
#include "c_port_edit.h"
#include "c_port_access.h"
#include "c_port_action.h"
#include "c_port_style.h"
#include "c_port_control_options.h"
#include "c_port_intl.h"
#include "c_port_i18n.h"
#include "c_port_touch.h"
#include "edit_touch.h"
#include "menu_internal.h"
#include "control_visual.h"
#include <math.h>
#include <string.h>
static void box(cp_ui *,uint64_t,cp_rect);
static float clamp(float x,float a,float b){return x<a?a:x>b?b:x;}
static bool contains(cp_rect r,float x,float y){return x>=r.x&&y>=r.y&&x<r.x+r.w&&y<r.y+r.h;}
void cp_ui_init(cp_ui *u,cp_text_backend text,void *user){
    memset(u,0,sizeof *u);u->theme=cp_dark_theme();u->locale=cp_locale_en();u->text_backend=text;u->text_user=user;strcpy(u->font.family,"Segoe UI");u->font.weight=400;
}
bool cp_set_locale(cp_ui *u,const cp_locale *locale){
    if(!u||!locale)return false;
    if(!locale->ok||!cp_utf8_valid(locale->ok,strlen(locale->ok)))return false;
    if(!locale->cancel||!cp_utf8_valid(locale->cancel,strlen(locale->cancel)))return false;
    if(!locale->cut||!cp_utf8_valid(locale->cut,strlen(locale->cut)))return false;
    if(!locale->copy||!cp_utf8_valid(locale->copy,strlen(locale->copy)))return false;
    if(!locale->paste||!cp_utf8_valid(locale->paste,strlen(locale->paste)))return false;
    if(!locale->select_all||!cp_utf8_valid(locale->select_all,strlen(locale->select_all)))return false;
    if(!locale->decrease||!cp_utf8_valid(locale->decrease,strlen(locale->decrease)))return false;
    if(!locale->increase||!cp_utf8_valid(locale->increase,strlen(locale->increase)))return false;
    if(!locale->clear||!cp_utf8_valid(locale->clear,strlen(locale->clear)))return false;
    if(!locale->close||!cp_utf8_valid(locale->close,strlen(locale->close)))return false;
    if(!locale->show_password||!cp_utf8_valid(locale->show_password,strlen(locale->show_password)))return false;
    if(!locale->hide_password||!cp_utf8_valid(locale->hide_password,strlen(locale->hide_password)))return false;
    if(!locale->search||!cp_utf8_valid(locale->search,strlen(locale->search)))return false;
    if(!locale->no_results||!cp_utf8_valid(locale->no_results,strlen(locale->no_results)))return false;
    for(size_t i=0;i<12;i++)if(!locale->months[i]||!cp_utf8_valid(locale->months[i],strlen(locale->months[i])))return false;
    for(size_t i=0;i<7;i++)if(!locale->weekdays[i]||!cp_utf8_valid(locale->weekdays[i],strlen(locale->weekdays[i])))return false;
    if(!locale->month_heading||!cp_utf8_valid(locale->month_heading,strlen(locale->month_heading)))return false;
    if(!locale->previous_month||!cp_utf8_valid(locale->previous_month,strlen(locale->previous_month)))return false;
    if(!locale->next_month||!cp_utf8_valid(locale->next_month,strlen(locale->next_month)))return false;
    if(!locale->pick_date||!cp_utf8_valid(locale->pick_date,strlen(locale->pick_date)))return false;
    if(!locale->pick_date_range||!cp_utf8_valid(locale->pick_date_range,strlen(locale->pick_date_range)))return false;
    if(!locale->saturation_brightness||!cp_utf8_valid(locale->saturation_brightness,strlen(locale->saturation_brightness)))return false;
    if(!locale->hue||!cp_utf8_valid(locale->hue,strlen(locale->hue)))return false;
    if(!locale->opacity||!cp_utf8_valid(locale->opacity,strlen(locale->opacity)))return false;
    u->locale=*locale;u->repaint=true;return true;
}
void cp_scroll_dispose(cp_ui *);
void cp_scroll_finish(cp_ui *);
void cp_ui_boxes_dispose(cp_ui *);
void cp_ui_dispose(cp_ui *u){if(u){cp_ui_translations(u,NULL);cp_word_break_dispose(u);cp_scroll_dispose(u);cp_edit_touch_dispose(u);cp_ui_boxes_dispose(u);cp_state_dispose(u);cp_access_dispose(u);cp_actions_dispose(u);memset(u,0,sizeof *u);}}
void cp_ui_begin(cp_ui *u,cp_canvas *c,const cp_input *in,float time,float dt){
    u->canvas=c;u->input=in?*in:(cp_input){0};u->time=time;u->dt=dt;u->depth=0;u->input_used=false;
    u->frame++;u->scope_depth=0;u->scope=0;u->disabled=false;u->failed=false;u->repaint=false;u->focus_seen=false;u->modal_seen=false;u->focus_claimed=false;u->popup_scope=0;
    u->blur_this=u->blur_next;u->blur_next=0;u->focused_prev=u->focused_this;u->focused_this=0;
    u->wake_after=INFINITY;
    u->ime_active=false;u->invalid=false;u->cursor=CP_CURSOR_ARROW;
    cp_translations_update(u);
    cp_access_begin(u);
    cp_edit_touch_begin(u);
    cp_scroll_prepare(u);
    u->last_item=0;u->first_focus=0;u->focus_next=false;
    if(u->input.tab){
        u->focus_visible=true;
        if(u->input.shift)u->focus=u->previous_focus?u->previous_focus:u->last_focus;
        else u->focus_next=true;
    }
    if(u->transparent_background)cp_fill_rect(c,(cp_rect){0,0,c->width/c->scale,c->height/c->scale},u->theme.background);else cp_clear(c,u->theme.background);
}
void cp_ui_end(cp_ui *u){
    while(u->depth)cp_layout_end(u);
    if(u->input.pressed&&!u->focus_claimed&&!u->input_used){u->focus=0;u->focus_visible=false;u->repaint=true;}
    if(u->focus&&!u->focus_seen&&!u->focus_next)u->focus=0;
    if(u->focus_next)u->focus=u->first_focus;
    if(u->input.released)u->active=0;
    u->last_focus=u->last_item;
    if(u->scope_depth){u->failed=true;u->scope_depth=0;u->scope=0;}
    if(u->modal_id&&!u->modal_seen)u->modal_id=0;
    cp_edit_touch_finish(u);
    cp_scroll_finish(u);
    cp_state_prune(u);
    cp_access_finish(u);
}
void cp_ui_clear_focus(cp_ui *u){
    if(!u||(u->modal_id&&u->popup_scope!=u->modal_id))return;
    if(u->focus||u->focus_next){u->focus=0;u->focus_next=false;u->focus_visible=false;u->ime_active=false;u->repaint=true;}
}
bool cp_layout_begin(cp_ui *u,cp_rect r,bool horizontal,float gap,bool clip){
    if(u->depth>=32||!isfinite(gap)||!isfinite(r.x)||!isfinite(r.y)||!isfinite(r.w)||!isfinite(r.h)||r.w<0||r.h<0)return false;
    cp_layout *l=&u->layouts[u->depth++];
    *l=(cp_layout){r,0,gap,horizontal,u->canvas->clip};
    if(clip)cp_clip_push(u->canvas,r);return true;
}
void cp_layout_end(cp_ui *u){if(u->depth){cp_layout *l=&u->layouts[--u->depth];cp_clip_pop(u->canvas,l->previous_clip);}}
cp_rect cp_next(cp_ui *u,float extent){
    if(!u->depth||!isfinite(extent)||extent<0)return (cp_rect){0};
    cp_layout *l=&u->layouts[u->depth-1];cp_rect r=l->bounds;
    if(l->horizontal){r.x+=l->cursor;r.w=extent;}else{r.y+=l->cursor;r.h=extent;}
    l->cursor+=extent+l->gap;return r;
}
void cp_label(cp_ui *u,cp_rect r,const char *s,uint32_t color){
    cp_access_label(u,r,s);
    if(u->text_backend&&s)u->text_backend(u->text_user,u->canvas,r,s,u->theme.font_size,color,true);
}
bool cp_set_font(cp_ui *u,const char *family,int weight,bool italic){
    if(!u||weight<1||weight>1000)return false;if(!family||!*family)family="Segoe UI";size_t n=strlen(family);
    if(n>=sizeof u->font.family||!cp_utf8_valid(family,n))return false;cp_font_desc font={0};memcpy(font.family,family,n+1);font.weight=weight;font.italic=italic;
    if(u->font_backend&&!u->font_backend(u->text_user,&font))return false;u->font=font;return true;
}
void cp_set_cursor(cp_ui *u,cp_cursor cursor){if(u&&cursor>=CP_CURSOR_ARROW&&cursor<=CP_CURSOR_GRABBING)u->cursor=cursor;}
static bool register_item(cp_ui *u,uint64_t id){
    if(!id)return false;
    if(!u->first_focus)u->first_focus=id;
    if(u->focus_next&&(!u->focus||u->last_item==u->focus)){u->focus=id;u->focus_next=false;}
    if(u->focus==id){u->previous_focus=u->last_item;u->focus_seen=true;}
    u->last_item=id;return true;
}
static bool hover(cp_ui *u,cp_rect r){
    if(u->disabled||(u->modal_id&&u->popup_scope!=u->modal_id))return false;
    cp_irect clip=u->canvas->clip;float s=u->canvas->scale;
    return contains(r,u->input.mouse_x,u->input.mouse_y)&&u->input.mouse_x*s>=clip.x0&&u->input.mouse_x*s<clip.x1&&u->input.mouse_y*s>=clip.y0&&u->input.mouse_y*s<clip.y1;
}
static bool interact(cp_ui *u,uint64_t id,cp_rect r,bool tabstop){
    if(u->disabled||(u->modal_id&&u->popup_scope!=u->modal_id))return false;
    if(!id)return false;if(tabstop){if(!register_item(u,id))return false;}else if(u->focus==id)u->focus_seen=true;
    bool hot=hover(u,r);
    if(u->input.access_focus==id){u->focus=id;u->focus_seen=true;u->focus_visible=true;u->focus_claimed=true;}
    if(u->input.access_invoke==id)u->focus_claimed=true;
    if(hot&&u->input.pressed&&!u->input_used){u->active=id;u->focus=id;u->focus_seen=true;u->focus_visible=false;u->focus_claimed=true;u->input_used=true;}
    bool clicked=(u->active==id&&u->input.released&&hot&&!u->input.cancel)||(u->focus==id&&u->input.activate)||u->input.access_invoke==id;
    bool nav=(u->focus==id&&(u->input.left||u->input.right||u->input.up||u->input.down_key||u->input.home||u->input.end||u->input.activate));
    if(nav)u->focus_visible=true;
    if(clicked||nav)u->repaint=true;
    return clicked;
}
static cp_response respond(cp_ui *u,uint64_t key,cp_rect r,bool tabstop){
    uint64_t id=cp_ui_id(u,key);bool clicked=interact(u,id,r,tabstop),hot=hover(u,r);
    bool eligible=!u->disabled&&(!u->modal_id||u->popup_scope==u->modal_id);
    bool focused=eligible&&u->focus==id;
    if(focused){if(u->focused_this&&u->focused_this!=id)u->blur_next=u->focused_this;u->focused_this=id;}
    bool lost_focus=!focused&&(u->focused_prev==id||u->blur_this==id);
    bool released=eligible&&u->active==id&&u->input.released&&!u->input.cancel;
    cp_access_put_resolved(u,(cp_access_node){id,u->popup_scope,CP_ACCESS_CUSTOM,r,"","",0,0,0,u->disabled?CP_ACCESS_DISABLED:0});
    return (cp_response){id,r,hot&&!u->input.touch,eligible&&((u->active==id&&u->input.down)||(hot&&u->input.touch_visual_pressed)),clicked,focused,lost_focus,released};
}
cp_response cp_respond(cp_ui *u,uint64_t key,cp_rect r){return respond(u,key,r,true);}
cp_response cp_respond_ex(cp_ui *u,uint64_t key,cp_rect r,bool tab_stop){return respond(u,key,r,tab_stop);}
cp_response cp_respond_menu(cp_ui *u,uint64_t key,cp_rect r){return respond(u,key,r,false);}
bool cp_hit(cp_ui *u,cp_rect r){return hover(u,r);}
void cp_control_box(cp_ui *u,cp_response response,cp_rect r){box(u,response.id,r);}
static void box(cp_ui *u,uint64_t id,cp_rect r){
    float hov=cp_control_fade(u,cp_id_u64(id,UINT64_C(0x626f78686f76)),hover(u,r));
    bool foc=u->focus==id&&(!u->modal_id||u->popup_scope==u->modal_id);
    float ring=cp_control_fade(u,cp_id_u64(id,UINT64_C(0x626f7872696e67)),foc);
    cp_field_frame(u,u->canvas,r,hov,foc?1.0f:0.0f,ring,u->invalid);
}
bool cp_button(cp_ui *u,uint64_t id,cp_rect r,const char *label){return cp_button_ex(u,id,r,label,(cp_button_options){0});}
bool cp_checkbox(cp_ui *u,uint64_t id,cp_rect r,const char *label,bool *value){return cp_checkbox_ex(u,id,r,label,value,(cp_checkbox_options){0});}
bool cp_slider(cp_ui *u,uint64_t id,cp_rect r,float *value,float min,float max){if(!value)return false;double next=*value;bool changed=cp_slider_ex(u,id,r,&next,min,max,(cp_slider_options){0});if(changed){float rounded=(float)next;changed=rounded!=*value&&!(isnan(rounded)&&isnan(*value));if(changed)*value=rounded;}return changed;}
bool cp_text_input(cp_ui *u,uint64_t id,cp_rect r,char *s,size_t cap){
    return cp_text_input_ex(u,id,r,s,cap,(cp_edit_options){0});
}
void cp_progress(cp_ui *u,cp_rect r,float p){cp_progress_ex(u,cp_id_bytes(UINT64_C(0x70726f6772657373),&r,sizeof r),r,p,"Progress");}
float cp_animate(float current,float target,float rate,float dt){
    if(!isfinite(current)||!isfinite(target)||!isfinite(rate)||!isfinite(dt)||rate<=0||dt<=0)return current;
    return target+(current-target)*expf(-rate*dt);
}
