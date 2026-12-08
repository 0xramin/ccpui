#include "c_port_widgets.h"
#include "c_port_draw.h"
#include "c_port_access.h"
#include "control_visual.h"
#include "menu_internal.h"
#include <math.h>
#include <string.h>

typedef struct {size_t top,depth,selected[16];float scroll[16];uint64_t modal;bool was_open,pending;cp_menu_layout layout[16];} menu_state;
static void menu_drop(void *data,void *user){(void)user;menu_state *s=data;for(size_t i=0;i<16;i++)cp_menu_layout_dispose(s->layout+i);}
static uint64_t sub(uint64_t a,uint64_t b){uint64_t id=cp_id_u64(a,b);return id?id:1;}
static bool inside(cp_rect r,float x,float y){return x>=r.x&&y>=r.y&&x<r.x+r.w&&y<r.y+r.h;}
static size_t first(cp_ui *u,const cp_menu_node *nodes,size_t n){for(size_t i=0;i<n;i++)if(cp_menu_enabled(u,nodes[i].enabled,nodes[i].action)&&!nodes[i].separator)return i;return SIZE_MAX;}
static size_t next(cp_ui *u,const cp_menu_node *nodes,size_t n,size_t from,int delta){
    if(!n)return SIZE_MAX;if(from>=n)from=delta<0?0:n-1;
    for(size_t j=0;j<n;j++){from=delta<0?(from?from-1:n-1):(from+1)%n;if(cp_menu_enabled(u,nodes[from].enabled,nodes[from].action)&&!nodes[from].separator)return from;}return SIZE_MAX;
}
static uint64_t row_key(uint64_t id,size_t level,const menu_state *s,size_t row){for(size_t i=0;i<level;i++)id=sub(id,s->selected[i]+1);return sub(id,row+1);}
static float label_width(cp_ui *u,const char *label){return u->text_backend?u->text_backend(u->text_user,u->canvas,(cp_rect){0},label?label:"",u->theme.font_size,u->theme.text,false):label?(float)strlen(label)*8:0;}
static uint32_t queue_key(cp_key_event event){uint32_t key=event.key;if((event.mods&CP_MOD_CMD)||((event.mods&CP_MOD_CTRL)&&(key==CP_KEY_LEFT||key==CP_KEY_RIGHT||key==CP_KEY_SPACE)))return 0;switch(key){case CP_KEY_UP:case CP_KEY_DOWN:case CP_KEY_HOME:case CP_KEY_END:case CP_KEY_LEFT:case CP_KEY_RIGHT:case CP_KEY_ENTER:case CP_KEY_SPACE:case CP_KEY_ESCAPE:return key;default:return 0;}}
static const cp_menu_node *list_at(const cp_menu_node *menus,menu_state *s,size_t level,size_t *count){const cp_menu_node *nodes=menus[s->top].children;size_t n=menus[s->top].count;for(size_t i=0;i<level;i++){size_t row=s->selected[i];if(!nodes||row>=n)return NULL;const cp_menu_node *item=nodes+row;nodes=item->children;n=item->count;}*count=n;return nodes;}
static size_t top_next(cp_ui *u,const cp_menu_node *menus,size_t count,size_t from,int delta){for(size_t tries=0;tries<count;tries++){from=next(u,menus,count,from,delta);if(from==SIZE_MAX)return SIZE_MAX;if(menus[from].children&&menus[from].count)return from;}return SIZE_MAX;}
static void queue_focus(cp_ui *u,uint64_t id,const cp_menu_node *menus,menu_state *s){if(!s->depth)return;size_t level=s->depth-1,n=0;const cp_menu_node *nodes=list_at(menus,s,level,&n);if(!nodes)return;size_t row=s->selected[level];if(row>=n||!cp_menu_enabled(u,nodes[row].enabled,nodes[row].action)||nodes[row].separator)row=s->selected[level]=first(u,nodes,n);if(row!=SIZE_MAX){u->focus=cp_ui_id(u,row_key(id,level,s,row));u->focus_seen=true;u->focus_next=false;}}
/* Fold adjacent Up/Down into the same signed step as Context::move_in_menu;
 * structural commands delimit batches so Right/Left and Home/End retain order. */
