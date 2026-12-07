/* Fixed-header virtual table, selection and column resizing. C11 adaptation
 * of CPUI table interactions. Sorting and cell data remain application-owned. */
#include "c_port_table.h"
#include "c_port_access.h"
#include "c_port_draw.h"
#include <math.h>
#include <float.h>
#include <stdlib.h>
#include <string.h>
typedef struct {float *storage;size_t capacity,anchor,seen;float drag_width,drag_x;bool initialized;} table_state;
static uint64_t sub(uint64_t id,uint64_t slot){uint64_t value=cp_id_u64(id,slot);return value?value:1;}
static uint64_t row_key(uint64_t id,size_t row){return sub(sub(id,0x726f77),row);}
static uint64_t resize_key(uint64_t id,size_t column){return sub(sub(id,0x726573697a65),column);}
static void drop(void *data,void *user){(void)user;free(((table_state *)data)->storage);}
static float clamp(float x,float low,float high){return fmaxf(low,fminf(high,x));}
static bool storage(table_state *s,size_t n){if(n<=s->capacity)return true;if(n>SIZE_MAX/4/sizeof(float))return false;size_t cap=n*2;float *p=realloc(s->storage,cap*2*sizeof(float));if(!p)return false;memset(p+s->capacity,0,(cap-s->capacity)*sizeof(float));s->storage=p;s->capacity=cap;return true;}
static void aligned_label(cp_ui *u,cp_rect r,const char *s,uint32_t color,cp_cell_align align){if(s&&align!=CP_CELL_START&&u->text_backend){float width=u->text_backend(u->text_user,u->canvas,r,s,u->theme.font_size,color,false);if(isfinite(width)&&width>=0){float inset=fmaxf(r.w-width,0)*(align==CP_CELL_CENTER?.5f:1);r.x+=inset;r.w-=inset;}}cp_label(u,r,s,color);}
void cp_table_text(cp_ui *u,cp_rect r,const char *text,uint32_t color){aligned_label(u,r,text,color,(cp_cell_align)u->table_alignment);}
cp_table_options cp_table_default_options(void){return (cp_table_options){.striped=true};}
static cp_response row_response(cp_ui *u,uint64_t key,cp_rect rect){uint64_t id=cp_ui_id(u,key);bool enabled=!u->disabled&&(!u->modal_id||u->popup_scope==u->modal_id),hot=enabled&&cp_hit(u,rect),pressed=false,clicked=false;
    if(enabled){if(hot&&u->input.pressed&&!u->input_used){u->active=id;u->input_used=true;pressed=true;}clicked=(u->active==id&&u->input.released&&hot&&!u->input.cancel)||u->input.access_invoke==id;if(clicked||pressed)u->repaint=true;}return (cp_response){id,rect,hot,pressed,clicked,false};}
static bool choose(cp_row_selection *selection,table_state *state,size_t row,bool command,bool shift,bool secondary){if(!selection){if(!shift)state->anchor=row;return false;}if(secondary&&cp_row_selection_contains(selection,row))return false;
    if(command&&!secondary){state->anchor=row;return cp_row_selection_set(selection,row,!cp_row_selection_contains(selection,row));}
    size_t from=shift&&!secondary&&state->anchor!=SIZE_MAX?state->anchor:row;if(!shift||secondary)state->anchor=row;return cp_row_selection_range(selection,from<row?from:row,(from>row?from:row)+1,true);}
static bool navigation(uint32_t key,size_t *row,size_t rows,size_t page){if(!rows)return false;size_t current=*row==SIZE_MAX?SIZE_MAX:(*row<rows?*row:rows-1),next=current;
    switch(key){case CP_KEY_DOWN:next=current==SIZE_MAX?0:current<rows-1?current+1:current;break;case CP_KEY_UP:next=current==SIZE_MAX?rows-1:current?current-1:0;break;
    case CP_KEY_PAGEDOWN:next=current==SIZE_MAX?0:page>rows-1-current?rows-1:current+page;break;case CP_KEY_PAGEUP:next=current==SIZE_MAX?rows-1:current<page?0:current-page;break;case CP_KEY_HOME:next=0;break;case CP_KEY_END:next=rows-1;break;default:return false;}*row=next;return true;}
