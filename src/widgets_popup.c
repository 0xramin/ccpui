#include "c_port_widgets.h"
#include "c_port_draw.h"
#include "c_port_edit.h"
#include "c_port_access.h"
#include "c_port_style.h"
#include "control_visual.h"
#include "menu_internal.h"
#include "grapheme.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <ctype.h>
#include <stdlib.h>
static uint64_t sub(uint64_t id,uint64_t slot){uint64_t result=cp_id_u64(id,slot);return result?result:1;}
static bool close_button(cp_ui *u,uint64_t id,cp_rect rect){size_t from=cp_access_build_count(u);bool clicked=cp_button(u,id,rect,"x");cp_access_annotate_field(u,from,u->locale.close,NULL,0);return clicked;}
static bool inside(cp_rect r,float x,float y){return x>=r.x&&y>=r.y&&x<r.x+r.w&&y<r.y+r.h;}
typedef struct {uint64_t restore_focus;bool was_open;} popup_state;
cp_popup_token cp_popup_begin(cp_ui *u,uint64_t id,cp_rect r,bool *open,bool modal){
    cp_popup_token token={u->canvas->clip,u->popup_scope,false};
    if(!open)return token;
    popup_state *state=cp_local(u,sub(id,0x706f707570),sizeof *state,NULL,NULL,NULL);if(!state)return token;
    uint64_t resolved=cp_ui_id(u,id);
    if(*open&&state->was_open&&(u->input.escape||(!modal&&u->input.pressed&&!inside(r,u->input.mouse_x,u->input.mouse_y)))){*open=false;u->input_used=true;}
    if(!*open){
        if(state->was_open&&u->modal_id==resolved){u->modal_id=0;u->focus=state->restore_focus;u->focus_seen=true;}state->was_open=false;return token;
    }
    if(!isfinite(r.x)||!isfinite(r.y)||!isfinite(r.w)||!isfinite(r.h)||r.w<=0||r.h<=0)return token;
    if(!state->was_open){state->restore_focus=u->focus;u->focus=0;u->focus_next=true;u->first_focus=0;u->last_item=0;state->was_open=true;}
    if(!cp_key_begin(u,sub(id,0x73636f7065)))return token;
    cp_access_put_resolved(u,(cp_access_node){resolved,u->popup_scope,modal?CP_ACCESS_DIALOG:CP_ACCESS_GROUP,r,modal?"Dialog":"Popup","",0,0,0,0});
    u->modal_id=resolved;u->modal_seen=true;u->popup_scope=resolved;
    if(modal)cp_fill_rect(u->canvas,(cp_rect){0,0,u->canvas->width/u->canvas->scale,u->canvas->height/u->canvas->scale},u->theme.scrim);
    cp_shadow(u->canvas,r,u->theme.radius,10,u->theme.shadow);cp_rounded(u->canvas,r,u->theme.radius,u->theme.border);
    cp_rounded(u->canvas,(cp_rect){r.x+1,r.y+1,r.w-2,r.h-2},u->theme.radius-1,u->theme.surface);
    cp_clip_push(u->canvas,r);token.open=true;return token;
}
void cp_popup_end(cp_ui *u,cp_popup_token token){if(token.open){cp_key_end(u);u->popup_scope=token.previous_scope;cp_clip_pop(u->canvas,token.previous_clip);}}
static cp_rect anchored(cp_ui *u,cp_rect anchor,float width,float height){
    float vw=u->canvas->width/u->canvas->scale,vh=u->canvas->height/u->canvas->scale;
    if(width>vw-8)width=fmaxf(vw-8,1);if(height>vh-8)height=fmaxf(vh-8,1);
    float x=fmaxf(4,fminf(anchor.x,vw-width-4)),y=anchor.y+anchor.h+4;
    if(y+height>vh-4&&anchor.y-height-4>=4)y=anchor.y-height-4;
    y=fmaxf(4,fminf(y,vh-height-4));return (cp_rect){x,y,width,height};
}
typedef struct {float offset;} list_state;
typedef struct {const char *const *items;size_t *selected;bool *open;bool changed;uint64_t id;} select_data;
static void select_row(cp_ui *u,size_t index,cp_rect r,void *user){
    select_data *d=user;
    if(cp_sidebar_item(u,sub(d->id,index+1),r,d->items[index],*d->selected==index)){d->changed=*d->selected!=index;*d->selected=index;*d->open=false;}
}
bool cp_select(cp_ui *u,uint64_t id,cp_rect r,const char *const *items,size_t count,size_t *selected,bool *open){
    if(!items||!count||!selected||!open||count>1000000)return false;
    const char *label=*selected<count?items[*selected]:"Select";
    if(cp_button(u,id,r,label))*open=!*open;
    list_state *s=cp_local(u,sub(id,0x73656c656374),sizeof *s,NULL,NULL,NULL);if(!s)return false;
    cp_rect popup=anchored(u,r,r.w,fminf((float)count*30+8,248));cp_popup_token token=cp_popup_begin(u,sub(id,1),popup,open,false);bool changed=false;
    if(token.open){select_data data={items,selected,open,false,id};cp_virtual_list(u,sub(id,2),(cp_rect){popup.x+4,popup.y+4,popup.w-8,popup.h-8},count,30,&s->offset,select_row,&data);changed=data.changed;cp_popup_end(u,token);}
    return changed;
}
static bool match(const char *text,const char *query){
    return cp_utf8_contains_folded(text,query);
}
typedef struct {size_t *indices;size_t capacity;float offset;char old_query[256];} combo_state;
static void combo_drop(void *data,void *user){(void)user;combo_state *s=data;free(s->indices);}
typedef struct {select_data select;const size_t *indices;} combo_data;
static void combo_row(cp_ui *u,size_t index,cp_rect r,void *user){combo_data *d=user;select_row(u,d->indices[index],r,&d->select);}
bool cp_combobox(cp_ui *u,uint64_t id,cp_rect r,const char *const *items,size_t count,size_t *selected,bool *open,char *query,size_t capacity){
    if(!items||!selected||!open||!query||!capacity||count>1000000||count>SIZE_MAX/sizeof(size_t))return false;
    if(cp_button(u,id,r,*selected<count?items[*selected]:u->locale.search))*open=!*open;
    combo_state *s=cp_local(u,sub(id,0x636f6d626f),sizeof *s,NULL,combo_drop,NULL);if(!s)return false;
    if(s->capacity<count){size_t *p=realloc(s->indices,count*sizeof *p);if(!p){u->failed=true;return false;}s->indices=p;s->capacity=count;}
    cp_rect popup=anchored(u,r,r.w,280);cp_popup_token token=cp_popup_begin(u,sub(id,1),popup,open,false);bool changed=false;
    if(token.open){
        if(cp_text_input(u,sub(id,2),(cp_rect){popup.x+6,popup.y+6,popup.w-12,34},query,capacity))s->offset=0;
        size_t visible=0;for(size_t i=0;i<count;i++)if(match(items[i],query))s->indices[visible++]=i;
        combo_data data={{items,selected,open,false,id},s->indices};
        cp_virtual_list(u,sub(id,3),(cp_rect){popup.x+4,popup.y+44,popup.w-8,popup.h-48},visible,30,&s->offset,combo_row,&data);changed=data.select.changed;
        if(!visible)cp_label(u,(cp_rect){popup.x+10,popup.y+48,popup.w-20,28},u->locale.no_results,u->theme.muted);
        cp_popup_end(u,token);
    }return changed;
}
typedef struct {cp_date visible;bool initialized;} date_state;
bool cp_date_picker(cp_ui *u,uint64_t id,cp_rect r,cp_date *value,bool *open){
    if(!value||!open)return false;char label[11];cp_date_format(*value,label);if(cp_button(u,id,r,label))*open=!*open;
    date_state *s=cp_local(u,sub(id,0x64617465),sizeof *s,NULL,NULL,NULL);if(!s)return false;
    if(!s->initialized){s->visible=(cp_date){value->year,value->month,1};s->initialized=true;}
    cp_rect popup=anchored(u,r,280,280);cp_popup_token token=cp_popup_begin(u,sub(id,1),popup,open,false);bool changed=false;
    if(token.open){changed=cp_calendar(u,sub(id,2),(cp_rect){popup.x+8,popup.y+8,popup.w-16,popup.h-16},&s->visible,value);if(changed)*open=false;cp_popup_end(u,token);}return changed;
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
    if(p->branch){right-=18;cp_icon_draw(c,cp_icon_find("ChevronRight"),(cp_rect){right,r.y+(r.h-18)*.5f,18,18},t.muted);right-=8;}
    if(p->checked||p->options.toggle){right-=10;if(p->checked){float y=r.y+(r.h-8)*.5f;cp_line(c,(cp_point){right+1,y+4},(cp_point){right+4,y+7},1.5f,t.accent);cp_line(c,(cp_point){right+4,y+7},(cp_point){right+9,y+1},1.5f,t.accent);}right-=8;}
    if(p->shortcut[0]){float width=menu_measure(u,p->shortcut,small);right-=width;cp_control_text(u,c,(cp_rect){right,r.y,width,r.h},p->shortcut,small,t.muted);right-=24;}
    if(p->icons){float size=t.font_size+2;cp_icon_draw(c,cp_icon_find(p->options.icon),(cp_rect){left,r.y+(r.h-size)*.5f,size,size},color);left+=size+8;}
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
    cp_scroll_token scroll=cp_scroll_begin(u,sub(id,1),(cp_rect){r.x+4,r.y+4,r.w-8,r.h-8},s->layout.height,&s->offset);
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
typedef struct {float since;bool hovering;} tooltip_state;
void cp_tooltip(cp_ui *u,uint64_t id,cp_rect anchor,const char *label,float delay){
    tooltip_state *s=cp_local(u,sub(id,0x746f6f6c746970),sizeof *s,NULL,NULL,NULL);if(!s)return;
    if(u->input.touch||!cp_hit(u,anchor)){s->hovering=false;return;}
    if(!s->hovering){s->hovering=true;s->since=u->time;}
    if(u->time-s->since<fmaxf(delay,0)){u->wake_after=fminf(u->wake_after,fmaxf(delay-(u->time-s->since),0.001f));return;}
    float width=180;if(u->text_backend)width=u->text_backend(u->text_user,u->canvas,anchor,label,u->theme.font_size,u->theme.text,false)+24;
    cp_rect r=anchored(u,anchor,width,34);cp_access_put(u,sub(id,0x746970),CP_ACCESS_TOOLTIP,r,label,"",0,0,0,CP_ACCESS_READONLY);cp_shadow(u->canvas,r,6,6,u->theme.shadow);cp_rounded(u->canvas,r,6,u->theme.tooltip);cp_label(u,(cp_rect){r.x+12,r.y,r.w-24,r.h},label,u->theme.tooltip_foreground);
}
bool cp_resizable(cp_ui *u,uint64_t id,cp_rect r,bool horizontal,float *fraction,float min,float max,cp_rect *first,cp_rect *second){
    if(!fraction||!first||!second||!isfinite(*fraction)||!isfinite(min)||!isfinite(max)||min<0||max>1||min>max)return false;
    float length=horizontal?r.w:r.h;if(!isfinite(length)||length<=8)return false;float old=*fraction;*fraction=fminf(max,fmaxf(min,*fraction));
    float at=(length-8)*(*fraction);cp_rect handle=horizontal?(cp_rect){r.x+at,r.y,8,r.h}:(cp_rect){r.x,r.y+at,r.w,8};cp_response response=cp_respond(u,id,handle);cp_access_flags(u,response.id,CP_ACCESS_DRAGGABLE,CP_ACCESS_DRAGGABLE);if(response.hovered||response.pressed)u->cursor=horizontal?CP_CURSOR_RESIZE_H:CP_CURSOR_RESIZE_V;
    if(!u->disabled&&u->active==response.id&&(u->input.down||u->input.released)){float mouse=horizontal?u->input.mouse_x-r.x:u->input.mouse_y-r.y;*fraction=fminf(max,fmaxf(min,(mouse-4)/(length-8)));}
    if(response.focused)*fraction=fminf(max,fmaxf(min,*fraction+0.01f*((u->input.right||u->input.down_key?1:0)-(u->input.left||u->input.up?1:0))));
    at=(length-8)*(*fraction);*first=horizontal?(cp_rect){r.x,r.y,at,r.h}:(cp_rect){r.x,r.y,r.w,at};*second=horizontal?(cp_rect){r.x+at+8,r.y,length-at-8,r.h}:(cp_rect){r.x,r.y+at+8,r.w,length-at-8};
    cp_fill_rect(u->canvas,horizontal?(cp_rect){r.x+at+3,r.y,2,r.h}:(cp_rect){r.x,r.y+at+3,r.w,2},response.hovered||response.pressed?u->theme.accent:u->theme.border);return old!=*fraction;
}
bool cp_toast_push(cp_toasts *t,const char *message,cp_tone tone,double now,double seconds){
    if(!t||!message||!isfinite(now)||!isfinite(seconds)||!isfinite(now+seconds)||seconds<=0)return false;
    size_t bytes=strlen(message)+1;char *copy=malloc(bytes);if(!copy)return false;memcpy(copy,message,bytes);
    if(t->count==16){free((void *)t->items[0].message);memmove(t->items,t->items+1,15*sizeof *t->items);t->count=15;}
    t->items[t->count++]=(cp_toast){copy,tone,now+seconds};return true;
}
void cp_toast_draw(cp_ui *u,cp_toasts *t,cp_rect viewport){
    if(!t)return;size_t keep=0;for(size_t i=0;i<t->count;i++)if(t->items[i].expires>u->time)t->items[keep++]=t->items[i];else free((void *)t->items[i].message);t->count=keep;
    float width=fminf(340,viewport.w-24),y=viewport.y+viewport.h-62;
    for(size_t i=t->count;i-->0;){cp_rect r={viewport.x+viewport.w-width-12,y,width,48};cp_shadow(u->canvas,r,6,8,u->theme.shadow);cp_rounded(u->canvas,r,6,u->theme.surface);uint64_t key=cp_id_bytes(UINT64_C(0x746f617374),t->items[i].message,strlen(t->items[i].message));key=cp_id_bytes(key,&t->items[i].expires,sizeof t->items[i].expires);key=cp_id_bytes(key,&t->items[i].message,sizeof t->items[i].message);cp_access_put(u,key?key:1,CP_ACCESS_ALERT,r,t->items[i].message,"",0,0,0,CP_ACCESS_READONLY);cp_access_set_details(u,cp_ui_id(u,key?key:1),(cp_access_details){.live=CP_ACCESS_LIVE_POLITE});cp_badge(u,r,t->items[i].message,t->items[i].tone);y-=56;}
    for(size_t i=0;i<t->count;i++)u->wake_after=fminf(u->wake_after,fmaxf((float)(t->items[i].expires-u->time),0.001f));
}
void cp_toasts_dispose(cp_toasts *t){if(t){for(size_t i=0;i<t->count;i++)free((void *)t->items[i].message);memset(t,0,sizeof *t);}}
bool cp_field(cp_ui *u,uint64_t id,cp_rect r,const char *label,char *value,size_t capacity,cp_validator validate,void *user){
    cp_label(u,(cp_rect){r.x,r.y,r.w,24},label,u->theme.text);size_t start=cp_access_build_count(u);cp_rect input={r.x,r.y+28,r.w,fmaxf(28,r.h-52)};bool changed=cp_text_input(u,id,input,value,capacity);
    const char *error=validate?validate(value,user):NULL;cp_access_annotate_field(u,start,label,error,error?CP_ACCESS_INVALID:0);
    if(error){cp_stroke outline[8];cp_stroke_rounded((cp_rect){input.x+.5f,input.y+.5f,input.w-1,input.h-1},u->theme.radius,outline);cp_stroke_draw(u->canvas,outline,8,1,cp_tone_color(u,CP_DANGER));cp_label(u,(cp_rect){r.x,r.y+r.h-22,r.w,22},error,cp_tone_color(u,CP_DANGER));}return changed;
}

static cp_panel_token panel_begin(cp_ui *u,uint64_t id,cp_rect r,const char *title,bool *open,bool grip){
    cp_panel_token token={0};token.panel=r;token.body=(cp_rect){r.x+16,r.y+(grip?72:52),fmaxf(r.w-32,0),fmaxf(r.h-(grip?88:68),0)};
    if(!open)return token;
    popup_state *state=cp_local(u,sub(id,0x706f707570),sizeof *state,NULL,NULL,NULL);
    if(!state)return token;
    if(*open&&state->was_open&&u->input.pressed&&!inside(r,u->input.mouse_x,u->input.mouse_y)){*open=false;u->input_used=true;u->repaint=true;}
    uint64_t resolved=cp_ui_id(u,id),parent=u->popup_scope;
    token.popup=cp_popup_begin(u,id,r,open,true);if(!token.popup.open)return token;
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
    return panel_begin(u,id,r,title,open,false);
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
    }else if(s->offset>0){s->offset=s->offset<0.5f?0:s->offset*0.75f;u->repaint=true;}
    cp_rect r={(w-width)*0.5f,h-height+s->offset,width,height};cp_panel_token token=panel_begin(u,id,r,title,open,true);
    if(token.popup.open){cp_response grip=cp_respond(u,sub(id,0x68616e646c65),(cp_rect){r.x,r.y,r.w,20});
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
    uint32_t accent=u->theme.accent;if(danger)u->theme.accent=cp_tone_color(u,CP_DANGER);
    if(cp_button(u,sub(id,2),(cp_rect){r.x+32+button,r.y+r.h-52,button,36},confirm?confirm:u->locale.ok)){*open=false;result=CP_ALERT_CONFIRMED;}
    u->theme.accent=accent;cp_popup_end(u,token);return result;
}
typedef struct {cp_date visible;bool initialized,choosing;} range_picker_state;
bool cp_date_range_picker(cp_ui *u,uint64_t id,cp_rect r,cp_date *start,cp_date *end,bool *open){
    if(!start||!end||!open)return false;char a[11],b[11],label[32];cp_date_format(*start,a);cp_date_format(*end,b);snprintf(label,sizeof label,"%s / %s",a,b);
    if(cp_button(u,id,r,label))*open=!*open;
    range_picker_state *s=cp_local(u,sub(id,0x72616e6765),sizeof *s,NULL,NULL,NULL);if(!s)return false;
    if(!s->initialized){s->visible=(cp_date){start->year,start->month,1};s->initialized=true;}
    cp_rect popup=anchored(u,r,300,300);cp_popup_token token=cp_popup_begin(u,sub(id,1),popup,open,false);bool changed=false;
    if(token.open){bool choosing=s->choosing;changed=cp_calendar_range(u,sub(id,2),(cp_rect){popup.x+8,popup.y+8,popup.w-16,popup.h-16},&s->visible,start,end,&s->choosing);if(choosing&&!s->choosing)*open=false;cp_popup_end(u,token);}
    return changed;
}
void cp_avatar_group(cp_ui *u,cp_rect r,const char *const *initials,const uint32_t *backgrounds,size_t count,size_t limit){
    if(!u||!initials||r.w<=0||r.h<=0||!isfinite(r.w)||!isfinite(r.h))return;
    float size=fminf(r.h,r.w),step=size*0.72f;if(step<=0)return;double slots=fmax(1,floor(((double)r.w-size)/step)+1);size_t fit=count;if(slots<(double)fit)fit=(size_t)slots;
    size_t shown=count;if(shown>limit)shown=limit;bool more=shown<count;
    if(shown>fit||(more&&shown==fit)){shown=fit>1?fit-1:0;more=shown<count;}
    for(size_t i=0;i<shown;i++){cp_rect circle={r.x+(float)i*step,r.y,size,size};cp_circle(u->canvas,(cp_point){circle.x+size/2,circle.y+size/2},size/2,u->theme.background);circle.x+=2;circle.y+=2;circle.w-=4;circle.h-=4;cp_avatar(u,circle,initials[i],backgrounds?backgrounds[i]:u->theme.accent);}
    if(more){char label[32];snprintf(label,sizeof label,"+%zu",count-shown);cp_avatar(u,(cp_rect){r.x+(float)shown*step,r.y,size,size},label,u->theme.surface);}
}
