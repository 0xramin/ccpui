/* Fixed-header virtual table, selection and column resizing. C11 adaptation
 * of CPUI table interactions. Sorting and cell data remain application-owned. */
#include "c_port_table.h"
#include "c_port_access.h"
#include "c_port_draw.h"
#include "c_port_style.h"
#include "control_visual.h"
#include "scroll_glide.h"
#include <math.h>
#include <float.h>
#include <stdlib.h>
#include <string.h>
typedef struct {float *storage;size_t capacity,anchor,seen,local_selected;float drag_width,drag_x,scroll_x,hbar_grab;cp_wheel_glide hglide;bool initialized;} table_state;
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
    if(enabled){if(hot&&u->input.pressed&&!u->input_used){u->active=id;u->focus_claimed=true;u->focus_visible=false;u->input_used=true;pressed=true;}clicked=(u->active==id&&u->input.released&&hot&&!u->input.cancel)||u->input.access_invoke==id;if(clicked||pressed)u->repaint=true;}return (cp_response){id,rect,hot,pressed,clicked,false};}
static bool choose(cp_row_selection *selection,table_state *state,size_t row,bool command,bool shift,bool secondary){if(!selection){if(!shift)state->anchor=row;return false;}if(secondary&&cp_row_selection_contains(selection,row))return false;
    if(command&&!secondary){state->anchor=row;return cp_row_selection_set(selection,row,!cp_row_selection_contains(selection,row));}
    size_t from=shift&&!secondary&&state->anchor!=SIZE_MAX?state->anchor:row;if(!shift||secondary)state->anchor=row;return cp_row_selection_range(selection,from<row?from:row,(from>row?from:row)+1,true);}
static bool navigation(uint32_t key,size_t *row,size_t rows,size_t page){if(!rows)return false;size_t current=*row==SIZE_MAX?SIZE_MAX:(*row<rows?*row:rows-1),next=current;
    switch(key){case CP_KEY_DOWN:next=current==SIZE_MAX?0:current<rows-1?current+1:current;break;case CP_KEY_UP:next=current==SIZE_MAX?rows-1:current?current-1:0;break;
    case CP_KEY_PAGEDOWN:next=current==SIZE_MAX?0:page>rows-1-current?rows-1:current+page;break;case CP_KEY_PAGEUP:next=current==SIZE_MAX?rows-1:current<page?0:current-page;break;case CP_KEY_HOME:next=0;break;case CP_KEY_END:next=rows-1;break;default:return false;}*row=next;return true;}