static uint64_t queued_navigation(cp_ui *u,uint64_t id,uint64_t popup_id,const cp_menu_node *menus,size_t count,menu_state *s,const cp_input *input,bool *changed,uint64_t *restore){
    uint32_t keys[32];size_t used=0,header=SIZE_MAX;uint64_t chosen=0;for(size_t i=0;i<input->key_count&&i<32;i++){uint32_t key=queue_key(input->keys[i]);if(key)keys[used++]=key;}
    for(size_t i=0;i<count;i++)if(u->focus==cp_ui_id(u,sub(id,i+1))){header=i;break;}
    if(!used||!cp_key_begin(u,sub(popup_id,0x73636f7065)))return 0;
    for(size_t k=0;k<used;k++){
        uint32_t key=keys[k];int step=0;if(key==CP_KEY_UP||key==CP_KEY_DOWN){do{step+=keys[k]==CP_KEY_UP?-1:1;if(k+1>=used||(keys[k+1]!=CP_KEY_UP&&keys[k+1]!=CP_KEY_DOWN))break;k++;}while(true);if(!step)continue;}
        if(!s->depth){if(header<count&&(key==CP_KEY_DOWN||key==CP_KEY_ENTER||key==CP_KEY_SPACE)&&cp_menu_enabled(u,menus[header].enabled,menus[header].action)&&menus[header].children&&menus[header].count){s->top=header;s->depth=1;s->selected[0]=first(u,menus[header].children,menus[header].count);s->scroll[0]=0;s->pending=true;*changed=true;header=SIZE_MAX;queue_focus(u,id,menus,s);}continue;}
        size_t level=s->depth-1,n=0;const cp_menu_node *nodes=list_at(menus,s,level,&n);if(!nodes||!n){s->depth=0;continue;}size_t selected=s->selected[level];if(selected>=n||!cp_menu_enabled(u,nodes[selected].enabled,nodes[selected].action)||nodes[selected].separator)selected=first(u,nodes,n);
        if(step){if(selected==SIZE_MAX||u->focus!=cp_ui_id(u,row_key(id,level,s,selected))){selected=step<0?next(u,nodes,n,0,-1):first(u,nodes,n);}else while(step){selected=next(u,nodes,n,selected,step<0?-1:1);step+=step<0?1:-1;}}
        else if(key==CP_KEY_HOME)selected=first(u,nodes,n);else if(key==CP_KEY_END)selected=next(u,nodes,n,0,-1);
        else if(key==CP_KEY_ESCAPE){if(s->depth>1)s->depth--;else{s->depth=0;header=s->top;*restore=sub(id,s->top+1);}s->pending=true;*changed=true;queue_focus(u,id,menus,s);continue;}
        else if(key==CP_KEY_LEFT){if(s->depth>1)s->depth--;else{size_t top=top_next(u,menus,count,s->top,-1);if(top!=SIZE_MAX){s->top=top;s->selected[0]=first(u,menus[top].children,menus[top].count);s->scroll[0]=0;}}s->pending=true;*changed=true;queue_focus(u,id,menus,s);continue;}
        else if(key==CP_KEY_RIGHT||key==CP_KEY_ENTER||key==CP_KEY_SPACE){
            if(selected<n){const cp_menu_node *item=nodes+selected;bool branch=item->children&&item->count;if(branch&&s->depth<16){s->selected[level]=selected;s->selected[s->depth]=first(u,item->children,item->count);s->scroll[s->depth]=0;s->depth++;}
                else if(key!=CP_KEY_RIGHT){chosen=item->key;if(item->action)cp_action_trigger(u,item->action);if(!item->toggle&&!item->keep_open)s->depth=0;}
                else if(s->depth==1){size_t top=top_next(u,menus,count,s->top,1);if(top!=SIZE_MAX){s->top=top;s->selected[0]=first(u,menus[top].children,menus[top].count);s->scroll[0]=0;}}
            }s->pending=true;*changed=true;queue_focus(u,id,menus,s);continue;
        }else continue;
        s->selected[level]=selected;if(selected!=SIZE_MAX){u->focus=cp_ui_id(u,row_key(id,level,s,selected));u->focus_seen=true;u->focus_next=false;}s->pending=true;*changed=true;
    }
    cp_key_end(u);if(*restore)*restore=cp_ui_id(u,*restore);if(*changed)u->repaint=true;return chosen;
}
uint64_t cp_menu_bar(cp_ui *u,uint64_t id,cp_rect rect,const cp_menu_node *menus,size_t count){
    if(!u||!u->canvas||!menus||!count||count>1000000||!isfinite(rect.w)||!isfinite(rect.h)||rect.w<=0||rect.h<=0)return 0;
    menu_state *s=cp_local(u,sub(id,0x6d656e75626172),sizeof *s,NULL,menu_drop,NULL);if(!s)return 0;
    cp_input input=u->input;bool queued=input.key_count>0;if(queued){u->input.up=u->input.down_key=u->input.home=u->input.end=u->input.left=u->input.right=u->input.escape=u->input.activate=false;}
    uint64_t bar_id=cp_ui_id(u,id),popup_id=sub(id,0x706f707570),modal=cp_ui_id(u,popup_id),old_modal=u->modal_id;
    cp_access_put_resolved(u,(cp_access_node){.id=bar_id,.parent=u->popup_scope,.role=CP_ACCESS_MENUBAR,.rect=rect,.name="",.value=""});
    bool own=old_modal==modal;if(own)u->modal_id=0;
    if(s->top>=count||!cp_menu_enabled(u,menus[s->top].enabled,menus[s->top].action)||!menus[s->top].children||!menus[s->top].count)s->depth=0;
    bool switched=false;uint64_t queue_choice=0,queue_restore=0;if(queued&&!u->disabled&&(!old_modal||own))queue_choice=queued_navigation(u,id,popup_id,menus,count,s,&input,&switched,&queue_restore);
    cp_rect anchor={0};float x=rect.x+4;
    cp_fill_rect(u->canvas,rect,u->theme.background);
    for(size_t i=0;i<count;i++){
        cp_rect header={x,rect.y+2,label_width(u,menus[i].label)+24,fmaxf(rect.h-4,1)};x+=header.w+2;if(header.x>=rect.x+rect.w)break;
        bool previous=cp_ui_set_enabled(u,!u->disabled&&cp_menu_enabled(u,menus[i].enabled,menus[i].action));cp_response response=cp_respond(u,sub(id,i+1),header);cp_ui_set_enabled(u,previous);
        bool toggle=response.clicked||(response.focused&&u->input.down_key)||(u->input.access_expand==response.id&&u->input.access_expanded);
        bool entered=s->depth&&response.hovered&&!u->input.down&&s->top!=i;
        if(cp_menu_enabled(u,menus[i].enabled,menus[i].action)&&menus[i].children&&menus[i].count&&(toggle||entered)){
            if(toggle&&s->depth&&s->top==i&&!u->input.down_key)s->depth=0;
            else{s->top=i;s->depth=1;s->selected[0]=first(u,menus[i].children,menus[i].count);s->scroll[0]=0;switched=true;s->pending=true;}u->repaint=true;
        }
        bool open=s->depth&&s->top==i;
        cp_access_put_resolved(u,(cp_access_node){response.id,bar_id,CP_ACCESS_MENUITEM,header,menus[i].label,"",0,0,0,(cp_menu_enabled(u,menus[i].enabled,menus[i].action)?0:CP_ACCESS_DISABLED)|(open?CP_ACCESS_EXPANDED:CP_ACCESS_COLLAPSED)});
        if(response.hovered||open)cp_rounded(u->canvas,header,4,u->theme.hover);
        cp_label(u,(cp_rect){header.x+12,header.y,header.w-24,header.h},menus[i].label,cp_menu_enabled(u,menus[i].enabled,menus[i].action)?u->theme.text:u->theme.muted);
        if(open)anchor=header;
    }
    cp_fill_rect(u->canvas,(cp_rect){rect.x,rect.y+rect.h-1,rect.w,1},u->theme.border);
    cp_rect panels[16];const cp_menu_node *lists[16];size_t counts[16];size_t depth=s->depth;
    float vw=u->canvas->width/u->canvas->scale,vh=u->canvas->height/u->canvas->scale;
    const cp_menu_node *nodes=depth?menus[s->top].children:NULL;size_t n=depth?menus[s->top].count:0;
    for(size_t level=0;level<depth;level++){
        if(!nodes||!n||n>1000000){depth=s->depth=level;break;}
        if(!cp_menu_layout_prepare(u,s->layout+level,nodes,n,true)){s->depth=depth=level;break;}
        float height=fminf(s->layout[level].height+8,fmaxf(vh-8,1)),gutter=s->layout[level].height>height-8?12.f:0.f,width=fminf(s->layout[level].width+8+gutter,fmaxf(vw-8,1));
        cp_rect panel=level?(cp_rect){panels[level-1].x+panels[level-1].w-1,panels[level-1].y+4+cp_menu_layout_top(s->layout+level-1,s->selected[level-1])-s->scroll[level-1],width,height}:(cp_rect){anchor.x,anchor.y+anchor.h+3,width,height};
        if(panel.x+panel.w>vw-4)panel.x=level?panels[level-1].x-panel.w+1:vw-panel.w-4;
        panel.x=fmaxf(4,panel.x);panel.y=fmaxf(4,fminf(panel.y,vh-panel.h-4));panels[level]=panel;lists[level]=nodes;counts[level]=n;
        if(s->selected[level]>=n||!cp_menu_enabled(u,nodes[s->selected[level]].enabled,nodes[s->selected[level]].action)||nodes[s->selected[level]].separator)s->selected[level]=first(u,nodes,n);
        if(level+1<depth){size_t selected=s->selected[level];if(selected==SIZE_MAX){depth=s->depth=level+1;break;}const cp_menu_node *item=nodes+selected;n=item->count;nodes=item->children;}
    }
    if(own)u->modal_id=modal;
    cp_input original=input;if(switched){u->input.activate=false;u->input.down_key=false;}
    bool open=depth>0;cp_input saved=u->input;
    bool over=false;for(size_t i=0;i<depth;i++)over|=inside(panels[i],saved.mouse_x,saved.mouse_y);
    if(over||inside(rect,saved.mouse_x,saved.mouse_y))u->input.pressed=false;
    if(saved.escape&&depth>1){s->depth=--depth;s->pending=true;u->input.escape=false;u->repaint=true;}
    cp_popup_token token=cp_popup_begin(u,popup_id,depth?panels[0]:(cp_rect){0,0,1,1},&open,false);u->input=saved;
    if(!open)s->depth=depth=0;
    uint64_t chosen=queue_choice;if(queue_restore&&!open){u->focus=queue_restore;u->focus_seen=true;}
    if(token.open){
        cp_access_put_resolved(u,(cp_access_node){.id=modal,.parent=bar_id,.role=CP_ACCESS_MENU,.rect=panels[0],.name="",.value=""});
        /* One modal scope owns all panels. Child panels draw outside the root's
         * clip; their actual rows keep separate stable ids and access bounds. */
        cp_clip_pop(u->canvas,token.previous_clip);
        for(size_t level=0;level<depth;level++){
            nodes=lists[level];n=counts[level];cp_rect panel=panels[level];float gutter=s->layout[level].height>panel.h-8?12.f:0.f;
            if(level){cp_shadow(u->canvas,panel,u->theme.radius_lg,16,u->theme.shadow);cp_rounded_box(u->canvas,panel,u->theme.radius_lg,1.0f,u->theme.surface,u->theme.border);}
            size_t selected=s->selected[level];bool keyboard=level+1==depth;
            if(keyboard&&(saved.up||saved.down_key||saved.home||saved.end)){
                if(saved.home)selected=first(u,nodes,n);else if(saved.end)selected=next(u,nodes,n,0,-1);else selected=next(u,nodes,n,selected,saved.up?-1:1);
                s->selected[level]=selected;u->repaint=true;
            }
            if(keyboard&&(switched||saved.up||saved.down_key||saved.home||saved.end||s->pending||(!s->was_open))&&selected!=SIZE_MAX){
                u->focus=cp_ui_id(u,row_key(id,level,s,selected));u->focus_seen=true;u->focus_next=false;s->pending=false;
                float top=cp_menu_layout_top(s->layout+level,selected),bottom=top+s->layout[level].rows[selected].height;
                if(top<s->scroll[level])s->scroll[level]=top;
                if(bottom>s->scroll[level]+panel.h-8)s->scroll[level]=bottom-panel.h+8;
            }
            cp_scroll_token scroll=cp_scroll_begin_ex(u,sub(id,level+0x7363726f6c6c),(cp_rect){panel.x+4,panel.y+4,panel.w-8,panel.h-8},s->layout[level].height,&s->scroll[level],(cp_scroll_options){.smooth_wheel=true,.overlay_bar=true});
            if(scroll.open){
                size_t start=cp_menu_layout_first(s->layout+level,scroll.offset);
                for(size_t row=start;row<n&&s->layout[level].rows[row].top<scroll.offset+panel.h-8;row++){
                    const cp_menu_node *item=nodes+row;cp_menu_metric m=s->layout[level].rows[row];cp_rect r={panel.x+4,panel.y+4+m.top-scroll.offset,panel.w-8-gutter,m.height};
                    if(item->separator){cp_separator(u,(cp_rect){r.x+8,r.y+4,r.w-16,1});continue;}
                    bool branch=item->children&&item->count,enabled=cp_menu_enabled(u,item->enabled,item->action);cp_response response=cp_menu_row_control(u,row_key(id,level,s,row),r,item->label,item->enabled,item->checked,cp_menu_node_options(item),s->layout[level].icons,branch);
                    bool hovered=response.hovered&&enabled;
                    bool enter=branch&&((response.focused&&saved.right)||(u->input.access_expand==response.id&&u->input.access_expanded)||response.clicked||(hovered&&!saved.down&&s->selected[level]!=row));
                    if(hovered&&!saved.down){s->selected[level]=row;u->focus=response.id;u->focus_seen=true;}
                    if(enter&&level+1<16){s->selected[level]=row;s->depth=level+2;s->selected[level+1]=first(u,item->children,item->count);s->scroll[level+1]=0;s->pending=true;u->repaint=true;}
                    else if(response.clicked&&!branch&&enabled){chosen=item->key;if(!item->toggle&&!item->keep_open)s->depth=0;u->repaint=true;}
                    if(branch)cp_access_flags(u,response.id,CP_ACCESS_EXPANDED|CP_ACCESS_COLLAPSED,s->depth>level+1&&s->selected[level]==row?CP_ACCESS_EXPANDED:CP_ACCESS_COLLAPSED);
                }cp_scroll_end(u,scroll);
            }
        }
        if(saved.left&&depth>1){s->depth=depth-1;s->pending=true;u->repaint=true;}
        else if((saved.left||saved.right)&&s->depth==1){
            size_t selected=s->selected[0];bool child=selected<counts[0]&&lists[0][selected].children&&lists[0][selected].count;
            if(saved.left||!child){size_t top=next(u,menus,count,s->top,saved.left?-1:1);if(top!=SIZE_MAX){s->top=top;s->selected[0]=first(u,menus[top].children,menus[top].count);s->scroll[0]=0;s->pending=true;u->repaint=true;}}
        }
        cp_popup_end(u,token);
    }else if(old_modal&&!own)u->modal_id=old_modal;
    s->modal=modal;s->was_open=s->depth>0;u->input=original;return chosen;
}
