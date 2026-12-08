#include "c_port_edit.h"
#include "c_port_intl.h"
#include "c_port_widgets.h"
#include "c_port_platform.h"
#include "c_port_access.h"
#include "c_port_draw.h"
#include "c_port_style.h"
#include "control_visual.h"
#include "edit_touch.h"
#include "scroll_glide.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
typedef struct {size_t start,end,after;float width;bool rtl;} edit_line;
typedef struct {
    cp_editor *editor;
    size_t capacity;
    edit_line *lines;size_t line_count,line_capacity;
    char *scratch;size_t scratch_capacity;
    char *mask;size_t mask_capacity;
    float scroll_x,scroll_y,layout_width,layout_size,preferred_x;
    uint64_t revision,last_frame,backend_revision;float press_x,press_y;
    cp_font_desc layout_font;
    bool dictionary,wrapped,password,vertical,revealed,menu_open,bar_active;
    size_t last_caret;cp_rect menu_anchor;float bar_grab,bar_time,last_scroll_y;
    cp_wheel_glide glide_y,glide_x;
} edit_widget;
static void adornment_draw(cp_ui *u,uint64_t id,cp_response response,cp_rect r,const char *label,const char *icon,bool checked){
    if(response.hovered)u->cursor=CP_CURSOR_POINTER;
    float hov=cp_control_fade(u,cp_id_u64(id,0x61646f72),response.hovered&&!u->disabled);
    float ring=cp_control_fade(u,cp_id_u64(id,0x61647269),response.focused&&u->focus_visible);
    if(ring>0.0f)cp_control_stroke(u->canvas,(cp_rect){r.x+1.0f,r.y+1.0f,fmaxf(r.w-2.0f,1.0f),fmaxf(r.h-2.0f,1.0f)},u->theme.radius_sm,1.5f,cp_control_alpha(u->theme.ring,ring));
    float isz=fminf(u->theme.font_size+2.0f,fmaxf(r.h-2.0f,1.0f));
    uint32_t col=cp_control_mix(u->theme.muted,u->theme.text,hov);
    cp_icon_draw_snapped(u->canvas,cp_icon_find(icon),(cp_rect){r.x+(r.w-isz)*.5f,r.y+(r.h-isz)*.5f,isz,isz},col);
    cp_access_put(u,id,CP_ACCESS_BUTTON,r,label,"",0,0,0,checked?CP_ACCESS_CHECKED:0);
}
static float edit_hpad(const cp_ui *u,cp_edit_options options){return options.bare?0.0f:roundf(u->theme.spacing*1.25f);}
static void edit_layout_metrics(cp_ui *u,cp_rect rect,cp_edit_options options,size_t length,bool *revealable,bool *clearable,const cp_icon **leading,const cp_icon **trailing,float *leading_space,float *trailing_space,float *button,float *reserved,cp_rect *control){
    *revealable=options.password&&options.revealable;*clearable=options.clearable&&!options.multiline&&!options.readonly&&length>0;
    *leading=!options.multiline&&options.icon?cp_icon_find(options.icon):NULL;*trailing=!options.multiline&&options.icon_end?cp_icon_find(options.icon_end):NULL;
    float isz=u->theme.font_size+2.0f,gap=u->theme.spacing*0.75f,hpad=edit_hpad(u,options);
    *leading_space=*leading?(isz+gap):0.0f;*trailing_space=*trailing?(isz+gap):0.0f;
    *button=fminf(isz+gap,fmaxf(rect.h-4,0));
    bool any_right=*revealable||*clearable||*trailing!=NULL;
    *reserved=(*revealable?*button:0)+(*clearable?*button:0)+*trailing_space+(any_right?hpad*0.5f:0.0f);
    if(*button<16||rect.w<*reserved+*leading_space+2*hpad+16){*revealable=*clearable=false;*reserved=*leading_space=*trailing_space=0;*leading=*trailing=NULL;}
    *control=rect;control->w=fmaxf(rect.w-*reserved,1);
}
static size_t mini(size_t a,size_t b){return a<b?a:b;}
static size_t maxi(size_t a,size_t b){return a>b?a:b;}
static uint64_t sub(uint64_t id,uint64_t slot){uint64_t value=cp_id_u64(id,slot);return value?value:1;}
static void drop(void *data,void *user){(void)user;edit_widget *w=data;cp_editor_destroy(w->editor);free(w->lines);free(w->scratch);free(w->mask);}
static bool ensure_text(char **p,size_t *capacity,size_t need){
    if(*capacity>=need)return true;char *next=realloc(*p,need);if(!next)return false;*p=next;*capacity=need;return true;
}
static bool build_password_mask(edit_widget *w,const char *text,size_t n){
    size_t chars=0;for(size_t at=0;at<n;at=cp_grapheme_next(text,n,at))chars++;
    if(chars>(SIZE_MAX-1)/3||!ensure_text(&w->mask,&w->mask_capacity,chars*3+1))return false;
    for(size_t i=0;i<chars;i++){memcpy(w->mask+i*3,"\xe2\x80\xa2",3);}
    w->mask[chars*3]=0;return true;
}
static size_t mask_offset_for_byte(const char *text,size_t n,size_t byte){
    size_t chars=0;for(size_t at=0;at<n&&at<byte;at=cp_grapheme_next(text,n,at))chars++;
    return chars*3;
}
static size_t text_byte_for_mask_offset(const char *text,size_t n,size_t mask_byte){
    size_t count=(mask_byte+1)/3,logical=0;
    for(size_t i=0;i<count&&logical<n;i++)logical=cp_grapheme_next(text,n,logical);
    return logical;
}
static float line_origin_x_at(cp_rect inner,edit_line l,bool wrap,float scroll_x){
    if(l.rtl&&l.width<inner.w)return inner.x+(inner.w-l.width)-(wrap?0.0f:scroll_x);
    return inner.x-scroll_x;
}
static float line_origin_x(const edit_widget *w,cp_rect inner,edit_line l,bool wrap){
    return line_origin_x_at(inner,l,wrap,w->scroll_x);
}
static bool line_add(edit_widget *w,size_t start,size_t end,size_t after,float width,bool rtl){
    if(w->line_count==w->line_capacity){size_t cap=w->line_capacity?w->line_capacity*2:8;if(cap>SIZE_MAX/sizeof(edit_line))return false;edit_line *p=realloc(w->lines,cap*sizeof *p);if(!p)return false;w->lines=p;w->line_capacity=cap;}
    w->lines[w->line_count++]=(edit_line){start,end,after,width,rtl};return true;
}
static char *segment(edit_widget *w,const char *text,size_t from,size_t to){
    size_t n=to-from;if(n==SIZE_MAX||!ensure_text(&w->scratch,&w->scratch_capacity,n+1))return NULL;memcpy(w->scratch,text+from,n);w->scratch[n]=0;return w->scratch;
}
static float measure(cp_ui *u,edit_widget *w,const char *text,size_t from,size_t to){
    char *s=segment(w,text,from,to);if(!s)return 0;return u->text_backend?u->text_backend(u->text_user,u->canvas,(cp_rect){0,0,100000,u->theme.font_size*1.5f},s,u->theme.font_size,u->theme.text,false):(float)(to-from)*8;
}
static bool layout(cp_ui *u,edit_widget *w,const char *text,size_t length,float width,bool multiline,bool wrap,bool masked){
    w->line_count=0;
    if(!multiline){bool para_rtl=!masked&&cp_text_paragraph_rtl(text,length,0);return line_add(w,0,length,length,measure(u,w,text,0,length),para_rtl);}
    size_t start=0;
    do{
        size_t hard=start;while(hard<length&&text[hard]!='\n'&&text[hard]!='\r')hard++;
        size_t after=hard;if(after<length){if(text[after]=='\r'&&after+1<length&&text[after+1]=='\n')after+=2;else after++;}
        bool para_rtl=!masked&&cp_text_paragraph_rtl(text,length,start);
        if(start==hard){if(!line_add(w,start,hard,after,0,para_rtl))return false;}
        else while(start<hard){
            size_t end=hard;
            if(wrap){
                size_t best=start,next=start;
                while(next<hard){size_t candidate=cp_line_break_next_for(u,text,hard,next);if(candidate<=next)candidate=cp_grapheme_next(text,hard,next);
                    float measured=measure(u,w,text,start,candidate);
                    if(measured>width){
                        if(best==start){size_t at=start;while(at<hard){size_t to=cp_grapheme_next(text,hard,at);if(to<=at)break;if(at>start&&measure(u,w,text,start,to)>width)break;at=to;}best=at>start?at:cp_grapheme_next(text,hard,start);}break;
                    }best=candidate;next=candidate;
                }end=best>start?best:cp_grapheme_next(text,hard,start);
            }
            if(!line_add(w,start,end,end==hard?after:end,measure(u,w,text,start,end),para_rtl))return false;start=end;
        }
        if(after==length){if(hard<length&&!line_add(w,length,length,length,0,false))return false;break;}start=after;
    }while(start<=length);
    return true;
}
static size_t line_at(const edit_widget *w,size_t byte){
    for(size_t i=0;i<w->line_count;i++)if(byte<w->lines[i].after||i+1==w->line_count)return i;return 0;
}
static float caret_x(cp_ui *u,edit_widget *w,char *line,size_t byte){
    if(u->text_caret_side)return u->text_caret_side(u->text_user,u->canvas,line,(cp_text_position){byte,cp_editor_position(w->editor).before},u->theme.font_size);
    if(u->text_caret)return u->text_caret(u->text_user,u->canvas,line,byte,u->theme.font_size);
    size_t n=strlen(line);if(byte>n)byte=n;char save=line[byte];line[byte]=0;
    float x=u->text_backend?u->text_backend(u->text_user,u->canvas,(cp_rect){0,0,100000,u->theme.font_size*1.5f},line,u->theme.font_size,u->theme.text,false):(float)byte*8;
    line[byte]=save;(void)w;return x;
}
static size_t hit(cp_ui *u,edit_widget *w,char *line,float x){
    if(u->text_hit)return u->text_hit(u->text_user,u->canvas,line,x,u->theme.font_size);
    size_t n=strlen(line),best=0;float distance=INFINITY;
    for(size_t i=0;;){float d=fabsf(caret_x(u,w,line,i)-x);if(d<distance){distance=d;best=i;}if(i==n)break;size_t next=cp_grapheme_next(line,n,i);if(next<=i)break;i=next;}return best;
}
static cp_text_position hit_position(cp_ui *u,edit_widget *w,char *line,float x){return u->text_hit_side?u->text_hit_side(u->text_user,u->canvas,line,x,u->theme.font_size):(cp_text_position){hit(u,w,line,x),true};}
static bool insert_text(cp_editor *editor,const char *text,bool multiline,cp_edit_options options,bool assign){
    size_t n=strlen(text);if(!cp_utf8_valid(text,n))return false;char local[512],*s=n<sizeof local?local:malloc(n+1);if(!s)return false;size_t out=0;
    for(size_t i=0;i<n;i++){if(text[i]=='\r'){if(i+1<n&&text[i+1]=='\n')i++;s[out++]=multiline?'\n':' ';}else s[out++]=text[i]=='\n'&&!multiline?' ':text[i];}s[out]=0;
    bool changed=false;if(assign){if(options.has_max_length){size_t count=0,end=0;while(end<out&&count<options.max_length){end++;while(end<out&&((unsigned char)s[end]&0xc0)==0x80)end++;count++;}s[end]=0;}
        if(strcmp(s,cp_editor_text(editor))){cp_editor_select_all(editor);changed=cp_editor_insert(editor,s);}
    }else if(*s)changed=options.has_max_length?cp_editor_insert_limited(editor,s,options.max_length):cp_editor_insert(editor,s);
    if(s!=local)free(s);return changed;
}
/* Native adapters provide ordered physical key events independently of committed
 * UTF-8. As in CPUI Editor::keys, committed text is inserted before this list.
 * Raw key/text interleaving is the native adapter's responsibility. */