cp_table_result cp_table_ex(cp_ui *u,uint64_t id,cp_rect r,const cp_table_column *columns,size_t n,size_t rows,float row_height,float *offset,cp_table_options options,cp_cell_callback cell,void *user){
    cp_table_result result={false,false,false,SIZE_MAX,SIZE_MAX,SIZE_MAX,SIZE_MAX};
    if(!u||!columns||!n||n>1000000||!offset||!cell||!isfinite(*offset)||!isfinite(row_height)||row_height<=0||!isfinite(r.x)||!isfinite(r.y)||!isfinite(r.w)||!isfinite(r.h)||r.w<=0||r.h<=row_height||(options.column_widths&&options.width_count<n))return result;
    double full=(double)rows*row_height;if(full>FLT_MAX)return result;
    for(size_t i=0;i<n;i++)if(!isfinite(columns[i].width)||!isfinite(columns[i].min_width)||!isfinite(columns[i].max_width)||columns[i].align<CP_CELL_START||columns[i].align>CP_CELL_END||(options.column_widths&&!isfinite(options.column_widths[i])))return result;
    if(options.selection&&!cp_row_selection_resize(options.selection,rows)){u->failed=true;return result;}
    table_state *state=cp_local(u,sub(id,0x7461626c65),sizeof *state,NULL,drop,NULL);if(!state||!storage(state,n)){u->failed=true;return result;}if(!state->initialized){state->initialized=true;state->anchor=state->seen=SIZE_MAX;}if(state->anchor>=rows)state->anchor=SIZE_MAX;
    size_t local=SIZE_MAX,*selected=options.selected?options.selected:&local,before=*selected;float *overrides=options.column_widths?options.column_widths:state->storage,*widths=state->storage+state->capacity;
    cp_response table=cp_respond(u,id,(cp_rect){r.x,r.y,0,0});cp_access_group group=cp_access_group_begin(u,id,CP_ACCESS_TABLE,r,"",CP_ACCESS_SELECTION_CONTAINER|(options.selection?CP_ACCESS_MULTISELECT:0));cp_access_set_position(u,group.id,rows,0,0);
    cp_irect outer=cp_clip_push(u->canvas,r);cp_rounded(u->canvas,r,u->theme.radius,u->theme.border);cp_rounded(u->canvas,(cp_rect){r.x+1,r.y+1,fmaxf(r.w-2,0),r.h-2},fmaxf(u->theme.radius-1,0),u->theme.background);
    float body_height=r.h-row_height,room=fmaxf(r.w-(full>body_height?12:0),1),used=0,flex=0;
    for(size_t i=0;i<n;i++){float value=overrides[i]>0?overrides[i]:columns[i].width;if(value>0)used+=value;else flex++;}
    float share=flex?fmaxf((room-used)/flex,1):0;
    for(size_t i=0;i<n;i++){float minimum=columns[i].min_width>0?columns[i].min_width:columns[i].resizable?40:1,maximum=columns[i].max_width>0?fmaxf(columns[i].max_width,minimum):FLT_MAX;float value=overrides[i]>0?overrides[i]:columns[i].width>0?columns[i].width:share;widths[i]=clamp(value,minimum,maximum);}
    bool resize_hover=false;float x=r.x;
    for(size_t i=0;i<n;i++){if(columns[i].resizable){float minimum=columns[i].min_width>0?columns[i].min_width:40,maximum=columns[i].max_width>0?fmaxf(columns[i].max_width,minimum):fmaxf(minimum,r.x+room-x);cp_rect handle={x+widths[i]-3.5f,r.y,7,row_height};cp_response response=cp_respond(u,resize_key(id,i),handle);resize_hover|=response.hovered||response.pressed;
        if(response.pressed&&u->input.pressed){state->drag_x=u->input.mouse_x;state->drag_width=widths[i];}
        float value=widths[i];bool reset=(response.clicked&&u->input.released&&u->input.clicks>=2)||(response.focused&&u->input.enter);
        if(!u->disabled&&u->active==response.id&&(u->input.down||u->input.released)&&!u->input.cancel)value=clamp(state->drag_width+u->input.mouse_x-state->drag_x,minimum,maximum);
        if(response.focused){if(u->input.left)value=clamp(value-8,minimum,maximum);if(u->input.right)value=clamp(value+8,minimum,maximum);}
        if(!u->disabled&&u->input.access_setvalue==response.id&&isfinite(u->input.access_number))value=clamp((float)u->input.access_number,minimum,maximum);
        if(reset){if(overrides[i]>0){overrides[i]=0;result.widths_changed=true;}value=clamp(columns[i].width>0?columns[i].width:share,minimum,maximum);}else if(value!=widths[i]){overrides[i]=value;result.widths_changed=true;}
        widths[i]=value;cp_access_put(u,resize_key(id,i),CP_ACCESS_SLIDER,handle,columns[i].label,"",value,minimum,maximum,0);
    }x+=widths[i];}
    if(result.widths_changed){used=flex=0;for(size_t i=0;i<n;i++){float value=overrides[i]>0?overrides[i]:columns[i].width;if(value>0)used+=value;else flex++;}share=flex?fmaxf((room-used)/flex,1):0;for(size_t i=0;i<n;i++)if(overrides[i]<=0&&columns[i].width<=0){float minimum=columns[i].min_width>0?columns[i].min_width:columns[i].resizable?40:1,maximum=columns[i].max_width>0?fmaxf(columns[i].max_width,minimum):FLT_MAX;widths[i]=clamp(share,minimum,maximum);}}
    cp_fill_rect(u->canvas,(cp_rect){r.x,r.y,room,row_height},u->theme.surface);x=r.x;
    for(size_t i=0;i<n;i++){cp_rect header={x,r.y,widths[i],row_height};bool enabled=cp_ui_set_enabled(u,!u->disabled&&columns[i].sortable&&options.sort);cp_response response=cp_respond(u,sub(id,i+1),header);cp_ui_set_enabled(u,enabled);
        if(response.clicked&&options.sort){cp_sort *sort=options.sort;if(sort->column!=i||sort->direction==CP_SORT_NONE){sort->column=i;sort->direction=CP_SORT_ASCENDING;}else sort->direction=sort->direction==CP_SORT_ASCENDING?CP_SORT_DESCENDING:CP_SORT_NONE;result.sort_changed=true;}
        cp_access_put(u,sub(id,i+1),CP_ACCESS_COLUMNHEADER,header,columns[i].label,"",0,0,0,columns[i].sortable&&options.sort?0:CP_ACCESS_DISABLED);cp_access_set_position(u,cp_ui_id(u,sub(id,i+1)),n,i+1,0);cp_access_set_details(u,cp_ui_id(u,sub(id,i+1)),(cp_access_details){.sort=options.sort&&options.sort->column==i?(cp_access_sort)options.sort->direction:CP_ACCESS_SORT_NONE});
        cp_irect clip=cp_clip_push(u->canvas,header);aligned_label(u,(cp_rect){x+8,r.y,fmaxf(widths[i]-28,0),row_height},columns[i].label,u->theme.text,columns[i].align);
        if(options.sort&&options.sort->column==i&&options.sort->direction!=CP_SORT_NONE)cp_icon_draw(u->canvas,cp_icon_find(options.sort->direction==CP_SORT_ASCENDING?"ChevronUp":"ChevronDown"),(cp_rect){x+widths[i]-20,r.y+(row_height-16)*.5f,16,16},u->theme.accent);cp_clip_pop(u->canvas,clip);x+=widths[i];}
    bool moved=false;size_t current=*selected;double slots=floor((double)body_height/row_height);size_t page=slots>=(double)rows?(rows?rows:1):slots<1?1:(size_t)slots;
    if(table.focused&&!u->disabled&&rows){if(u->input.key_count){for(size_t i=0;i<u->input.key_count&&i<32;i++){cp_key_event key=u->input.keys[i];if(navigation(key.key,&current,rows,page))moved=true;if(key.key==CP_KEY_ENTER&&current<rows)result.activated=current;}}
        else{uint32_t key=u->input.down_key?CP_KEY_DOWN:u->input.up?CP_KEY_UP:u->input.home?CP_KEY_HOME:u->input.end?CP_KEY_END:0;if(navigation(key,&current,rows,page))moved=true;if(u->input.enter&&current<rows)result.activated=current;}
        if(moved){result.changed|=choose(options.selection,state,current,false,u->input.shift,false);*selected=current;}
        if(options.selection&&u->input.select_all)result.changed|=cp_row_selection_range(options.selection,0,rows,true);
    }
    if(rows&&*selected<rows&&(moved||state->seen!=*selected)){double top=(double)*selected*row_height,bottom=top+row_height;if(top<*offset)*offset=(float)top;if(bottom>*offset+body_height)*offset=(float)(bottom-body_height);}
    cp_scroll_token scroll=cp_scroll_begin(u,sub(id,0x626f6479),(cp_rect){r.x,r.y+row_height,r.w,body_height},(float)full,offset);
    size_t first=0,end=0;
    if(scroll.open){double visible_top=fmax(0,(double)u->canvas->clip.y0/u->canvas->scale-(r.y+row_height)),visible_end=fmin(body_height,(double)u->canvas->clip.y1/u->canvas->scale-(r.y+row_height));if(visible_end<visible_top)visible_end=visible_top;double from=floor(((double)scroll.offset+visible_top)/row_height),to=ceil(((double)scroll.offset+visible_end)/row_height);first=from>=(double)rows?rows:(size_t)from;end=to>=(double)rows?rows:(size_t)to;if(u->canvas->clip.x0>=u->canvas->clip.x1||u->canvas->clip.y0>=u->canvas->clip.y1)first=end=0;
        for(size_t row=first;row<end;row++){uint64_t key=row_key(id,row);cp_rect rect={r.x,r.y+row_height+(float)((double)row*row_height-scroll.offset),room,row_height};bool on=options.selection?cp_row_selection_contains(options.selection,row):*selected==row;
            if(on)cp_fill_rect(u->canvas,rect,u->theme.selection);else if(cp_hit(u,rect))cp_fill_rect(u->canvas,rect,u->theme.hover);else if(options.striped&&(row&1))cp_fill_rect(u->canvas,rect,u->theme.surface);
            cp_access_group row_group=cp_access_group_begin(u,key,CP_ACCESS_ROW,rect,"",on?CP_ACCESS_SELECTED:0);float cell_x=rect.x;
            if(cp_key_begin(u,key)){for(size_t col=0;col<n;col++){cp_rect cell_rect={cell_x,rect.y,widths[col],rect.h};cp_irect clip=cp_clip_push(u->canvas,cell_rect);unsigned old_alignment=u->table_alignment;u->table_alignment=columns[col].align;if(cp_key_begin(u,sub(0x636f6c756d6e,col))){cell(u,row,col,cell_rect,user);cp_key_end(u);}u->table_alignment=old_alignment;cp_clip_pop(u->canvas,clip);cell_x+=widths[col];}cp_key_end(u);}
            cp_response response=row_response(u,key,rect);if(response.hovered)result.hovered=row;bool secondary=!u->input.cancel&&u->input.secondary_released&&cp_hit(u,rect);
            if(response.clicked||secondary){if(secondary)result.secondary=row;else result.clicked=row;result.changed|=choose(options.selection,state,row,u->input.ctrl,u->input.shift,secondary);*selected=row;u->focus=table.id;u->focus_seen=true;if(response.clicked&&u->input.released&&u->input.clicks>=2)result.activated=row;}
            if(response.pressed){u->focus=table.id;u->focus_seen=true;}
            cp_access_group_end(u,row_group);cp_access_set_position(u,row_group.id,rows,row+1,0);
        }cp_scroll_end(u,scroll);
    }
    result.changed|=*selected!=before;state->seen=*selected;if(result.changed||result.widths_changed)u->repaint=true;
    for(size_t row=first;row<end;row++){bool on=options.selection?cp_row_selection_contains(options.selection,row):*selected==row;cp_access_flags(u,cp_ui_id(u,row_key(id,row)),CP_ACCESS_SELECTED,on?CP_ACCESS_SELECTED:0);}
    cp_access_group_end(u,group);cp_clip_pop(u->canvas,outer);if(resize_hover)u->cursor=CP_CURSOR_RESIZE_H;return result;
}
bool cp_table(cp_ui *u,uint64_t id,cp_rect r,const cp_table_column *columns,size_t n,size_t rows,float row_height,float *offset,cp_sort *sort,cp_cell_callback cell,void *user){cp_table_options options=cp_table_default_options();options.sort=sort;return cp_table_ex(u,id,r,columns,n,rows,row_height,offset,options,cell,user).sort_changed;}
