#include "c_port_widgets.h"
#include "c_port_draw.h"
#include "c_port_scene.h"
#include "c_port_access.h"
#include "c_port_style.h"
#include "control_visual.h"
#include <math.h>
#include <float.h>
#include <stdlib.h>
static float clamp(float x,float a,float b){return x<a?a:x>b?b:x;}
static uint64_t sub(uint64_t id,uint64_t slot){uint64_t value=cp_id_u64(id,slot);return value?value:1;}
static void draw_tree_chevron(cp_canvas *c,cp_rect box,float angle,uint32_t color){
    float s=sinf(angle),cs=cosf(angle),cx=box.x+box.w*0.5f,cy=box.y+box.h*0.5f;
    cp_point a={cx+(-2.0f)*cs-(-4.0f)*s,cy+(-2.0f)*s+(-4.0f)*cs};
    cp_point b={cx+2.0f*cs,cy+2.0f*s};
    cp_point d={cx+(-2.0f)*cs-4.0f*s,cy+(-2.0f)*s+4.0f*cs};
    cp_line(c,a,b,1.5f,color);cp_line(c,b,d,1.5f,color);
}
void cp_virtual_list(cp_ui *u,uint64_t id,cp_rect r,size_t count,float row_height,float *offset,cp_row_callback row,void *user){
    if(!row||!offset||!isfinite(row_height)||row_height<=0)return;
    double full=(double)count*row_height;if(full>FLT_MAX)return;
    cp_access_group group=cp_access_group_begin(u,id,CP_ACCESS_LIST,r,"",0);cp_access_set_position(u,group.id,count,0,0);
    cp_scroll_token token=cp_scroll_begin_ex(u,id,r,(float)full,offset,(cp_scroll_options){.smooth_wheel=true,.overlay_bar=true});if(!token.open){cp_access_group_end(u,group);return;}
    double from=floor((double)token.offset/row_height),to=ceil(((double)token.offset+r.h)/row_height);
    size_t first=from>=(double)count?count:(size_t)from,end=to>=(double)count?count:(size_t)to;
    if(first>count)first=count;if(end>count)end=count;
    float width=r.w-((float)full>r.h?12:0);
    for(size_t i=first;i<end;i++){
        if(!cp_key_begin(u,sub(id,(uint64_t)i+1)))break;
        row(u,i,(cp_rect){r.x,r.y+(float)((double)i*row_height-token.offset),width,row_height},user);cp_key_end(u);
    }
    cp_scroll_end(u,token);cp_access_group_end(u,group);
}
typedef struct {size_t *indices;size_t capacity;} tree_memory;
static void tree_drop(void *data,void *user){(void)user;tree_memory *m=data;free(m->indices);}
bool cp_tree(cp_ui *u,uint64_t id,cp_rect r,cp_tree_item *items,size_t count,float row_height,float *offset){
    if((!items&&count)||!offset||!isfinite(row_height)||row_height<=0||count>SIZE_MAX/sizeof(size_t))return false;
    tree_memory *memory=cp_local(u,sub(id,0x747265656d656d),sizeof *memory,NULL,tree_drop,NULL);if(!memory)return false;
    if(memory->capacity<count){size_t *next=realloc(memory->indices,count*sizeof *next);if(!next){u->failed=true;return false;}memory->indices=next;memory->capacity=count;}
    size_t visible=0;unsigned hidden_depth=UINT32_MAX;
    for(size_t i=0;i<count;i++){
        cp_tree_item *node=items+i;
        if(hidden_depth!=UINT32_MAX&&node->depth>hidden_depth)continue;hidden_depth=UINT32_MAX;
        memory->indices[visible++]=i;if(node->branch&&!node->open)hidden_depth=node->depth;
    }
    cp_access_group group=cp_access_group_begin(u,id,CP_ACCESS_TREE,r,"",CP_ACCESS_SELECTION_CONTAINER|CP_ACCESS_MULTISELECT);
    cp_scroll_token token=cp_scroll_begin_ex(u,id,r,(float)((double)visible*row_height),offset,(cp_scroll_options){.smooth_wheel=true,.overlay_bar=true});if(!token.open){cp_access_group_end(u,group);return false;}
    size_t first=(size_t)floorf(token.offset/row_height),end=(size_t)ceilf((token.offset+r.h)/row_height);if(end>visible)end=visible;
    bool changed=false,moved=false;float width=r.w-((double)visible*row_height>r.h?12:0);
    for(size_t line=first;line<end;line++){
        size_t index=memory->indices[line];cp_tree_item *node=items+index;
        cp_rect rect={r.x,r.y+(float)((double)line*row_height-token.offset),width,row_height};
        uint64_t row_k=node->key?node->key:index+1;
        cp_response response=cp_respond(u,sub(id,row_k),rect);
        float indent=fminf((float)node->depth*18,fmaxf(rect.w-40,0));
        float hov=cp_control_fade(u,sub(id,UINT64_C(0x7472686f)+row_k),response.hovered&&!u->disabled);
        float sel_on=cp_animate_value(u,sub(id,UINT64_C(0x74727365)+row_k),node->selected?1.0f:0.0f,cp_motion_make(u->theme.motion));
        float held=cp_animate_value(u,sub(id,UINT64_C(0x7472666f)+row_k),response.focused?1.0f:0.0f,cp_motion_make(u->theme.motion));
        uint32_t hov_col=cp_control_alpha(u->theme.hover,hov);
        uint32_t sel_col=cp_control_alpha(u->theme.accent,0.08f+0.08f*held);
        uint32_t pill_bg=cp_control_mix(hov_col,sel_col,sel_on);
        cp_rect item_pill={rect.x,rect.y+1.0f,rect.w,fmaxf(rect.h-2.0f,1.0f)};
        if((pill_bg>>24)>0)cp_rounded(u->canvas,item_pill,u->theme.radius_sm,pill_bg);
        float ring=cp_control_fade(u,sub(id,UINT64_C(0x74727269)+row_k),response.focused&&u->focus_visible);
        if(ring>0.0f)cp_control_stroke(u->canvas,(cp_rect){item_pill.x+1.0f,item_pill.y+1.0f,fmaxf(item_pill.w-2.0f,1.0f),fmaxf(item_pill.h-2.0f,1.0f)},u->theme.radius_sm,2.0f,cp_control_alpha(u->theme.ring,ring));
        if(response.clicked){
            bool pointer_click=u->input.released&&!u->input.activate&&u->input.access_invoke!=response.id;
            bool toggle_multi=u->input.ctrl||u->input.access_toggle;
            if(node->branch&&pointer_click&&u->input.mouse_x<rect.x+indent+24){node->open=!node->open;changed=true;}
            else{if(!toggle_multi)for(size_t j=0;j<count;j++)items[j].selected=false;node->selected=toggle_multi?!node->selected:true;changed=true;}
        }
        if(response.focused){
            if(node->branch&&u->input.right&&!node->open){node->open=true;changed=true;}
            if(node->branch&&u->input.left&&node->open){node->open=false;changed=true;}
            int move=!moved?(u->input.down_key?1:0)-(u->input.up?1:0):0;
            if(move){size_t to=line;if(move>0&&to+1<visible)to++;if(move<0&&to>0)to--;
                size_t target=memory->indices[to];for(size_t j=0;j<count;j++)items[j].selected=j==target;
                u->focus=cp_ui_id(u,sub(id,items[target].key?items[target].key:target+1));u->focus_seen=true;u->repaint=true;
                if(to*row_height<*offset)*offset=(float)to*row_height;
                if((to+1)*row_height>*offset+r.h)*offset=(float)(to+1)*row_height-r.h;changed=true;moved=true;}
        }
        if(!u->disabled&&node->branch&&u->input.access_expand==response.id&&node->open!=u->input.access_expanded){node->open=u->input.access_expanded;changed=true;u->repaint=true;}
        cp_access_put(u,sub(id,row_k),CP_ACCESS_TREEITEM,rect,node->label,"",0,0,0,(node->selected?CP_ACCESS_SELECTED:0)|(node->branch?(node->open?CP_ACCESS_EXPANDED:CP_ACCESS_COLLAPSED):0));
        if(node->branch){
            float turn=cp_animate_value(u,sub(id,UINT64_C(0x74726368)+row_k),node->open?1.0f:0.0f,cp_motion_make(u->theme.motion*(5.0f/3.0f)));
            draw_tree_chevron(u->canvas,(cp_rect){rect.x+indent+4.0f,rect.y+(row_height-14.0f)*0.5f,14.0f,14.0f},turn*1.57079632679f,u->theme.muted);
        }
        float cur_x=rect.x+indent+24.0f;
        const cp_icon *ic=(node->icon&&*node->icon)?cp_icon_find(node->icon):NULL;
        if(ic){
            cp_icon_draw_snapped(u->canvas,ic,(cp_rect){cur_x,rect.y+(row_height-16.0f)*0.5f,16.0f,16.0f},u->theme.muted);
            cur_x+=22.0f;
        }
        cp_label(u,(cp_rect){cur_x,rect.y,fmaxf(rect.x+rect.w-cur_x-6.0f,1.0f),row_height},node->label,u->theme.text);
    }
    cp_scroll_end(u,token);cp_access_group_end(u,group);
    for(size_t line=first;line<end;line++){size_t index=memory->indices[line];cp_tree_item *node=items+index;uint64_t resolved=cp_ui_id(u,sub(id,node->key?node->key:index+1));cp_access_flags(u,resolved,CP_ACCESS_SELECTED,node->selected?CP_ACCESS_SELECTED:0);cp_access_set_position(u,resolved,visible,line+1,node->depth+1);}return changed;
}
typedef struct {bool dragging,lifted;size_t start_index,current_index;float grab_y,drag_y,press_x,press_y,slide_y[64];} reorder_state;
static void reorder_shift(reorder_state *s,size_t from,size_t to,float step,float motion){
    if(motion<=0.0f||from==to)return;
    if(to>from){for(size_t k=from;k<to&&k<64;k++)s->slide_y[k]+=step;}
    else{for(size_t k=to+1;k<=from&&k<64;k++)s->slide_y[k]-=step;}
}
cp_reorder_result cp_reorderable_ex(cp_ui *u,uint64_t id,cp_rect r,size_t count,float row_height,float *offset,cp_reorder_options options,cp_row_callback row,void *user){
    cp_reorder_result res={0};
    if(!u||!row||!offset||!isfinite(row_height)||row_height<=0||count>1000000)return res;
    reorder_state *s=cp_local(u,sub(id,UINT64_C(0x72656f72646572)),sizeof *s,NULL,NULL,NULL);if(!s)return res;
    float gap=(isfinite(options.gap)&&options.gap>0.0f)?options.gap:0.0f;
    float step=row_height+gap;
    double full=count>0?(double)count*(double)row_height+(double)(count-1)*(double)gap:0.0;
    if(full>FLT_MAX)return res;
    cp_access_group group=cp_access_group_begin(u,id,CP_ACCESS_LIST,r,"",0);cp_access_set_position(u,group.id,count,0,0);
    cp_scroll_token token=cp_scroll_begin_ex(u,id,r,(float)full,offset,(cp_scroll_options){.smooth_wheel=true,.overlay_bar=true});if(!token.open){cp_access_group_end(u,group);return res;}
    double from=floor((double)token.offset/step),to=ceil(((double)token.offset+r.h+gap)/step);
    size_t first=from>=(double)count?count:(size_t)from,end=to>=(double)count?count:(size_t)to;
    if(first>count)first=count;if(end>count)end=count;
    float width=r.w-((float)full>r.h?12.0f:0.0f);
    bool key_moved=false;
    for(size_t i=first;i<end;i++){
        cp_rect rr={r.x,r.y+(float)((double)i*step-token.offset),width,row_height};
        cp_response resp=cp_respond(u,sub(id,(uint64_t)i+1),rr);
        cp_access_flags(u,resp.id,CP_ACCESS_DRAGGABLE,CP_ACCESS_DRAGGABLE);
        if(resp.hovered&&!s->dragging&&!u->disabled)u->cursor=CP_CURSOR_GRAB;
        if(resp.focused&&u->input.alt&&!key_moved){
            if(u->input.up&&i>0){res.moved=true;res.from=i;res.to=i-1;reorder_shift(s,res.from,res.to,step,u->theme.motion);u->focus=cp_ui_id(u,sub(id,(uint64_t)i));u->focus_seen=true;u->repaint=true;key_moved=true;}
            else if(u->input.down_key&&i+1<count){res.moved=true;res.from=i;res.to=i+1;reorder_shift(s,res.from,res.to,step,u->theme.motion);u->focus=cp_ui_id(u,sub(id,(uint64_t)i+2));u->focus_seen=true;u->repaint=true;key_moved=true;}
        }
        if(!s->dragging&&!u->disabled&&u->input.pressed&&u->active==resp.id){
            s->dragging=true;s->lifted=false;s->press_x=u->input.mouse_x;s->press_y=u->input.mouse_y;
            s->start_index=s->current_index=i;s->grab_y=u->input.mouse_y-rr.y;s->drag_y=rr.y;
        }
    }
    if(s->dragging){
        u->cursor=CP_CURSOR_GRABBING;
        if(!count){s->dragging=false;s->lifted=false;}
        else{
            if(s->current_index>=count)s->current_index=count-1;
            if(s->start_index>=count)s->start_index=count-1;
            if(u->input.escape||u->input.cancel){
                if(s->current_index!=s->start_index){res.moved=true;res.from=s->current_index;res.to=s->start_index;reorder_shift(s,res.from,res.to,step,u->theme.motion);}
                s->dragging=false;s->lifted=false;u->active=0;u->repaint=true;
            }else if(u->input.down){
                if(!s->lifted&&hypotf(u->input.mouse_x-s->press_x,u->input.mouse_y-s->press_y)>=4.0f)s->lifted=true;
                if(s->lifted){
                    float min_y=fmaxf(r.y,r.y-token.offset);
                    float max_y=fminf(r.y+fmaxf(r.h-row_height,0.0f),r.y+fmaxf((float)full-row_height,0.0f)-token.offset);
                    if(max_y<min_y)max_y=min_y;
                    s->drag_y=clamp(u->input.mouse_y-s->grab_y,min_y,max_y);
                    float max_off=fmaxf((float)full-r.h,0.0f);
                    if(u->input.mouse_y<r.y+24.0f&&*offset>0.0f){*offset=fmaxf(0.0f,*offset-8.0f);u->repaint=true;}
                    else if(u->input.mouse_y>r.y+r.h-24.0f&&*offset<max_off){*offset=fminf(max_off,*offset+8.0f);u->repaint=true;}
                    float at=(s->drag_y-r.y)+token.offset,hyst=row_height*0.12f;
                    size_t target=s->current_index;
                    while(target+1<count&&at+row_height>(float)(target+1)*step+row_height*0.5f+hyst)target++;
                    while(target>0&&at<(float)(target-1)*step+row_height*0.5f-hyst)target--;
                    if(target!=s->current_index){res.moved=true;res.from=s->current_index;res.to=target;reorder_shift(s,res.from,res.to,step,u->theme.motion);s->current_index=target;u->repaint=true;}
                }
            }else{
                if(s->lifted&&u->theme.motion>0.0f&&s->current_index<64){
                    float slot_y=r.y+(float)((double)s->current_index*step-token.offset);
                    s->slide_y[s->current_index]+=s->drag_y-slot_y;
                }
                s->dragging=false;s->lifted=false;u->repaint=true;
            }
        }
    }
    for(size_t k=0;k<count&&k<64;k++){
        if(u->theme.motion<=0.0f||u->dt<=0.0f){if(u->theme.motion<=0.0f)s->slide_y[k]=0.0f;if(fabsf(s->slide_y[k])>0.5f)u->repaint=true;}
        else if(fabsf(s->slide_y[k])>0.5f){s->slide_y[k]=cp_animate(s->slide_y[k],0.0f,18.0f,u->dt);if(fabsf(s->slide_y[k])>0.5f)u->repaint=true;else s->slide_y[k]=0.0f;}
        else s->slide_y[k]=0.0f;
    }
    for(size_t i=first;i<end;i++){
        if(s->dragging&&s->lifted&&i==s->current_index)continue;
        if(!cp_key_begin(u,sub(id,(uint64_t)i+1)))break;
        float dy=(i<64)?s->slide_y[i]:0.0f;
        cp_rect item_r={r.x,r.y+(float)((double)i*step-token.offset)+dy,width,row_height};
        row(u,i,item_r,user);
        uint64_t rid=cp_ui_id(u,sub(id,(uint64_t)i+1));
        if(u->focus==rid&&u->focus_visible)cp_control_stroke(u->canvas,(cp_rect){item_r.x+2.0f,item_r.y+2.0f,fmaxf(item_r.w-4.0f,1.0f),fmaxf(item_r.h-4.0f,1.0f)},u->theme.radius_sm,2.0f,u->theme.ring);
        cp_key_end(u);
    }
    cp_scroll_end(u,token);
    float raised=cp_animate_value(u,sub(id,UINT64_C(0x72656f72647261)),(s->dragging&&s->lifted)?1.0f:0.0f,cp_motion_make(u->theme.motion*(5.0f/3.0f)));
    if(s->dragging&&s->lifted&&s->current_index<count){
        cp_rect dr={r.x,s->drag_y,width,row_height};
        cp_scene_overlay_begin(u->canvas);
        cp_irect prev_clip=u->canvas->clip;
        u->canvas->clip=(cp_irect){0,0,u->canvas->width,u->canvas->height};
        cp_rect sr={dr.x,dr.y+2.0f,dr.w,dr.h};
        cp_shadow(u->canvas,sr,u->theme.radius,12.0f,cp_control_alpha(u->theme.shadow,raised));
        if(cp_key_begin(u,sub(id,(uint64_t)s->current_index+1))){row(u,s->current_index,dr,user);cp_key_end(u);}
        cp_clip_pop(u->canvas,prev_clip);
        cp_scene_overlay_end(u->canvas);
    }
    cp_access_group_end(u,group);
    res.dragging=s->dragging;res.drag_index=s->current_index;return res;
}
cp_reorder_result cp_reorderable(cp_ui *u,uint64_t id,cp_rect r,size_t count,float row_height,float *offset,cp_row_callback row,void *user){
    return cp_reorderable_ex(u,id,r,count,row_height,offset,(cp_reorder_options){0},row,user);
}