static cp_input edit_key_input(cp_key_event event){cp_input in={0};in.ctrl=(event.mods&CP_MOD_CTRL)!=0;in.shift=(event.mods&CP_MOD_SHIFT)!=0;in.alt=(event.mods&CP_MOD_ALT)!=0;in.cmd=(event.mods&CP_MOD_CMD)!=0;
    switch(event.key){case CP_KEY_BACKSPACE:in.backspace=true;break;case CP_KEY_DELETE:in.delete_key=true;break;case CP_KEY_LEFT:in.left=true;break;case CP_KEY_RIGHT:in.right=true;break;case CP_KEY_UP:in.up=true;break;case CP_KEY_DOWN:in.down_key=true;break;case CP_KEY_HOME:in.home=true;break;case CP_KEY_END:in.end=true;break;case CP_KEY_ENTER:in.enter=true;break;case CP_KEY_ESCAPE:in.escape=true;break;default:break;}
    if(in.ctrl&&!in.alt&&!in.cmd){uint32_t key=event.key;if(key>='A'&&key<='Z')key+='a'-'A';if(key=='a')in.select_all=true;else if(key=='c')in.copy=true;else if(key=='x')in.cut=true;else if(key=='v')in.paste=true;else if(key=='z'){if(in.shift)in.redo=true;else in.undo=true;}else if(key=='y')in.redo=true;}return in;
}
static float auto_grow_height(cp_rect base,size_t line_count,float line_height,cp_edit_options options){
    if(!options.multiline||!options.max_rows)return base.h;
    size_t rows=line_count?line_count:1;
    if(rows>options.max_rows)rows=options.max_rows;
    return fmaxf(base.h,(float)rows*line_height+8.0f);
}
float cp_text_input_height(cp_ui *u,cp_rect rect,const char *utf8,cp_edit_options options){
    if(!isfinite(rect.h)||rect.h<=0.0f)return 0.0f;
    if(!u||!isfinite(rect.w)||rect.w<=0.0f||!options.multiline||options.password||!options.max_rows)return rect.h;
    const char *s=utf8?utf8:"";size_t n=strlen(s);
    if(!cp_utf8_valid(s,n))return rect.h;
    cp_font_desc saved_font=u->font;
    if(options.mono)cp_set_font(u,"Consolas",saved_font.weight,saved_font.italic);
    float hpad=edit_hpad(u,options),inner_w=fmaxf(rect.w-2.0f*hpad,1.0f);
    edit_widget tmp={0};
    layout(u,&tmp,s,n,inner_w,true,options.wrap,false);
    float line_height=fmaxf(u->theme.font_size*1.5f,1.0f);
    float h=auto_grow_height(rect,tmp.line_count,line_height,options);
    free(tmp.lines);free(tmp.scratch);
    if(options.mono)cp_set_font(u,saved_font.family,saved_font.weight,saved_font.italic);
    return h;
}
static bool text_input_impl(cp_ui *u,uint64_t id,cp_rect rect,char *buffer,size_t capacity,cp_edit_options options){
    cp_rect orig_rect=rect;
    if(!buffer||!capacity||!isfinite(rect.w)||!isfinite(rect.h)||rect.w<=0||rect.h<=0)return false;
    size_t length=0;while(length<capacity&&buffer[length])length++;if(length==capacity||!cp_utf8_valid(buffer,length))return false;
    edit_widget *w=cp_local(u,sub(id,UINT64_C(0x656469746f72)),sizeof *w,NULL,drop,NULL);if(!w)return false;
    if(!w->editor||w->capacity!=capacity){cp_editor *next=cp_editor_create(buffer,capacity);if(!next){u->failed=true;return false;}cp_editor_destroy(w->editor);w->editor=next;w->capacity=capacity;w->revision=0;}
    else if(strcmp(buffer,cp_editor_text(w->editor))&&!cp_editor_reset(w->editor,buffer)){u->failed=true;return false;}
    if(options.select_all)cp_editor_select_all(w->editor);
    if(options.autofocus&&!u->disabled&&(!u->modal_id||u->popup_scope==u->modal_id)&&(w->last_frame==0||w->last_frame+1!=u->frame)){u->focus=cp_ui_id(u,id);u->focus_seen=true;u->focus_next=false;}
    w->last_frame=u->frame;
    if(options.password){options.multiline=false;options.wrap=false;}
    float line_height=fmaxf(u->theme.font_size*1.5f,1.0f);
    bool masked=options.password&&!w->revealed;
    float pre_hpad=edit_hpad(u,options);
    if(options.multiline){
        const char *pre_text=cp_editor_text(w->editor);size_t pre_n=cp_editor_length(w->editor);
        float pre_w=fmaxf(orig_rect.w-2.0f*pre_hpad,1.0f);
        bool pre_rebuild=w->backend_revision!=u->text_revision||w->dictionary!=u->word_break||w->revision!=cp_editor_revision(w->editor)||w->layout_width!=pre_w||w->layout_size!=u->theme.font_size||w->layout_font.weight!=u->font.weight||w->layout_font.italic!=u->font.italic||strcmp(w->layout_font.family,u->font.family)||w->wrapped!=options.wrap||w->password!=false;
        if(pre_rebuild){
            if(!layout(u,w,pre_text,pre_n,pre_w,true,options.wrap,false)){u->failed=true;return false;}
            w->backend_revision=u->text_revision;w->dictionary=u->word_break;w->revision=cp_editor_revision(w->editor);w->layout_width=pre_w;w->layout_size=u->theme.font_size;w->layout_font=u->font;w->wrapped=options.wrap;w->password=false;
        }
        rect.h=auto_grow_height(orig_rect,w->line_count,line_height,options);
    }
    bool revealable=false,clearable=false;const cp_icon *leading=NULL,*trailing=NULL;float leading_space=0,trailing_space=0,button=0,reserved=0;cp_rect control={0};
    edit_layout_metrics(u,rect,options,length,&revealable,&clearable,&leading,&trailing,&leading_space,&trailing_space,&button,&reserved,&control);
    if(!revealable)w->revealed=false;
    cp_response bar_res={0};bool bar_responded=false;cp_rect control_hit=control;
    if(options.multiline){
        float est_ih=fmaxf(rect.h-8.0f,1.0f);
        if(w->line_count>0&&(float)w->line_count*line_height>est_ih){
            const float BAR_W=14.0f;
            cp_rect bar_edge={rect.x+rect.w-BAR_W,rect.y,BAR_W,rect.h};
            bar_res=cp_respond_ex(u,sub(id,0x657363726f6c6c),bar_edge,false);
            bar_responded=true;
            control_hit.w=fmaxf(control.w-BAR_W,1.0f);
        }
    }
    cp_response response=cp_respond(u,id,control_hit);response.rect=control;
    if(leading&&u->input.pressed&&u->active==response.id&&cp_hit(u,(cp_rect){rect.x,rect.y,edit_hpad(u,options)+leading_space,rect.h})){u->active=0;u->focus=response.id;u->focus_seen=true;u->focus_claimed=true;response.focused=true;}
    bool changed=false,adornment_clicked=false;
    masked=options.password&&!w->revealed;
    {
        unsigned command=cp_edit_touch_command(u,response.id);
        if(command==4)cp_editor_select_all(w->editor);
#ifdef _WIN32
        if((command==1||command==2)&&!masked){size_t bytes=cp_editor_selection(w->editor,NULL,0);char *selection=malloc(bytes);if(selection){cp_editor_selection(w->editor,selection,bytes);bool copied=bytes>1&&cp_clipboard_set(selection);free(selection);if(copied&&command==1&&!options.readonly)changed|=cp_editor_delete(w->editor,-1,false);}}
        if(command==3&&!options.readonly){char *paste=cp_clipboard_get();if(paste){changed|=insert_text(w->editor,paste,options.multiline,options,false);cp_string_free(paste);}}
#endif
        if(u->disabled||u->input.text[0]||u->input.backspace||u->input.delete_key||u->input.escape)cp_edit_touch_close(u,response.id);
    }
    cp_rect clear_rect={0},reveal_rect={0};cp_response clear_res={0},reveal_res={0};
    float button_x=rect.x+rect.w-reserved;
    if(clearable){clear_rect=(cp_rect){button_x,rect.y+2,button,rect.h-4};clear_res=cp_respond(u,sub(id,0x636c656172),clear_rect);button_x+=button;
        if(clear_res.clicked){cp_editor_select_all(w->editor);changed=cp_editor_delete(w->editor,-1,false);adornment_clicked=true;}}
    if(revealable){reveal_rect=(cp_rect){button_x,rect.y+2,button,rect.h-4};reveal_res=cp_respond(u,sub(id,0x72657665616c),reveal_rect);
        if(reveal_res.clicked){w->revealed=!w->revealed;adornment_clicked=true;u->repaint=true;}}
    if(trailing){cp_rect icon_rect={rect.x+rect.w-trailing_space-edit_hpad(u,options)*0.5f,rect.y,trailing_space+edit_hpad(u,options)*0.5f,rect.h};if(u->input.pressed&&!u->input_used&&cp_hit(u,icon_rect)){u->input_used=true;adornment_clicked=true;}}
    if(adornment_clicked){u->focus=response.id;u->focus_seen=true;u->focus_claimed=true;response.focused=true;}
    masked=options.password&&!w->revealed;
    float hpad=edit_hpad(u,options);
    cp_rect inner={rect.x+hpad+leading_space,rect.y+4,fmaxf(control.w-2*hpad-leading_space,1),fmaxf(rect.h-8,1)};
    const char *text=cp_editor_text(w->editor);size_t n=cp_editor_length(w->editor);
    if(masked&&!build_password_mask(w,text,n)){u->failed=true;return false;}
    const char *display=masked?w->mask:text;size_t display_length=masked?strlen(display):n;
    bool rebuild=w->backend_revision!=u->text_revision||w->dictionary!=u->word_break||w->revision!=cp_editor_revision(w->editor)||w->layout_width!=inner.w||w->layout_size!=u->theme.font_size||w->layout_font.weight!=u->font.weight||w->layout_font.italic!=u->font.italic||strcmp(w->layout_font.family,u->font.family)||w->wrapped!=(options.wrap&&options.multiline)||w->password!=masked;
    if(rebuild){if(!layout(u,w,display,display_length,inner.w,options.multiline,options.wrap,masked)){u->failed=true;return false;}w->backend_revision=u->text_revision;w->dictionary=u->word_break;w->revision=cp_editor_revision(w->editor);w->layout_width=inner.w;w->layout_size=u->theme.font_size;w->layout_font=u->font;w->wrapped=options.wrap&&options.multiline;w->password=masked;}
    rect.h=auto_grow_height(orig_rect,w->line_count,line_height,options);control.h=rect.h;response.rect.h=rect.h;inner.h=fmaxf(rect.h-8.0f,1.0f);
    size_t caret=cp_editor_caret(w->editor),anchor=cp_editor_anchor(w->editor);
    if(!options.readonly&&!u->disabled&&u->input.access_setvalue==response.id){changed|=insert_text(w->editor,u->input.access_text,options.multiline,options,true);}
    cp_input keyboard_input=u->input;size_t queued_keys=mini(keyboard_input.key_count,sizeof keyboard_input.keys/sizeof *keyboard_input.keys);
    bool keyboard_active=response.focused&&!adornment_clicked;
    if(keyboard_active&&queued_keys&&!options.readonly&&keyboard_input.text[0]){bool inserted=insert_text(w->editor,keyboard_input.text,options.multiline,options,false);changed|=inserted;if(inserted)w->vertical=false;}
    for(size_t key_index=0;keyboard_active&&key_index<(queued_keys?queued_keys:1);key_index++){
        uint64_t command_revision=cp_editor_revision(w->editor);
        if(queued_keys){u->input=edit_key_input(keyboard_input.keys[key_index]);text=cp_editor_text(w->editor);n=cp_editor_length(w->editor);
            if(masked&&!build_password_mask(w,text,n)){u->failed=true;u->input=keyboard_input;return false;}
            display=masked?w->mask:text;display_length=masked?strlen(display):n;
            if(w->revision!=cp_editor_revision(w->editor)){if(!layout(u,w,display,display_length,inner.w,options.multiline,options.wrap,masked)){u->failed=true;u->input=keyboard_input;return false;}w->revision=cp_editor_revision(w->editor);}
        }

        if(u->input.select_all)cp_editor_select_all(w->editor);
        if(u->input.left||u->input.right){
            int direction=u->input.left?-1:1;bool handled=false;
            if(!masked&&!u->input.ctrl&&!u->input.shift&&u->text_caret_side&&cp_editor_caret(w->editor)!=cp_editor_anchor(w->editor)){
                size_t a=mini(cp_editor_caret(w->editor),cp_editor_anchor(w->editor)),b=maxi(cp_editor_caret(w->editor),cp_editor_anchor(w->editor)),la=line_at(w,a),lb=line_at(w,b);edit_line first=w->lines[la],last=w->lines[lb];char *s=segment(w,display,first.start,first.end);float x0=u->text_caret_side(u->text_user,u->canvas,s,(cp_text_position){a-first.start,false},u->theme.font_size);s=segment(w,display,last.start,last.end);float x1=u->text_caret_side(u->text_user,u->canvas,s,(cp_text_position){b-last.start,true},u->theme.font_size);bool left_start=la==lb?x0<=x1:!cp_text_paragraph_rtl(text,n,a);cp_text_position pos=left_start==(direction<0)?(cp_text_position){a,false}:(cp_text_position){b,true};cp_editor_select_side(w->editor,pos.byte,pos);handled=true;
            }
            if(!handled&&u->text_move_side&&!masked&&(u->input.ctrl||u->input.shift||cp_editor_caret(w->editor)==cp_editor_anchor(w->editor))){
                cp_text_position from=cp_editor_position(w->editor);size_t row=line_at(w,from.byte);edit_line l=w->lines[row];char *s=segment(w,display,l.start,l.end);from.byte=mini(from.byte,l.end)-l.start;
                if(s){cp_text_position next=u->text_move_side(u->text_user,u->canvas,s,from,direction,u->input.ctrl,u->theme.font_size);if(next.byte!=SIZE_MAX){next.byte+=l.start;cp_editor_select_side(w->editor,u->input.shift?cp_editor_anchor(w->editor):next.byte,next);handled=true;}else if(u->text_caret&&u->text_caret(u->text_user,u->canvas,s,0,u->theme.font_size)>u->text_caret(u->text_user,u->canvas,s,l.end-l.start,u->theme.font_size))direction=-direction;}
            }
            if(!handled&&!u->text_move_side&&u->text_move&&!masked&&(u->input.shift||cp_editor_caret(w->editor)==cp_editor_anchor(w->editor))){
                size_t at=cp_editor_caret(w->editor),line_index=line_at(w,at);edit_line l=w->lines[line_index];char *s=segment(w,display,l.start,l.end);
                if(s){size_t next=u->text_move(u->text_user,u->canvas,s,mini(at,l.end)-l.start,direction,u->input.ctrl,u->theme.font_size);
                    if(next!=SIZE_MAX){next+=l.start;cp_editor_select(w->editor,u->input.shift?cp_editor_anchor(w->editor):next,next);handled=true;}
                    else if(u->text_caret&&u->text_caret(u->text_user,u->canvas,s,0,u->theme.font_size)>u->text_caret(u->text_user,u->canvas,s,l.end-l.start,u->theme.font_size))direction=-direction;
                }
            }
            if(!handled){if(masked&&u->input.ctrl){size_t next=direction<0?0:cp_editor_length(w->editor);cp_editor_select(w->editor,u->input.shift?cp_editor_anchor(w->editor):next,next);}else cp_editor_move(w->editor,direction,u->input.ctrl,u->input.shift);}
        }
        if((u->input.home||u->input.end)&&options.multiline&&!masked&&!u->input.ctrl){size_t at=cp_editor_caret(w->editor);edit_line l=w->lines[line_at(w,at)];size_t target=u->input.end?l.end:l.start;cp_editor_select(w->editor,u->input.shift?cp_editor_anchor(w->editor):target,target);}
        else{if(u->input.home)cp_editor_home(w->editor,false,u->input.ctrl,u->input.shift);if(u->input.end)cp_editor_home(w->editor,true,u->input.ctrl,u->input.shift);}
        if(u->input.left||u->input.right||u->input.home||u->input.end)w->vertical=false;
        if(!options.readonly){
            if(u->input.undo)changed|=cp_editor_undo(w->editor);if(u->input.redo)changed|=cp_editor_redo(w->editor);
            if(u->input.backspace)changed|=cp_editor_delete(w->editor,-1,u->input.ctrl);
            if(u->input.delete_key)changed|=cp_editor_delete(w->editor,1,u->input.ctrl);
            if(u->input.text[0])changed|=insert_text(w->editor,u->input.text,options.multiline,options,false);
            if(options.multiline&&u->input.enter&&!u->input.ctrl)changed|=insert_text(w->editor,"\n",true,options,false);
        }
#ifdef _WIN32
        if(!masked&&(u->input.copy||u->input.cut)){
            size_t bytes=cp_editor_selection(w->editor,NULL,0);char *selection=malloc(bytes);
            if(selection){cp_editor_selection(w->editor,selection,bytes);bool copied=bytes>1&&cp_clipboard_set(selection);free(selection);if(copied&&u->input.cut&&!options.readonly)changed|=cp_editor_delete(w->editor,-1,false);}
        }
        if(u->input.paste&&!options.readonly){char *paste=cp_clipboard_get();if(paste){changed|=insert_text(w->editor,paste,options.multiline,options,false);cp_string_free(paste);}}
#endif
    
        if(queued_keys&&cp_editor_revision(w->editor)!=command_revision)w->vertical=false;
        if(queued_keys&&(u->input.up||u->input.down_key)){
            if(!options.multiline)cp_editor_home(w->editor,u->input.down_key,true,u->input.shift);
            else{caret=cp_editor_caret(w->editor);anchor=cp_editor_anchor(w->editor);size_t visual_caret=caret,visual_anchor=anchor,current=line_at(w,caret);

        edit_line l=w->lines[current];char *s=segment(w,display,l.start,l.end);if(!s){u->failed=true;u->input=keyboard_input;return false;}
        if(!w->vertical)w->preferred_x=(line_origin_x(w,inner,l,options.wrap)-inner.x)+caret_x(u,w,s,mini(visual_caret,l.end)-l.start);w->vertical=true;
        size_t target=current;if(u->input.up&&target>0)target--;if(u->input.down_key&&target+1<w->line_count)target++;
        edit_line t=w->lines[target];s=segment(w,display,t.start,t.end);if(!s){u->failed=true;u->input=keyboard_input;return false;}
        cp_text_position target_position=hit_position(u,w,s,w->preferred_x-(line_origin_x(w,inner,t,options.wrap)-inner.x));target_position.byte+=t.start;if(u->input.up&&current==0)target_position=(cp_text_position){0,true};else if(u->input.down_key&&current+1==w->line_count)target_position=(cp_text_position){n,true};cp_editor_select_side(w->editor,u->input.shift?anchor:target_position.byte,target_position);caret=visual_caret=cp_editor_caret(w->editor);visual_anchor=cp_editor_anchor(w->editor);current=line_at(w,visual_caret);
    
            }
        }
        if(queued_keys&&u->input.escape&&!w->menu_open){u->focus=0;response.focused=false;}
    }
    u->input=keyboard_input;
    if(!queued_keys&&response.focused&&u->input.escape&&!w->menu_open){u->focus=0;response.focused=false;}
    caret=cp_editor_caret(w->editor);anchor=cp_editor_anchor(w->editor);size_t visual_caret=caret,visual_anchor=anchor;
    if(masked){visual_caret=mask_offset_for_byte(text,n,caret);visual_anchor=mask_offset_for_byte(text,n,anchor);}
    size_t current=line_at(w,visual_caret);
    if(!changed){
        if(!queued_keys&&response.focused&&(u->input.up||u->input.down_key)&&options.multiline){
            edit_line l=w->lines[current];char *s=segment(w,display,l.start,l.end);if(!s){u->failed=true;return false;}
            if(!w->vertical)w->preferred_x=(line_origin_x(w,inner,l,options.wrap)-inner.x)+caret_x(u,w,s,mini(visual_caret,l.end)-l.start);w->vertical=true;
            size_t target=current;if(u->input.up&&target>0)target--;if(u->input.down_key&&target+1<w->line_count)target++;
            edit_line t=w->lines[target];s=segment(w,display,t.start,t.end);if(!s){u->failed=true;return false;}
            cp_text_position target_position=hit_position(u,w,s,w->preferred_x-(line_origin_x(w,inner,t,options.wrap)-inner.x));target_position.byte+=t.start;if(u->input.up&&current==0)target_position=(cp_text_position){0,true};else if(u->input.down_key&&current+1==w->line_count)target_position=(cp_text_position){n,true};cp_editor_select_side(w->editor,u->input.shift?anchor:target_position.byte,target_position);caret=visual_caret=cp_editor_caret(w->editor);visual_anchor=cp_editor_anchor(w->editor);current=line_at(w,visual_caret);
        }
        if(u->input.touch_long_pressed&&!u->input_used&&!u->disabled&&(!u->modal_id||u->popup_scope==u->modal_id)&&cp_hit(u,inner)){
            float y=options.multiline?u->input.mouse_y-inner.y+w->scroll_y:0;size_t row=y<=0?0:(size_t)(y/line_height);if(row>=w->line_count)row=w->line_count-1;edit_line l=w->lines[row];char *s=segment(w,display,l.start,l.end);if(s){u->input_used=true;u->input.secondary_pressed=u->input.secondary_released=false;size_t at=l.start+hit_position(u,w,s,u->input.mouse_x-line_origin_x(w,inner,l,options.wrap)).byte;if(masked)at=text_byte_for_mask_offset(text,n,at);cp_editor_select_word(w->editor,at,masked);cp_edit_touch_open(u,response.id);u->focus=response.id;u->focus_seen=response.focused=true;u->repaint=true;w->vertical=false;caret=cp_editor_caret(w->editor);anchor=cp_editor_anchor(w->editor);visual_caret=masked?mask_offset_for_byte(text,n,caret):caret;visual_anchor=masked?mask_offset_for_byte(text,n,anchor):anchor;current=line_at(w,visual_caret);}
        }
        {unsigned end;float x,y;if(cp_edit_touch_drag(u,response.id,&end,&x,&y)){float local_y=options.multiline?y-inner.y+w->scroll_y:0;size_t row=local_y<=0?0:(size_t)(local_y/line_height);if(row>=w->line_count)row=w->line_count-1;edit_line l=w->lines[row];char *s=segment(w,display,l.start,l.end);if(s){size_t at=l.start+hit_position(u,w,s,x-line_origin_x(w,inner,l,options.wrap)).byte;if(masked)at=text_byte_for_mask_offset(text,n,at);size_t lo=mini(cp_editor_anchor(w->editor),cp_editor_caret(w->editor)),hi=maxi(cp_editor_anchor(w->editor),cp_editor_caret(w->editor));if((end==0&&at<hi)||(end==1&&at>lo)){cp_editor_select(w->editor,end==0?hi:lo,at);caret=cp_editor_caret(w->editor);anchor=cp_editor_anchor(w->editor);visual_caret=masked?mask_offset_for_byte(text,n,caret):caret;visual_anchor=masked?mask_offset_for_byte(text,n,anchor):anchor;current=line_at(w,visual_caret);u->repaint=true;}}}}
        if(u->input.pressed&&u->active==response.id){w->press_x=u->input.mouse_x;w->press_y=u->input.mouse_y;}
        if(!options.select_all&&(!bar_responded||(!bar_res.pressed&&u->active!=bar_res.id))&&!u->input.cancel&&u->active==response.id&&(u->input.pressed||(u->input.down&&(u->input.mouse_x!=w->press_x||u->input.mouse_y!=w->press_y)))){
            float local_y=options.multiline?u->input.mouse_y-inner.y+w->scroll_y:0;size_t row=local_y<=0?0:(size_t)(local_y/line_height);if(row>=w->line_count)row=w->line_count-1;
            edit_line l=w->lines[row];char *s=segment(w,display,l.start,l.end);if(!s)return false;
            cp_text_position pointer_position=hit_position(u,w,s,u->input.mouse_x-line_origin_x(w,inner,l,options.wrap));size_t at=l.start+pointer_position.byte;
            if(masked)at=text_byte_for_mask_offset(text,n,at);
            if(u->input.pressed&&u->input.clicks>=3)cp_editor_select_all(w->editor);
            else if(u->input.pressed&&u->input.clicks==2)cp_editor_select_word(w->editor,at,masked);
            else cp_editor_select_side(w->editor,u->input.pressed&&!u->input.shift?at:cp_editor_anchor(w->editor),(cp_text_position){at,masked?true:pointer_position.before});w->vertical=false;
            caret=cp_editor_caret(w->editor);anchor=cp_editor_anchor(w->editor);visual_caret=masked?mask_offset_for_byte(text,n,caret):caret;visual_anchor=masked?mask_offset_for_byte(text,n,anchor):anchor;
            current=line_at(w,visual_caret);
        }
    }else{
        text=cp_editor_text(w->editor);n=cp_editor_length(w->editor);
        memcpy(buffer,text,n+1);length=n;u->repaint=true;
        bool prev_clearable=clearable;
        edit_layout_metrics(u,rect,options,length,&revealable,&clearable,&leading,&trailing,&leading_space,&trailing_space,&button,&reserved,&control);
        response.rect=control;
        if(clearable!=prev_clearable){
            float bx=rect.x+rect.w-reserved;
            if(clearable){clear_rect=(cp_rect){bx,rect.y+2,button,rect.h-4};clear_res=(cp_response){.id=cp_ui_id(u,sub(id,0x636c656172)),.rect=clear_rect,.hovered=cp_hit(u,clear_rect),.focused=!u->disabled&&u->focus==cp_ui_id(u,sub(id,0x636c656172))};bx+=button;}
            if(revealable){reveal_rect=(cp_rect){bx,rect.y+2,button,rect.h-4};reveal_res.rect=reveal_rect;}
        }
        hpad=edit_hpad(u,options);
        inner=(cp_rect){rect.x+hpad+leading_space,rect.y+4,fmaxf(control.w-2*hpad-leading_space,1),fmaxf(rect.h-8,1)};
        if(masked&&!build_password_mask(w,text,n)){u->failed=true;return false;}
        display=masked?w->mask:text;display_length=masked?strlen(display):n;
        if(w->revision!=cp_editor_revision(w->editor)||w->layout_width!=inner.w||w->password!=masked){
            if(!layout(u,w,display,display_length,inner.w,options.multiline,options.wrap,masked)){u->failed=true;return false;}
            w->revision=cp_editor_revision(w->editor);w->layout_width=inner.w;w->password=masked;
        }
        rect.h=auto_grow_height(orig_rect,w->line_count,line_height,options);control.h=rect.h;response.rect.h=rect.h;inner.h=fmaxf(rect.h-8.0f,1.0f);
        caret=cp_editor_caret(w->editor);anchor=cp_editor_anchor(w->editor);
        visual_caret=masked?mask_offset_for_byte(text,n,caret):caret;
        visual_anchor=masked?mask_offset_for_byte(text,n,anchor):anchor;
        current=line_at(w,visual_caret);
    }
    if(!options.bare)cp_control_box(u,response,rect);
    if(response.hovered||response.pressed)u->cursor=CP_CURSOR_TEXT;
    float icon_sz=u->theme.font_size+2.0f;
    if(leading)cp_icon_draw_snapped(u->canvas,leading,(cp_rect){rect.x+hpad,rect.y+(rect.h-icon_sz)*.5f,icon_sz,icon_sz},u->theme.muted);
    if(clearable){adornment_draw(u,sub(id,0x636c656172),clear_res,clear_rect,u->locale.clear,"Close",false);cp_tooltip(u,sub(id,0x65636c74),clear_rect,u->locale.clear,0.5f);}
    if(revealable){adornment_draw(u,sub(id,0x72657665616c),reveal_res,reveal_rect,w->revealed?u->locale.hide_password:u->locale.show_password,w->revealed?"EyeOff":"Eye",w->revealed);cp_tooltip(u,sub(id,0x65727674),reveal_rect,w->revealed?u->locale.hide_password:u->locale.show_password,0.5f);}
    if(trailing)cp_icon_draw_snapped(u->canvas,trailing,(cp_rect){rect.x+rect.w-hpad-icon_sz,rect.y+(rect.h-icon_sz)*.5f,icon_sz,icon_sz},u->theme.muted);
    cp_access_put(u,id,CP_ACCESS_EDIT,rect,options.placeholder?options.placeholder:options.multiline?"Text area":"Text input",options.password?"":buffer,0,0,0,(options.readonly?CP_ACCESS_READONLY:0)|(options.password?CP_ACCESS_PASSWORD:0));
    cp_access_set_details(u,cp_ui_id(u,id),(cp_access_details){.placeholder=options.placeholder});
    bool has_comp=response.focused&&!options.readonly&&u->input.composition_active&&u->input.composition[0];
    float comp_w=has_comp?measure(u,w,u->input.composition,0,strlen(u->input.composition)):0.0f;
    edit_line caret_line=w->lines[current];char *caret_text=segment(w,display,caret_line.start,caret_line.end);if(!caret_text){u->failed=true;return false;}
    float cx=caret_x(u,w,caret_text,mini(visual_caret,caret_line.end)-caret_line.start);
    bool caret_moved=changed||caret!=w->last_caret;
    w->last_caret=caret;
    if(response.focused&&(caret_moved||has_comp||!options.multiline)){
        if(!options.wrap){
            float caret_vis_x=cx+comp_w,prev_sx=w->scroll_x;
            if(!options.multiline&&caret_line.rtl&&caret_line.width<inner.w)w->scroll_x=0;
            else{if(caret_vis_x-w->scroll_x>inner.w-2)w->scroll_x=caret_vis_x-inner.w+2;if(caret_vis_x<w->scroll_x)w->scroll_x=caret_vis_x;w->scroll_x=fmaxf(w->scroll_x,0);}
            if(w->scroll_x!=prev_sx)cp_wheel_glide_settle(&w->glide_x);
        }else{w->scroll_x=0;cp_wheel_glide_settle(&w->glide_x);}
        float y=(float)current*line_height,prev_sy=w->scroll_y;if(y<w->scroll_y)w->scroll_y=y;if(y+line_height>w->scroll_y+inner.h)w->scroll_y=y+line_height-inner.h;w->scroll_y=fmaxf(w->scroll_y,0);
        if(w->scroll_y!=prev_sy)cp_wheel_glide_settle(&w->glide_y);
    }
    if(cp_wheel_should_settle(u)){cp_wheel_glide_settle(&w->glide_y);cp_wheel_glide_settle(&w->glide_x);}
    if(options.multiline&&!options.wrap){
        float max_line_w=0.0f;
        for(size_t i=0;i<w->line_count;i++)if(w->lines[i].width>max_line_w)max_line_w=w->lines[i].width;
        float max_sx=fmaxf(max_line_w+comp_w-inner.w+4.0f,0.0f);
        if(cp_hit(u,inner)){
            float hw=u->input.wheel_x!=0.0f?u->input.wheel_x:(u->input.shift&&u->input.wheel!=0.0f?u->input.wheel:0.0f);
            bool from_x=u->input.wheel_x!=0.0f;
            if(hw!=0.0f){
                float step_px=cp_wheel_step_px(u,inner.w,true,true),delta=-hw*step_px;
                if(cp_wheel_is_notch(hw)&&u->theme.motion>0.0f){
                    if((delta<0.0f&&w->scroll_x>0.0f)||(delta>0.0f&&w->scroll_x<max_sx)||w->glide_x.active){
                        cp_wheel_glide_notch(&w->glide_x,delta,u->input.wheel_time,u->time,u->dt);
                        if(from_x)u->input.wheel_x=0.0f;else u->input.wheel=0.0f;
                        u->repaint=true;
                    }
                }else{
                    cp_wheel_glide_settle(&w->glide_x);
                    float next=fminf(max_sx,fmaxf(0.0f,w->scroll_x+delta));
                    if(next!=w->scroll_x){w->scroll_x=next;if(from_x)u->input.wheel_x=0.0f;else u->input.wheel=0.0f;u->repaint=true;}
                }
            }
            if(u->input.scroll_px_x!=0.0f){
                cp_wheel_glide_settle(&w->glide_x);
                w->scroll_x=fminf(max_sx,fmaxf(0.0f,w->scroll_x+u->input.scroll_px_x));
                u->input.scroll_px_x=0.0f;u->repaint=true;
            }
        }
        w->scroll_x=fminf(max_sx,fmaxf(0.0f,w->scroll_x));
        cp_wheel_glide_advance(&w->glide_x,u,&w->scroll_x,max_sx);
    }
    if(options.multiline&&cp_hit(u,inner)&&u->input.wheel){
        float max_sc=fmaxf((float)w->line_count*line_height-inner.h,0);
        float step_px=u->native_window?cp_wheel_step_px(u,inner.h,false,true):(line_height*3.0f);
        float delta=-u->input.wheel*step_px;
        if(cp_wheel_is_notch(u->input.wheel)&&u->theme.motion>0.0f){
            if((delta<0.0f&&w->scroll_y>0.0f)||(delta>0.0f&&w->scroll_y<max_sc)||w->glide_y.active){
                cp_wheel_glide_notch(&w->glide_y,delta,u->input.wheel_time,u->time,u->dt);
                u->input.wheel=0;u->repaint=true;w->bar_time=u->time;w->bar_active=true;
            }
        }else{
            cp_wheel_glide_settle(&w->glide_y);
            float next=fminf(max_sc,fmaxf(w->scroll_y+delta,0.0f));
            if(next!=w->scroll_y){w->scroll_y=next;u->input.wheel=0;w->bar_time=u->time;w->bar_active=true;u->repaint=true;}
        }
    }
    if(options.multiline&&cp_hit(u,inner)&&u->input.scroll_px_y!=0.0f){
        float max_sc=fmaxf((float)w->line_count*line_height-inner.h,0.0f);
        float next=fminf(max_sc,fmaxf(w->scroll_y+u->input.scroll_px_y,0.0f));
        cp_wheel_glide_settle(&w->glide_y);
        if(next!=w->scroll_y){w->scroll_y=next;u->input.scroll_px_y=0.0f;w->bar_time=u->time;w->bar_active=true;u->repaint=true;}
    }
    if(options.multiline){
        float max_sc=fmaxf((float)w->line_count*line_height-inner.h,0);
        if(w->scroll_y>max_sc)w->scroll_y=max_sc;
        if(cp_wheel_glide_advance(&w->glide_y,u,&w->scroll_y,max_sc)){w->bar_time=u->time;w->bar_active=true;}
    }
    float total_h=(float)w->line_count*line_height;
    if(options.multiline&&total_h>inner.h){
        float max_scroll=fmaxf(total_h-inner.h,0);w->scroll_y=fminf(max_scroll,fmaxf(0,w->scroll_y));
        bool scrolled=w->glide_y.active||(w->scroll_y!=w->last_scroll_y);
        w->last_scroll_y=w->scroll_y;
        const float BAR=6.0f,BAR_WIDE=10.0f,BAR_INSET=2.0f,BAR_MIN=24.0f,HIDE_DELAY=0.6f;
        float track_len=fmaxf(rect.h-2.0f*BAR_INSET,1.0f);
        float thumb_h=fminf(track_len,fmaxf(BAR_MIN,track_len*(inner.h/total_h)));
        cp_rect edge={rect.x+rect.w-(BAR_WIDE+2.0f*BAR_INSET),rect.y,BAR_WIDE+2.0f*BAR_INSET,rect.h};
        if(!bar_responded)bar_res=cp_respond_ex(u,sub(id,0x657363726f6c6c),edge,false);
        cp_access_put(u,sub(id,0x657363726f6c6c),CP_ACCESS_SLIDER,edge,"Vertical scroll","",w->scroll_y,0,max_scroll,CP_ACCESS_DRAGGABLE);
        float start=rect.y+BAR_INSET+(track_len-thumb_h)*(max_scroll>0?w->scroll_y/max_scroll:0);
        if(u->input.pressed&&u->active==bar_res.id){w->bar_grab=(u->input.mouse_y>=start&&u->input.mouse_y<start+thumb_h)?u->input.mouse_y-start:thumb_h*0.5f;cp_wheel_glide_settle(&w->glide_y);}
        if(!u->disabled&&u->active==bar_res.id&&(u->input.down||u->input.released)&&!u->input.cancel&&track_len>thumb_h){
            w->scroll_y=fminf(max_scroll,fmaxf(0,(u->input.mouse_y-(rect.y+BAR_INSET)-w->bar_grab)/(track_len-thumb_h)*max_scroll));
            cp_wheel_glide_settle(&w->glide_y);u->repaint=true;scrolled=true;
        }
        bool over=cp_hit(u,rect)&&!u->input.touch;
        bool on_edge=!u->input.touch&&(bar_res.hovered||u->active==bar_res.id);
        if(over||u->active==bar_res.id||scrolled){w->bar_time=u->time;w->bar_active=true;}
        bool lingers=w->bar_active&&u->time>=w->bar_time&&(u->time-w->bar_time)<HIDE_DELAY;
        bool shown=over||(u->active==bar_res.id)||lingers;
        if(lingers&&!over&&u->active!=bar_res.id&&u->theme.motion>0.0f){
            float rem=HIDE_DELAY-(u->time-w->bar_time);
            if(rem>0.0f)cp_repaint_after(u,rem);
        }
        float bar_alpha=cp_animate_value(u,sub(id,UINT64_C(0x65646261)),shown?1.0f:0.0f,cp_motion_make(u->theme.motion));
        float bar_wide=cp_animate_value(u,sub(id,UINT64_C(0x65646277)),on_edge?1.0f:0.0f,cp_motion_make(u->theme.motion));
        if(bar_alpha>0.001f){
            float thick=BAR+(BAR_WIDE-BAR)*bar_wide;
            float a=(0.30f+0.20f*bar_wide)*bar_alpha;
            start=rect.y+BAR_INSET+(track_len-thumb_h)*(max_scroll>0?w->scroll_y/max_scroll:0);
            cp_rounded(u->canvas,(cp_rect){rect.x+rect.w-BAR_INSET-thick,start,thick,thumb_h},thick*0.5f,cp_control_alpha(u->theme.text,a));
        }
    }else if(!options.multiline){w->scroll_y=0;cp_wheel_glide_settle(&w->glide_y);cp_wheel_glide_settle(&w->glide_x);}
    float scale=u->canvas->scale>0.0f?u->canvas->scale:1.0f;
    float draw_sx=roundf(w->scroll_x*scale)/scale,draw_sy=roundf(w->scroll_y*scale)/scale;
    cp_irect clip=cp_clip_push(u->canvas,inner);size_t from=mini(visual_caret,visual_anchor),to=maxi(visual_caret,visual_anchor);
    uint32_t selection=u->theme.selection;
    float sel_h=options.multiline?line_height:fminf(fmaxf(u->theme.font_size*1.4f,1.0f),fmaxf(rect.h-8.0f,1.0f));
    float sel_y_off=options.multiline?0.0f:(rect.h-sel_h)*0.5f;
    for(size_t i=0;i<w->line_count;i++){
        float y=options.multiline?inner.y+(float)i*line_height-draw_sy:rect.y;
        edit_line l=w->lines[i];float lx=line_origin_x_at(inner,l,options.wrap,draw_sx);
        cp_rect line_rect={lx,y,fmaxf(inner.x+inner.w-lx,l.width+(has_comp&&i==current?comp_w:0.0f)),options.multiline?line_height:rect.h};
        if(line_rect.y+line_rect.h<inner.y||line_rect.y>inner.y+inner.h)continue;
        char *s=segment(w,display,l.start,l.end);if(!s)continue;
        if((response.focused||w->menu_open)&&from<l.end&&to>l.start){size_t a=maxi(from,l.start)-l.start,b=mini(to,l.end)-l.start;
            cp_rect sel_rect={line_rect.x,options.multiline?line_rect.y:rect.y+sel_y_off,line_rect.w,sel_h};
            if(u->text_selection)u->text_selection(u->text_user,u->canvas,sel_rect,s,a,b,u->theme.font_size,selection);
            else{float ax=caret_x(u,w,s,a),bx=caret_x(u,w,s,b);cp_fill_rect(u->canvas,(cp_rect){sel_rect.x+fminf(ax,bx),sel_rect.y,fabsf(bx-ax),sel_rect.h},selection);}}
        if(has_comp&&i==current){
            size_t c_off=mini(visual_caret,l.end)-l.start;
            if(c_off>0&&u->text_backend){
                char save=s[c_off];s[c_off]=0;
                u->text_backend(u->text_user,u->canvas,(cp_rect){lx,y,fmaxf(cx+2.0f,1.0f),line_rect.h},s,u->theme.font_size,u->theme.text,true);
                s[c_off]=save;
            }
            if(u->text_backend)u->text_backend(u->text_user,u->canvas,(cp_rect){lx+cx,y,fmaxf(comp_w+2.0f,1.0f),line_rect.h},u->input.composition,u->theme.font_size,u->theme.accent,true);
            float uy=options.multiline?y+line_height-2.0f:rect.y+sel_y_off+sel_h-1.0f;
            cp_fill_rect(u->canvas,cp_snap_rule((cp_rect){lx+cx,uy,fmaxf(comp_w,1.0f),1.0f},scale),u->theme.accent);
            if(s[c_off]&&u->text_backend){
                u->text_backend(u->text_user,u->canvas,(cp_rect){lx+cx+comp_w,y,fmaxf(line_rect.w-cx,1.0f),line_rect.h},s+c_off,u->theme.font_size,u->theme.text,true);
            }
        }else if(options.password){if(u->text_backend)u->text_backend(u->text_user,u->canvas,line_rect,s,u->theme.font_size,u->theme.text,true);}
        else cp_label(u,line_rect,s,u->theme.text);
    }
    if(!n&&!has_comp&&options.placeholder)cp_label(u,(cp_rect){inner.x,rect.y,inner.w,rect.h},options.placeholder,u->theme.muted);
    if(response.focused){
        float y=options.multiline?inner.y+(float)current*line_height-draw_sy:rect.y+sel_y_off;
        cp_rect caret_rect={line_origin_x_at(inner,caret_line,options.wrap,draw_sx)+cx+comp_w,options.multiline?y+4:y,1,options.multiline?line_height-8:sel_h};
        if(fmodf(u->time,1)<0.6f)cp_fill_rect(u->canvas,cp_snap_rule(caret_rect,u->canvas->scale),u->theme.accent);
        float phase=u->time-floorf(u->time);u->wake_after=fminf(u->wake_after,fmaxf(phase<0.6f?0.6f-phase:1-phase,0.001f));
        if(!options.readonly){u->ime_active=true;u->ime_rect=caret_rect;}
    }
    if(response.focused&&!u->disabled){cp_edit_touch_end ends[2]={0};size_t positions[2]={mini(visual_caret,visual_anchor),maxi(visual_caret,visual_anchor)};for(unsigned i=0;i<2;i++){size_t row=line_at(w,positions[i]);edit_line l=w->lines[row];char *s=segment(w,display,l.start,l.end);if(s){float x=u->text_caret_side?u->text_caret_side(u->text_user,u->canvas,s,(cp_text_position){mini(positions[i],l.end)-l.start,i!=0},u->theme.font_size):caret_x(u,w,s,mini(positions[i],l.end)-l.start);float top=options.multiline?inner.y+(float)row*line_height-w->scroll_y:rect.y;float bottom=fminf(top+(options.multiline?line_height:rect.h),inner.y+inner.h);top=fmaxf(top,inner.y);x+=line_origin_x(w,inner,l,options.wrap);ends[i]=(cp_edit_touch_end){x,top,bottom,bottom>top&&x>=inner.x&&x<=inner.x+inner.w};}}cp_edit_touch_write(u,response.id,ends[0],ends[1],options.readonly,options.password,caret==anchor);}
    u->caret_id=response.id;u->caret=cp_editor_caret(w->editor);cp_clip_pop(u->canvas,clip);
    if(!u->disabled&&!u->input.touch&&!u->input_used&&u->input.secondary_released&&cp_hit(u,control)){
        w->menu_open=true;w->menu_anchor=(cp_rect){u->input.mouse_x,u->input.mouse_y,1,1};
        u->focus=response.id;u->focus_seen=true;u->input_used=true;u->repaint=true;
    }
    if(w->menu_open){
        bool has_sel=caret!=anchor;
        cp_menu_entry entries[4]={
            {.label=u->locale.cut,.enabled=!options.readonly&&!masked&&has_sel},
            {.label=u->locale.copy,.enabled=!masked&&has_sel},
            {.label=u->locale.paste,.enabled=!options.readonly},
            {.label=u->locale.select_all,.enabled=n>0}
        };
        int chosen=cp_context_menu(u,sub(id,0x656d656e75),w->menu_anchor,entries,4,&w->menu_open);
        if(chosen>=0&&!w->menu_open)cp_context_menu(u,sub(id,0x656d656e75),w->menu_anchor,entries,4,&w->menu_open);
        bool menu_changed=false;
        if(chosen==3){cp_editor_select_all(w->editor);u->focus=response.id;u->focus_seen=true;u->repaint=true;}
#ifdef _WIN32
        else if((chosen==0||chosen==1)&&!masked){
            size_t bytes=cp_editor_selection(w->editor,NULL,0);char *sel=malloc(bytes);
            if(sel){cp_editor_selection(w->editor,sel,bytes);bool copied=bytes>1&&cp_clipboard_set(sel);free(sel);if(copied&&chosen==0&&!options.readonly)menu_changed|=cp_editor_delete(w->editor,-1,false);}
        }else if(chosen==2&&!options.readonly){
            char *paste=cp_clipboard_get();if(paste){menu_changed|=insert_text(w->editor,paste,options.multiline,options,false);cp_string_free(paste);}
        }
#endif
        if(menu_changed){
            text=cp_editor_text(w->editor);n=cp_editor_length(w->editor);
            memcpy(buffer,text,n+1);w->last_caret=cp_editor_caret(w->editor);
            changed=true;u->repaint=true;
        }
    }
    return changed;
}
bool cp_text_input_ex(cp_ui *u,uint64_t id,cp_rect rect,char *buffer,size_t capacity,cp_edit_options options){
    if(!u)return false;
    cp_font_desc saved_font=u->font;
    if(options.mono)cp_set_font(u,"Consolas",saved_font.weight,saved_font.italic);
    bool changed=text_input_impl(u,id,rect,buffer,capacity,options);
    if(options.mono)cp_set_font(u,saved_font.family,saved_font.weight,saved_font.italic);
    return changed;
}
bool cp_textarea(cp_ui *u,uint64_t id,cp_rect r,char *text,size_t cap){return cp_text_input_ex(u,id,r,text,cap,(cp_edit_options){.multiline=true,.wrap=true});}
bool cp_password_input(cp_ui *u,uint64_t id,cp_rect r,char *text,size_t cap){return cp_text_input_ex(u,id,r,text,cap,(cp_edit_options){.password=true});}
