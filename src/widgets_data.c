#include "c_port_widgets.h"
#include "c_port_draw.h"
#include "c_port_access.h"
#include <math.h>
#include <float.h>
#include <stdlib.h>
static float clamp(float x,float a,float b){return x<a?a:x>b?b:x;}
static uint64_t sub(uint64_t id,uint64_t slot){uint64_t value=cp_id_u64(id,slot);return value?value:1;}
void cp_virtual_list(cp_ui *u,uint64_t id,cp_rect r,size_t count,float row_height,float *offset,cp_row_callback row,void *user){
    if(!row||!offset||!isfinite(row_height)||row_height<=0)return;
    double full=(double)count*row_height;if(full>FLT_MAX)return;
    cp_access_group group=cp_access_group_begin(u,id,CP_ACCESS_LIST,r,"",0);cp_access_set_position(u,group.id,count,0,0);
    cp_scroll_token token=cp_scroll_begin(u,id,r,(float)full,offset);if(!token.open){cp_access_group_end(u,group);return;}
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
    cp_scroll_token token=cp_scroll_begin(u,id,r,(float)((double)visible*row_height),offset);if(!token.open){cp_access_group_end(u,group);return false;}
    size_t first=(size_t)floorf(token.offset/row_height),end=(size_t)ceilf((token.offset+r.h)/row_height);if(end>visible)end=visible;
    bool changed=false;float width=r.w-((double)visible*row_height>r.h?12:0);
    for(size_t line=first;line<end;line++){
        size_t index=memory->indices[line];cp_tree_item *node=items+index;
        cp_rect rect={r.x,r.y+(float)((double)line*row_height-token.offset),width,row_height};
        cp_response response=cp_respond(u,sub(id,node->key?node->key:index+1),rect);
        float indent=fminf((float)node->depth*18,fmaxf(rect.w-40,0));
        if(node->selected||response.hovered)cp_rounded(u->canvas,rect,4,node->selected?u->theme.hover:u->theme.surface);
        if(response.clicked){
            if(node->branch&&u->input.access_invoke!=response.id&&u->input.mouse_x<rect.x+indent+24){node->open=!node->open;changed=true;}
            else{if(!u->input.ctrl)for(size_t j=0;j<count;j++)items[j].selected=false;node->selected=u->input.ctrl?!node->selected:true;changed=true;}
        }
        if(response.focused){
            if(node->branch&&u->input.right&&!node->open){node->open=true;changed=true;}
            if(node->branch&&u->input.left&&node->open){node->open=false;changed=true;}
            int move=(u->input.down_key?1:0)-(u->input.up?1:0);
            if(move){size_t to=line;if(move>0&&to+1<visible)to++;if(move<0&&to>0)to--;
                size_t target=memory->indices[to];for(size_t j=0;j<count;j++)items[j].selected=j==target;
                u->focus=cp_ui_id(u,sub(id,items[target].key?items[target].key:target+1));u->focus_seen=true;
                if(to*row_height<*offset)*offset=(float)to*row_height;
                if((to+1)*row_height>*offset+r.h)*offset=(float)(to+1)*row_height-r.h;changed=true;}
        }
        if(!u->disabled&&node->branch&&u->input.access_expand==response.id&&node->open!=u->input.access_expanded){node->open=u->input.access_expanded;changed=true;u->repaint=true;}
        cp_access_put(u,sub(id,node->key?node->key:index+1),CP_ACCESS_TREEITEM,rect,node->label,"",0,0,0,(node->selected?CP_ACCESS_SELECTED:0)|(node->branch?(node->open?CP_ACCESS_EXPANDED:CP_ACCESS_COLLAPSED):0));
        if(node->branch)cp_icon_draw(u->canvas,cp_icon_find(node->open?"ChevronDown":"ChevronRight"),(cp_rect){rect.x+indent,rect.y+(row_height-20)*0.5f,20,20},u->theme.text);
        cp_label(u,(cp_rect){rect.x+indent+26,rect.y,rect.w-indent-26,rect.h},node->label,response.focused?u->theme.accent:u->theme.text);
    }
    cp_scroll_end(u,token);cp_access_group_end(u,group);
    for(size_t line=first;line<end;line++){size_t index=memory->indices[line];cp_tree_item *node=items+index;uint64_t resolved=cp_ui_id(u,sub(id,node->key?node->key:index+1));cp_access_flags(u,resolved,CP_ACCESS_SELECTED,node->selected?CP_ACCESS_SELECTED:0);cp_access_set_position(u,resolved,visible,line+1,node->depth+1);}return changed;
}