cp_table_result cp_table_ex(cp_ui *u,uint64_t id,cp_rect r,const cp_table_column *columns,size_t n,size_t rows,float row_height,float *offset,cp_table_options options,cp_cell_callback cell,void *user){
    cp_table_result result={false,false,false,SIZE_MAX,SIZE_MAX,SIZE_MAX,SIZE_MAX};
    if(!u||!columns||!n||n>1000000||!offset||!cell||!isfinite(*offset)||(options.scroll_x&&!isfinite(*options.scroll_x))||!isfinite(row_height)||row_height<=0||!isfinite(r.x)||!isfinite(r.y)||!isfinite(r.w)||!isfinite(r.h)||r.w<=0||r.h<=row_height||(options.column_widths&&options.width_count<n))return result;
    double full=(double)rows*row_height;if(full>FLT_MAX)return result;
    for(size_t i=0;i<n;i++)if(!isfinite(columns[i].width)||!isfinite(columns[i].min_width)||!isfinite(columns[i].max_width)||columns[i].align<CP_CELL_START||columns[i].align>CP_CELL_END||(options.column_widths&&!isfinite(options.column_widths[i])))return result;
    if(options.selection&&!cp_row_selection_resize(options.selection,rows)){u->failed=true;return result;}
    table_state *state=cp_local(u,sub(id,0x7461626c65),sizeof *state,NULL,drop,NULL);if(!state||!storage(state,n)){u->failed=true;return result;}if(!state->initialized){state->initialized=true;state->anchor=state->seen=state->local_selected=SIZE_MAX;}if(state->anchor>=rows)state->anchor=SIZE_MAX;if(state->local_selected>=rows)state->local_selected=SIZE_MAX;
    size_t *selected=options.selected?options.selected:&state->local_selected,before=*selected;float *overrides=options.column_widths?options.column_widths:state->storage,*widths=state->storage+state->capacity;
    cp_response table=cp_respond(u,id,(cp_rect){r.x,r.y,0,0});cp_access_group group=cp_access_group_begin(u,id,CP_ACCESS_TABLE,r,"",CP_ACCESS_SELECTION_CONTAINER|(options.selection?CP_ACCESS_MULTISELECT:0));cp_access_set_position(u,group.id,rows,0,0);
    cp_irect outer=cp_clip_push(u->canvas,r);cp_rounded_box(u->canvas,r,u->theme.radius,0.0f,u->theme.background,0);
    float ix=r.x+1.0f,iw=fmaxf(r.w-2.0f,1.0f),body_height=r.h-row_height;
    bool has_vbar=full>(double)body_height;
    float room=fmaxf(r.w-(has_vbar?12.0f:0.0f),1.0f),used=0,flex=0;
    cp_fill_rect(u->canvas,(cp_rect){r.x,r.y+row_height-1.0f,r.w,body_height+1.0f},u->theme.background);
    for(size_t i=0;i<n;i++){float value=overrides[i]>0?overrides[i]:columns[i].width;if(value>0)used+=value;else flex++;}
    float share=flex?fmaxf((room-used)/flex,1):0;
    for(size_t i=0;i<n;i++){float minimum=columns[i].min_width>0?columns[i].min_width:columns[i].resizable?40:1,maximum=columns[i].max_width>0?fmaxf(columns[i].max_width,minimum):FLT_MAX;float value=overrides[i]>0?overrides[i]:columns[i].width>0?columns[i].width:share;widths[i]=clamp(value,minimum,maximum);}
    float total_w=0.0f;for(size_t i=0;i<n;i++)total_w+=widths[i];
    const float HBAR_H=12.0f;
    bool has_hbar=total_w>room+0.5f;
    if(has_hbar&&body_height>HBAR_H+1.0f){
        body_height-=HBAR_H;
        has_vbar=full>(double)body_height;
        room=fmaxf(r.w-(has_vbar?12.0f:0.0f),1.0f);
    }
    float max_sx=has_hbar?fmaxf(total_w-room,0.0f):0.0f;
    float *sx_ptr=options.scroll_x?options.scroll_x:&state->scroll_x;
    *sx_ptr=clamp(*sx_ptr,0.0f,max_sx);
    if(cp_wheel_should_settle(u)||!has_hbar||max_sx<=0.0f)cp_wheel_glide_settle(&state->hglide);
    if(has_hbar&&max_sx>0.0f&&!u->disabled&&(!u->modal_id||u->popup_scope==u->modal_id)&&cp_hit(u,r)){
        float hw=u->input.wheel_x!=0.0f?u->input.wheel_x:(u->input.shift&&u->input.wheel!=0.0f?u->input.wheel:0.0f);
        bool from_x=u->input.wheel_x!=0.0f;
        if(hw!=0.0f){
            float step_px=cp_wheel_step_px(u,room,true,true),delta=-hw*step_px;
            if(cp_wheel_is_notch(hw)&&u->theme.motion>0.0f){
                if((delta<0.0f&&*sx_ptr>0.0f)||(delta>0.0f&&*sx_ptr<max_sx)||state->hglide.active){
                    cp_wheel_glide_notch(&state->hglide,delta,u->input.wheel_time,u->time,u->dt);
                    if(from_x)u->input.wheel_x=0.0f;else u->input.wheel=0.0f;
                    u->repaint=true;
                }
            }else{
                cp_wheel_glide_settle(&state->hglide);
                *sx_ptr=clamp(*sx_ptr+delta,0.0f,max_sx);
                if(from_x)u->input.wheel_x=0.0f;else u->input.wheel=0.0f;
                u->repaint=true;
            }
        }
        if(u->input.scroll_px_x!=0.0f){
            cp_wheel_glide_settle(&state->hglide);
            *sx_ptr=clamp(*sx_ptr+u->input.scroll_px_x,0.0f,max_sx);
            u->input.scroll_px_x=0.0f;u->repaint=true;
        }
    }
    if(has_hbar&&!u->disabled&&(!u->modal_id||u->popup_scope==u->modal_id))cp_wheel_glide_advance(&state->hglide,u,sx_ptr,max_sx);
    else cp_wheel_glide_settle(&state->hglide);
    cp_rect hbar_r={ix,r.y+r.h-HBAR_H,fmaxf(iw-(has_vbar?12.0f:0.0f),1.0f),HBAR_H};
    if(has_hbar&&max_sx>0.0f&&body_height>=1.0f){
        float htrack=fmaxf(hbar_r.w-4.0f,1.0f),hthumb=fminf(htrack,fmaxf(24.0f,htrack*(room/fmaxf(total_w,1.0f))));
        float hstart=hbar_r.x+2.0f+(htrack-hthumb)*(*sx_ptr/max_sx);
        cp_response hres=cp_respond_ex(u,sub(id,0x687363726f6c6c),hbar_r,false);
        if(u->input.pressed&&u->active==hres.id){state->hbar_grab=(u->input.mouse_x>=hstart&&u->input.mouse_x<hstart+hthumb)?(u->input.mouse_x-hstart):(hthumb*0.5f);cp_wheel_glide_settle(&state->hglide);}
        if(!u->disabled&&u->active==hres.id&&(u->input.down||u->input.released)&&!u->input.cancel&&htrack>hthumb){
            *sx_ptr=clamp((u->input.mouse_x-(hbar_r.x+2.0f)-state->hbar_grab)/(htrack-hthumb)*max_sx,0.0f,max_sx);
            cp_wheel_glide_settle(&state->hglide);u->repaint=true;
        }
    }
    float sx=u->canvas->scale>0.0f?roundf(*sx_ptr*u->canvas->scale)/u->canvas->scale:*sx_ptr;
    bool resize_hover=false;float x=r.x-sx;
    cp_irect resize_clip=cp_clip_push(u->canvas,(cp_rect){ix,r.y,fmaxf(iw-(has_vbar?12.0f:0.0f),1.0f),row_height});
    for(size_t i=0;i<n;i++){if(columns[i].resizable){float minimum=columns[i].min_width>0?columns[i].min_width:40,maximum=columns[i].max_width>0?fmaxf(columns[i].max_width,minimum):FLT_MAX;cp_rect handle={x+widths[i]-3.5f,r.y,7.0f,row_height};cp_response response=cp_respond(u,resize_key(id,i),handle);resize_hover|=response.hovered||(!u->disabled&&u->active==response.id);
        if(response.pressed&&u->input.pressed){state->drag_x=u->input.mouse_x;state->drag_width=widths[i];}
        float value=widths[i];bool reset=(response.clicked&&u->input.released&&u->input.clicks>=2)||(response.focused&&u->input.enter);
        if(!u->disabled&&u->active==response.id&&(u->input.down||u->input.released)&&!u->input.cancel)value=clamp(state->drag_width+u->input.mouse_x-state->drag_x,minimum,maximum);
        if(response.focused){if(u->input.left)value=clamp(value-8,minimum,maximum);if(u->input.right)value=clamp(value+8,minimum,maximum);}
        if(!u->disabled&&u->input.access_setvalue==response.id&&isfinite(u->input.access_number))value=clamp((float)u->input.access_number,minimum,maximum);
        if(reset){if(overrides[i]>0){overrides[i]=0;result.widths_changed=true;}value=clamp(columns[i].width>0?columns[i].width:share,minimum,maximum);}else if(value!=widths[i]){overrides[i]=value;result.widths_changed=true;}
        widths[i]=value;cp_access_put(u,resize_key(id,i),CP_ACCESS_SLIDER,handle,columns[i].label,"",value,minimum,maximum,0);
    }x+=widths[i];}
    cp_clip_pop(u->canvas,resize_clip);
    if(result.widths_changed){
        used=flex=0;for(size_t i=0;i<n;i++){float value=overrides[i]>0?overrides[i]:columns[i].width;if(value>0)used+=value;else flex++;}
        share=flex?fmaxf((room-used)/flex,1):0;
        total_w=0.0f;
        for(size_t i=0;i<n;i++){if(overrides[i]<=0&&columns[i].width<=0){float minimum=columns[i].min_width>0?columns[i].min_width:columns[i].resizable?40:1,maximum=columns[i].max_width>0?fmaxf(columns[i].max_width,minimum):FLT_MAX;widths[i]=clamp(share,minimum,maximum);}total_w+=widths[i];}
        bool now_hbar=total_w>room+0.5f;
        if(now_hbar&&!has_hbar&&r.h-row_height>HBAR_H+1.0f)body_height=r.h-row_height-HBAR_H;
        else if(!now_hbar&&has_hbar)body_height=r.h-row_height;
        has_hbar=now_hbar;
        max_sx=has_hbar?fmaxf(total_w-room,0.0f):0.0f;
        *sx_ptr=clamp(*sx_ptr,0.0f,max_sx);
        sx=u->canvas->scale>0.0f?roundf(*sx_ptr*u->canvas->scale)/u->canvas->scale:*sx_ptr;
    }
    cp_fill_rect(u->canvas,cp_snap_rule((cp_rect){ix,r.y+row_height-1.0f,iw,1.0f},u->canvas->scale),u->theme.border);
    cp_font_desc prev_font=u->font;float prev_font_size=u->theme.font_size;
    cp_set_font(u,prev_font.family,600,prev_font.italic);u->theme.font_size=u->theme.font_size_sm;
    cp_irect hdr_clip=cp_clip_push(u->canvas,(cp_rect){ix,r.y,fmaxf(iw-(has_vbar?12.0f:0.0f),1.0f),row_height});
    x=r.x-sx;
    for(size_t i=0;i<n;i++){cp_rect header={x,r.y+1.0f,widths[i],fmaxf(row_height-2.0f,1.0f)};bool enabled=cp_ui_set_enabled(u,!u->disabled&&columns[i].sortable&&options.sort);cp_response response=cp_respond(u,sub(id,i+1),header);cp_ui_set_enabled(u,enabled);
        if(response.clicked&&options.sort){cp_sort *sort=options.sort;if(sort->column!=i||sort->direction==CP_SORT_NONE){sort->column=i;sort->direction=CP_SORT_ASCENDING;}else sort->direction=sort->direction==CP_SORT_ASCENDING?CP_SORT_DESCENDING:CP_SORT_NONE;result.sort_changed=true;}
        cp_access_put(u,sub(id,i+1),CP_ACCESS_COLUMNHEADER,header,columns[i].label,"",0,0,0,columns[i].sortable&&options.sort?0:CP_ACCESS_DISABLED);cp_access_set_position(u,cp_ui_id(u,sub(id,i+1)),n,i+1,0);cp_access_set_details(u,cp_ui_id(u,sub(id,i+1)),(cp_access_details){.sort=options.sort&&options.sort->column==i?(cp_access_sort)options.sort->direction:CP_ACCESS_SORT_NONE});
        bool can_sort=columns[i].sortable&&options.sort!=NULL;
        bool is_sorted=can_sort&&options.sort->column==i&&options.sort->direction!=CP_SORT_NONE;
        float h_hov=cp_control_fade(u,sub(id,UINT64_C(0x7462686f76)+i),can_sort&&response.hovered);
        float h_ring=cp_control_fade(u,sub(id,UINT64_C(0x7462687269)+i),can_sort&&response.focused&&u->focus_visible);
        if(h_ring>0.0f)cp_control_stroke(u->canvas,(cp_rect){header.x+1.0f,header.y+1.0f,fmaxf(header.w-2.0f,1.0f),fmaxf(header.h-2.0f,1.0f)},u->theme.radius_sm,2.0f,cp_control_alpha(u->theme.ring,h_ring));
        cp_irect clip=cp_clip_push(u->canvas,header);
        float pad=fminf(12.0f,widths[i]*0.2f);
        cp_rect content={x+pad,header.y,fmaxf(widths[i]-pad*2.0f,1.0f),header.h};
        uint32_t fg=is_sorted?u->theme.text:u->theme.muted;
        const cp_icon *arrow_icon=cp_icon_find(is_sorted&&options.sort->direction==CP_SORT_DESCENDING?"ArrowDown":"ArrowUp");
        if((is_sorted||h_hov>0.01f)&&arrow_icon){
            float icon_sz=u->theme.font_size_sm,gap=4.0f;
            float tw=columns[i].label&&u->text_backend?u->text_backend(u->text_user,u->canvas,content,columns[i].label,u->theme.font_size,fg,false):0.0f;
            if(!isfinite(tw)||tw<0)tw=0.0f;
            float total=fminf(tw+gap+icon_sz,content.w),label_w=fmaxf(total-gap-icon_sz,0.0f);
            float gx=columns[i].align==CP_CELL_END?content.x+fmaxf(content.w-total,0.0f):columns[i].align==CP_CELL_CENTER?content.x+fmaxf((content.w-total)*0.5f,0.0f):content.x;
            uint32_t acol=is_sorted?u->theme.text:cp_control_alpha(u->theme.muted,0.6f*h_hov);
            if(columns[i].align==CP_CELL_END){
                cp_icon_draw_snapped(u->canvas,arrow_icon,(cp_rect){gx,header.y+(header.h-icon_sz)*0.5f,icon_sz,icon_sz},acol);
                if(label_w>0)cp_label(u,(cp_rect){gx+icon_sz+gap,header.y,label_w,header.h},columns[i].label,fg);
            }else{
                if(label_w>0)cp_label(u,(cp_rect){gx,header.y,label_w,header.h},columns[i].label,fg);
                cp_icon_draw_snapped(u->canvas,arrow_icon,(cp_rect){gx+label_w+gap,header.y+(header.h-icon_sz)*0.5f,icon_sz,icon_sz},acol);
            }
        }else{
            aligned_label(u,content,columns[i].label,fg,columns[i].align);
        }
        cp_clip_pop(u->canvas,clip);
        if(columns[i].resizable&&(i+1<n||x+widths[i]<r.x+room-1.0f)){
            uint64_t rkey=cp_ui_id(u,resize_key(id,i));
            cp_rect handle={x+widths[i]-3.5f,r.y+1.0f,7.0f,fmaxf(row_height-2.0f,1.0f)};
            bool r_act=(!u->disabled&&((cp_hit(u,handle)&&(!u->modal_id||u->popup_scope==u->modal_id))||u->active==rkey||(u->focus==rkey&&u->focus_visible)));
            float glow=cp_control_fade(u,sub(resize_key(id,i),0x726573676c),r_act);
            cp_fill_rect(u->canvas,cp_snap_rule((cp_rect){x+widths[i]-0.5f,r.y+4.0f,1.0f,fmaxf(row_height-8.0f,1.0f)},u->canvas->scale),cp_control_mix(u->theme.border,u->theme.accent,glow));
        }
        x+=widths[i];}
    cp_clip_pop(u->canvas,hdr_clip);
    u->theme.font_size=prev_font_size;cp_set_font(u,prev_font.family,prev_font.weight,prev_font.italic);
    bool moved=false;size_t current=*selected;double slots=floor((double)body_height/row_height);size_t page=slots>=(double)rows?(rows?rows:1):slots<1?1:(size_t)slots;
    if(table.focused&&!u->disabled&&rows){if(u->input.key_count){for(size_t i=0;i<u->input.key_count&&i<32;i++){cp_key_event key=u->input.keys[i];if(navigation(key.key,&current,rows,page))moved=true;if(key.key==CP_KEY_ENTER&&current<rows)result.activated=current;}}
        else{uint32_t key=u->input.down_key?CP_KEY_DOWN:u->input.up?CP_KEY_UP:u->input.home?CP_KEY_HOME:u->input.end?CP_KEY_END:0;if(navigation(key,&current,rows,page))moved=true;if(u->input.enter&&current<rows)result.activated=current;}
        if(moved){result.changed|=choose(options.selection,state,current,false,u->input.shift,false);*selected=current;}
        if(options.selection&&u->input.select_all)result.changed|=cp_row_selection_range(options.selection,0,rows,true);
    }
    if(rows&&*selected<rows&&(moved||state->seen!=*selected)){double top=(double)*selected*row_height,bottom=top+row_height;if(top<*offset)*offset=(float)top;if(bottom>*offset+body_height)*offset=(float)(bottom-body_height);}
    cp_rect body_r={ix,r.y+row_height,iw,fmaxf(body_height-(has_hbar?0.0f:1.0f),0.0f)};
    cp_scroll_token scroll=cp_scroll_begin_ex(u,sub(id,0x626f6479),body_r,(float)full,offset,(cp_scroll_options){.smooth_wheel=true,.overlay_bar=true});
    size_t first=0,end=0;
    if(scroll.open){
        cp_irect body_clip=cp_clip_push(u->canvas,body_r);
        double visible_top=fmax(0,(double)u->canvas->clip.y0/u->canvas->scale-(r.y+row_height)),visible_end=fmin(body_height,(double)u->canvas->clip.y1/u->canvas->scale-(r.y+row_height));if(visible_end<visible_top)visible_end=visible_top;double from=floor(((double)scroll.offset+visible_top)/row_height),to=ceil(((double)scroll.offset+visible_end)/row_height);first=from>=(double)rows?rows:(size_t)from;end=to>=(double)rows?rows:(size_t)to;if(u->canvas->clip.x0>=u->canvas->clip.x1||u->canvas->clip.y0>=u->canvas->clip.y1)first=end=0;
        for(size_t row=first;row<end;row++){uint64_t key=row_key(id,row);cp_rect rect={r.x,r.y+row_height+(float)((double)row*row_height-scroll.offset),room,row_height};cp_rect fill_r={ix,rect.y,iw,rect.h};bool on=options.selection?cp_row_selection_contains(options.selection,row):*selected==row;
            float rhov=cp_control_fade(u,sub(key,0x746272686f),!on&&cp_hit(u,fill_r)&&(!u->modal_id||u->popup_scope==u->modal_id));
            if(on)cp_fill_rect(u->canvas,fill_r,cp_control_alpha(u->theme.accent,0.14f));else if(rhov>0.0f)cp_fill_rect(u->canvas,fill_r,cp_control_alpha(u->theme.hover,0.72f*rhov));else if(options.striped&&(row&1))cp_fill_rect(u->canvas,fill_r,u->theme.surface);
            cp_access_group row_group=cp_access_group_begin(u,key,CP_ACCESS_ROW,rect,"",on?CP_ACCESS_SELECTED:0);float cell_x=r.x-sx;
            if(cp_key_begin(u,key)){for(size_t col=0;col<n;col++){
                float cl=cell_x+(col==0?1.0f:0.0f),cr=cell_x+widths[col]-(col+1==n?1.0f:0.0f);
                cp_rect cell_rect={cl,rect.y,fmaxf(cr-cl,1.0f),rect.h};
                cp_irect clip=cp_clip_push(u->canvas,cell_rect);unsigned old_alignment=u->table_alignment;u->table_alignment=columns[col].align;if(cp_key_begin(u,sub(0x636f6c756d6e,col))){cell(u,row,col,cell_rect,user);cp_key_end(u);}u->table_alignment=old_alignment;cp_clip_pop(u->canvas,clip);cell_x+=widths[col];}cp_key_end(u);}
            cp_response response=row_response(u,key,rect);if(response.hovered)result.hovered=row;bool secondary=!u->input.cancel&&u->input.secondary_released&&cp_hit(u,rect);
            if(response.clicked||secondary){if(secondary)result.secondary=row;else result.clicked=row;result.changed|=choose(options.selection,state,row,u->input.ctrl||u->input.access_toggle,u->input.shift,secondary);*selected=row;u->focus=table.id;u->focus_seen=true;if(response.clicked&&u->input.released&&u->input.clicks>=2)result.activated=row;}
            if(response.pressed){u->focus=table.id;u->focus_seen=true;}
            cp_access_group_end(u,row_group);cp_access_set_position(u,row_group.id,rows,row+1,0);
        }
        cp_clip_pop(u->canvas,body_clip);
        cp_scroll_end(u,scroll);
    }
    if(has_hbar&&max_sx>0.0f&&r.h-row_height>HBAR_H+1.0f){
        float htrack=fmaxf(hbar_r.w-4.0f,1.0f),hthumb=fminf(htrack,fmaxf(24.0f,htrack*(room/fmaxf(total_w,1.0f))));
        float hstart=hbar_r.x+2.0f+(htrack-hthumb)*(*sx_ptr/max_sx);
        cp_fill_rect(u->canvas,cp_snap_rule((cp_rect){ix,hbar_r.y,iw,1.0f},u->canvas->scale),u->theme.border);
        cp_rounded(u->canvas,(cp_rect){hstart,hbar_r.y+3.0f,hthumb,6.0f},3.0f,cp_control_alpha(u->theme.text,0.40f));
    }
    result.changed|=*selected!=before;state->seen=*selected;if(result.changed||result.widths_changed)u->repaint=true;
    for(size_t row=first;row<end;row++){bool on=options.selection?cp_row_selection_contains(options.selection,row):*selected==row;cp_access_flags(u,cp_ui_id(u,row_key(id,row)),CP_ACCESS_SELECTED,on?CP_ACCESS_SELECTED:0);}
    cp_round_corners(u->canvas,r,u->theme.radius,u->theme.background);
    {const float tr[4]={u->theme.radius,u->theme.radius,u->theme.radius,u->theme.radius};cp_border_styled(u->canvas,r,tr,1.0f,u->theme.border,CP_BORDER_SOLID,0,0);}
    cp_access_group_end(u,group);cp_clip_pop(u->canvas,outer);if(resize_hover)u->cursor=CP_CURSOR_RESIZE_H;return result;
}
bool cp_table(cp_ui *u,uint64_t id,cp_rect r,const cp_table_column *columns,size_t n,size_t rows,float row_height,float *offset,cp_sort *sort,cp_cell_callback cell,void *user){cp_table_options options=cp_table_default_options();options.sort=sort;return cp_table_ex(u,id,r,columns,n,rows,row_height,offset,options,cell,user).sort_changed;}
