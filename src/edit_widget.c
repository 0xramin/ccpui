#include "c_port_edit.h"
#include "c_port_intl.h"
#include "c_port_widgets.h"
#include "c_port_platform.h"
#include "c_port_access.h"
#include "c_port_draw.h"
#include "edit_touch.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
typedef struct {size_t start,end,after;float width;} edit_line;
typedef struct {
    cp_editor *editor;
    size_t capacity;
    edit_line *lines;size_t line_count,line_capacity;
    char *scratch;size_t scratch_capacity;
    char *mask;size_t mask_capacity;
    float scroll_x,scroll_y,layout_width,layout_size,preferred_x;
    uint64_t revision,last_frame,backend_revision;float press_x,press_y;
    cp_font_desc layout_font;
    bool dictionary,wrapped,password,vertical,redrawing,revealed;
} edit_widget;
static cp_response adornment(cp_ui *u,edit_widget *w,uint64_t id,cp_rect r,const char *label,const char *icon,bool checked){
    cp_response response=w->redrawing?(cp_response){.id=cp_ui_id(u,id),.rect=r,.hovered=cp_hit(u,r),.focused=!u->disabled&&u->focus==cp_ui_id(u,id)}:cp_respond(u,id,r);
    if(response.hovered)u->cursor=CP_CURSOR_POINTER;
    cp_control_box(u,response,r);cp_icon_draw(u->canvas,cp_icon_find(icon),(cp_rect){r.x+(r.w-18)*.5f,r.y+(r.h-18)*.5f,18,18},u->theme.text);
    cp_access_put(u,id,CP_ACCESS_BUTTON,r,label,"",0,0,0,checked?CP_ACCESS_CHECKED:0);return response;
}
static size_t mini(size_t a,size_t b){return a<b?a:b;}
static size_t maxi(size_t a,size_t b){return a>b?a:b;}
static uint64_t sub(uint64_t id,uint64_t slot){uint64_t value=cp_id_u64(id,slot);return value?value:1;}
static void drop(void *data,void *user){(void)user;edit_widget *w=data;cp_editor_destroy(w->editor);free(w->lines);free(w->scratch);free(w->mask);}
static bool ensure_text(char **p,size_t *capacity,size_t need){
    if(*capacity>=need)return true;char *next=realloc(*p,need);if(!next)return false;*p=next;*capacity=need;return true;
}
static bool line_add(edit_widget *w,size_t start,size_t end,size_t after,float width){
    if(w->line_count==w->line_capacity){size_t cap=w->line_capacity?w->line_capacity*2:8;if(cap>SIZE_MAX/sizeof(edit_line))return false;edit_line *p=realloc(w->lines,cap*sizeof *p);if(!p)return false;w->lines=p;w->line_capacity=cap;}
    w->lines[w->line_count++]=(edit_line){start,end,after,width};return true;
}
static char *segment(edit_widget *w,const char *text,size_t from,size_t to){
    size_t n=to-from;if(n==SIZE_MAX||!ensure_text(&w->scratch,&w->scratch_capacity,n+1))return NULL;memcpy(w->scratch,text+from,n);w->scratch[n]=0;return w->scratch;
}
static float measure(cp_ui *u,edit_widget *w,const char *text,size_t from,size_t to){
    char *s=segment(w,text,from,to);if(!s)return 0;return u->text_backend?u->text_backend(u->text_user,u->canvas,(cp_rect){0,0,100000,u->theme.font_size*1.5f},s,u->theme.font_size,u->theme.text,false):(float)(to-from)*8;
}
static bool layout(cp_ui *u,edit_widget *w,const char *text,size_t length,float width,bool multiline,bool wrap){
    w->line_count=0;
    if(!multiline)return line_add(w,0,length,length,measure(u,w,text,0,length));
    size_t start=0;
    do{
        size_t hard=start;while(hard<length&&text[hard]!='\n'&&text[hard]!='\r')hard++;
        size_t after=hard;if(after<length){if(text[after]=='\r'&&after+1<length&&text[after+1]=='\n')after+=2;else after++;}
        if(start==hard){if(!line_add(w,start,hard,after,0))return false;}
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
            if(!line_add(w,start,end,end==hard?after:end,measure(u,w,text,start,end)))return false;start=end;
        }
        if(after==length){if(hard<length&&!line_add(w,length,length,length,0))return false;break;}start=after;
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
bool cp_text_input_ex(cp_ui *u,uint64_t id,cp_rect rect,char *buffer,size_t capacity,cp_edit_options options){
    if(!buffer||!capacity||!isfinite(rect.w)||!isfinite(rect.h)||rect.w<=0||rect.h<=0)return false;
    size_t length=0;while(length<capacity&&buffer[length])length++;if(length==capacity||!cp_utf8_valid(buffer,length))return false;
    edit_widget *w=cp_local(u,sub(id,UINT64_C(0x656469746f72)),sizeof *w,NULL,drop,NULL);if(!w)return false;
    if(!w->editor||w->capacity!=capacity){cp_editor *next=cp_editor_create(buffer,capacity);if(!next){u->failed=true;return false;}cp_editor_destroy(w->editor);w->editor=next;w->capacity=capacity;w->revision=0;}
    else if(strcmp(buffer,cp_editor_text(w->editor))&&!cp_editor_reset(w->editor,buffer)){u->failed=true;return false;}
    if(!w->redrawing){if(options.autofocus&&!u->disabled&&(!u->modal_id||u->popup_scope==u->modal_id)&&(w->last_frame==0||w->last_frame+1!=u->frame)){u->focus=cp_ui_id(u,id);u->focus_seen=true;u->focus_next=false;}w->last_frame=u->frame;}
    if(options.password){options.multiline=false;options.wrap=false;}
    bool revealable=options.password&&options.revealable,clearable=options.clearable&&!options.multiline&&!options.readonly&&length>0;
    const cp_icon *leading=!options.multiline&&options.icon?cp_icon_find(options.icon):NULL,*trailing=!options.multiline&&options.icon_end?cp_icon_find(options.icon_end):NULL;
    float leading_space=leading?24.0f:0.0f,trailing_space=trailing?24.0f:0.0f;
    float button=fminf(32,fmaxf(rect.h-4,0)),reserved=(revealable?button:0)+(clearable?button:0)+trailing_space;
    if(button<16||rect.w<reserved+leading_space+2*u->theme.padding+16){revealable=clearable=false;reserved=leading_space=trailing_space=0;leading=trailing=NULL;}
    if(!revealable)w->revealed=false;
    cp_rect control=rect;control.w=fmaxf(rect.w-reserved,1);
    cp_response response=w->redrawing?(cp_response){.id=cp_ui_id(u,id),.rect=control,.focused=!u->disabled&&u->focus==cp_ui_id(u,id)}:cp_respond(u,id,control);
    cp_control_box(u,response,rect);if(response.hovered||response.pressed)u->cursor=CP_CURSOR_TEXT;
    if(leading&&u->input.pressed&&u->active==response.id&&cp_hit(u,(cp_rect){rect.x,rect.y,u->theme.padding+leading_space,rect.h})){u->active=0;u->focus=response.id;u->focus_seen=true;response.focused=true;}
    if(leading)cp_icon_draw(u->canvas,leading,(cp_rect){rect.x+u->theme.padding,rect.y+(rect.h-18)*.5f,18,18},u->theme.muted);
    bool changed=false,adornment_clicked=false;
    if(!w->redrawing){unsigned command=cp_edit_touch_command(u,response.id);
        if(command==4)cp_editor_select_all(w->editor);
#ifdef _WIN32
        if((command==1||command==2)&&!options.password){size_t bytes=cp_editor_selection(w->editor,NULL,0);char *selection=malloc(bytes);if(selection){cp_editor_selection(w->editor,selection,bytes);bool copied=bytes>1&&cp_clipboard_set(selection);free(selection);if(copied&&command==1&&!options.readonly)changed|=cp_editor_delete(w->editor,-1,false);}}
        if(command==3&&!options.readonly){char *paste=cp_clipboard_get();if(paste){changed|=insert_text(w->editor,paste,options.multiline,options,false);cp_string_free(paste);}}
#endif
        if(u->disabled||u->input.text[0]||u->input.backspace||u->input.delete_key||u->input.escape)cp_edit_touch_close(u,response.id);
    }float button_x=rect.x+rect.w-reserved;
    if(clearable){cp_response clear=adornment(u,w,sub(id,0x636c656172),(cp_rect){button_x,rect.y+2,button,rect.h-4},u->locale.clear,"Close",false);button_x+=button;
        if(clear.clicked){cp_editor_select_all(w->editor);changed=cp_editor_delete(w->editor,-1,false);adornment_clicked=true;}}
    if(revealable){cp_response reveal=adornment(u,w,sub(id,0x72657665616c),(cp_rect){button_x,rect.y+2,button,rect.h-4},w->revealed?u->locale.hide_password:u->locale.show_password,w->revealed?"EyeOff":"Eye",w->revealed);
        if(reveal.clicked){w->revealed=!w->revealed;adornment_clicked=true;u->repaint=true;cp_access_put(u,sub(id,0x72657665616c),CP_ACCESS_BUTTON,reveal.rect,w->revealed?u->locale.hide_password:u->locale.show_password,"",0,0,0,w->revealed?CP_ACCESS_CHECKED:0);}}
    if(trailing){cp_rect icon_rect={rect.x+rect.w-trailing_space,rect.y,trailing_space,rect.h};cp_icon_draw(u->canvas,trailing,(cp_rect){icon_rect.x+3,rect.y+(rect.h-18)*.5f,18,18},u->theme.muted);if(u->input.pressed&&!u->input_used&&cp_hit(u,icon_rect)){u->input_used=true;adornment_clicked=true;}}
    if(adornment_clicked){u->focus=response.id;u->focus_seen=true;response.focused=true;}
    bool masked=options.password&&!w->revealed;
    cp_access_put(u,id,CP_ACCESS_EDIT,rect,options.placeholder?options.placeholder:options.multiline?"Text area":"Text input",options.password?"":buffer,0,0,0,(options.readonly?CP_ACCESS_READONLY:0)|(options.password?CP_ACCESS_PASSWORD:0));
    cp_access_set_details(u,cp_ui_id(u,id),(cp_access_details){.placeholder=options.placeholder});
    cp_rect inner={rect.x+u->theme.padding+leading_space,rect.y+4,fmaxf(control.w-2*u->theme.padding-leading_space,1),fmaxf(rect.h-8,1)};
    float line_height=fmaxf(u->theme.font_size*1.5f,1);
    const char *text=cp_editor_text(w->editor);size_t n=cp_editor_length(w->editor);
    if(masked){
        size_t chars=0;for(size_t at=0;at<n;at=cp_grapheme_next(text,n,at))chars++;
        if(!ensure_text(&w->mask,&w->mask_capacity,chars+1)){u->failed=true;return false;}memset(w->mask,'*',chars);w->mask[chars]=0;
    }
    const char *display=masked?w->mask:text;size_t display_length=masked?strlen(display):n;
    bool rebuild=w->backend_revision!=u->text_revision||w->dictionary!=u->word_break||w->revision!=cp_editor_revision(w->editor)||w->layout_width!=inner.w||w->layout_size!=u->theme.font_size||w->layout_font.weight!=u->font.weight||w->layout_font.italic!=u->font.italic||strcmp(w->layout_font.family,u->font.family)||w->wrapped!=(options.wrap&&options.multiline)||w->password!=masked;
    if(rebuild){if(!layout(u,w,display,display_length,inner.w,options.multiline,options.wrap)){u->failed=true;return false;}w->backend_revision=u->text_revision;w->dictionary=u->word_break;w->revision=cp_editor_revision(w->editor);w->layout_width=inner.w;w->layout_size=u->theme.font_size;w->layout_font=u->font;w->wrapped=options.wrap&&options.multiline;w->password=masked;}
    size_t caret=cp_editor_caret(w->editor),anchor=cp_editor_anchor(w->editor);
    if(!options.readonly&&!u->disabled&&u->input.access_setvalue==response.id){changed|=insert_text(w->editor,u->input.access_text,options.multiline,options,true);}
    cp_input keyboard_input=u->input;size_t queued_keys=mini(keyboard_input.key_count,sizeof keyboard_input.keys/sizeof *keyboard_input.keys);
    bool keyboard_active=response.focused&&!adornment_clicked;
    if(keyboard_active&&queued_keys&&!options.readonly&&keyboard_input.text[0]){bool inserted=insert_text(w->editor,keyboard_input.text,options.multiline,options,false);changed|=inserted;if(inserted)w->vertical=false;}
    for(size_t key_index=0;keyboard_active&&key_index<(queued_keys?queued_keys:1);key_index++){
        uint64_t command_revision=cp_editor_revision(w->editor);
        if(queued_keys){u->input=edit_key_input(keyboard_input.keys[key_index]);text=cp_editor_text(w->editor);n=cp_editor_length(w->editor);
            if(masked){size_t chars=0;for(size_t at=0;at<n;at=cp_grapheme_next(text,n,at))chars++;if(!ensure_text(&w->mask,&w->mask_capacity,chars+1)){u->failed=true;u->input=keyboard_input;return false;}memset(w->mask,'*',chars);w->mask[chars]=0;}
            display=masked?w->mask:text;display_length=masked?strlen(display):n;
            if(w->revision!=cp_editor_revision(w->editor)){if(!layout(u,w,display,display_length,inner.w,options.multiline,options.wrap)){u->failed=true;u->input=keyboard_input;return false;}w->revision=cp_editor_revision(w->editor);}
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
        if(!w->vertical)w->preferred_x=caret_x(u,w,s,mini(visual_caret,l.end)-l.start);w->vertical=true;
        size_t target=current;if(u->input.up&&target>0)target--;if(u->input.down_key&&target+1<w->line_count)target++;
        edit_line t=w->lines[target];s=segment(w,display,t.start,t.end);if(!s){u->failed=true;u->input=keyboard_input;return false;}
        cp_text_position target_position=hit_position(u,w,s,w->preferred_x);target_position.byte+=t.start;if(u->input.up&&current==0)target_position=(cp_text_position){0,true};else if(u->input.down_key&&current+1==w->line_count)target_position=(cp_text_position){n,true};cp_editor_select_side(w->editor,u->input.shift?anchor:target_position.byte,target_position);caret=visual_caret=cp_editor_caret(w->editor);visual_anchor=cp_editor_anchor(w->editor);current=line_at(w,visual_caret);
    
            }
        }
        if(queued_keys&&u->input.escape){u->focus=0;response.focused=false;}
    }
    u->input=keyboard_input;
    if(changed){memcpy(buffer,cp_editor_text(w->editor),cp_editor_length(w->editor)+1);w->revision=0;u->repaint=true;
        /* Re-enter drawing once with input consumed, after rebuilding visual lines. */
        cp_input saved=u->input;u->input=(cp_input){0};w->redrawing=true;bool ignored=cp_text_input_ex(u,id,rect,buffer,capacity,options);(void)ignored;w->redrawing=false;u->input=saved;return true;
    }
    caret=cp_editor_caret(w->editor);anchor=cp_editor_anchor(w->editor);size_t visual_caret=caret,visual_anchor=anchor;
    if(masked){visual_caret=visual_anchor=0;for(size_t at=0;at<n;at=cp_grapheme_next(text,n,at)){if(at<caret)visual_caret++;if(at<anchor)visual_anchor++;}}
    size_t current=line_at(w,visual_caret);
    if(!queued_keys&&response.focused&&(u->input.up||u->input.down_key)&&options.multiline){
        edit_line l=w->lines[current];char *s=segment(w,display,l.start,l.end);if(!s){u->failed=true;return false;}
        if(!w->vertical)w->preferred_x=caret_x(u,w,s,mini(visual_caret,l.end)-l.start);w->vertical=true;
        size_t target=current;if(u->input.up&&target>0)target--;if(u->input.down_key&&target+1<w->line_count)target++;
        edit_line t=w->lines[target];s=segment(w,display,t.start,t.end);if(!s){u->failed=true;return false;}
        cp_text_position target_position=hit_position(u,w,s,w->preferred_x);target_position.byte+=t.start;if(u->input.up&&current==0)target_position=(cp_text_position){0,true};else if(u->input.down_key&&current+1==w->line_count)target_position=(cp_text_position){n,true};cp_editor_select_side(w->editor,u->input.shift?anchor:target_position.byte,target_position);caret=visual_caret=cp_editor_caret(w->editor);visual_anchor=cp_editor_anchor(w->editor);current=line_at(w,visual_caret);
    }
    if(u->input.touch_long_pressed&&!u->input_used&&!u->disabled&&(!u->modal_id||u->popup_scope==u->modal_id)&&cp_hit(u,inner)){
        float y=options.multiline?u->input.mouse_y-inner.y+w->scroll_y:0;size_t row=y<=0?0:(size_t)(y/line_height);if(row>=w->line_count)row=w->line_count-1;edit_line l=w->lines[row];char *s=segment(w,display,l.start,l.end);if(s){u->input_used=true;u->input.secondary_pressed=u->input.secondary_released=false;size_t at=l.start+hit_position(u,w,s,u->input.mouse_x-inner.x+w->scroll_x).byte;if(masked){size_t logical=0;for(size_t i=0;i<at&&logical<n;i++)logical=cp_grapheme_next(text,n,logical);at=logical;}cp_editor_select_word(w->editor,at,masked);cp_edit_touch_open(u,response.id);u->focus=response.id;u->focus_seen=response.focused=true;u->repaint=true;w->vertical=false;caret=cp_editor_caret(w->editor);anchor=cp_editor_anchor(w->editor);visual_caret=masked?0:caret;visual_anchor=masked?0:anchor;if(masked)for(size_t i=0;i<n;i=cp_grapheme_next(text,n,i)){if(i<caret)visual_caret++;if(i<anchor)visual_anchor++;}current=line_at(w,visual_caret);}
    }
    {unsigned end;float x,y;if(cp_edit_touch_drag(u,response.id,&end,&x,&y)){float local_y=options.multiline?y-inner.y+w->scroll_y:0;size_t row=local_y<=0?0:(size_t)(local_y/line_height);if(row>=w->line_count)row=w->line_count-1;edit_line l=w->lines[row];char *s=segment(w,display,l.start,l.end);if(s){size_t at=l.start+hit_position(u,w,s,x-inner.x+w->scroll_x).byte;if(masked){size_t logical=0;for(size_t i=0;i<at&&logical<n;i++)logical=cp_grapheme_next(text,n,logical);at=logical;}size_t lo=mini(cp_editor_anchor(w->editor),cp_editor_caret(w->editor)),hi=maxi(cp_editor_anchor(w->editor),cp_editor_caret(w->editor));if((end==0&&at<hi)||(end==1&&at>lo)){cp_editor_select(w->editor,end==0?hi:lo,at);caret=cp_editor_caret(w->editor);anchor=cp_editor_anchor(w->editor);visual_caret=caret;visual_anchor=anchor;if(masked){visual_caret=visual_anchor=0;for(size_t i=0;i<n;i=cp_grapheme_next(text,n,i)){if(i<caret)visual_caret++;if(i<anchor)visual_anchor++;}}current=line_at(w,visual_caret);u->repaint=true;}}}}
    if(u->input.pressed&&u->active==response.id){w->press_x=u->input.mouse_x;w->press_y=u->input.mouse_y;}
    if(!u->input.cancel&&u->active==response.id&&(u->input.pressed||(u->input.down&&(u->input.mouse_x!=w->press_x||u->input.mouse_y!=w->press_y)))){
        float local_y=options.multiline?u->input.mouse_y-inner.y+w->scroll_y:0;size_t row=local_y<=0?0:(size_t)(local_y/line_height);if(row>=w->line_count)row=w->line_count-1;
        edit_line l=w->lines[row];char *s=segment(w,display,l.start,l.end);if(!s)return false;
        cp_text_position pointer_position=hit_position(u,w,s,u->input.mouse_x-inner.x+w->scroll_x);size_t at=l.start+pointer_position.byte;
        if(masked){size_t logical=0;for(size_t i=0;i<at&&logical<n;i++)logical=cp_grapheme_next(text,n,logical);at=logical;}
        if(u->input.pressed&&u->input.clicks>=3)cp_editor_select_all(w->editor);
        else if(u->input.pressed&&u->input.clicks==2)cp_editor_select_word(w->editor,at,masked);
        else cp_editor_select_side(w->editor,u->input.pressed&&!u->input.shift?at:cp_editor_anchor(w->editor),(cp_text_position){at,masked?true:pointer_position.before});w->vertical=false;
        caret=cp_editor_caret(w->editor);anchor=cp_editor_anchor(w->editor);visual_caret=masked?0:caret;visual_anchor=masked?0:anchor;
        if(masked)for(size_t at2=0;at2<n;at2=cp_grapheme_next(text,n,at2)){if(at2<caret)visual_caret++;if(at2<anchor)visual_anchor++;}
        current=line_at(w,visual_caret);
    }
    edit_line caret_line=w->lines[current];char *caret_text=segment(w,display,caret_line.start,caret_line.end);if(!caret_text){u->failed=true;return false;}
    float cx=caret_x(u,w,caret_text,mini(visual_caret,caret_line.end)-caret_line.start);
    if(response.focused){
        if(!options.wrap){if(cx-w->scroll_x>inner.w-2)w->scroll_x=cx-inner.w+2;if(cx<w->scroll_x)w->scroll_x=cx;w->scroll_x=fmaxf(w->scroll_x,0);}else w->scroll_x=0;
        float y=(float)current*line_height;if(y<w->scroll_y)w->scroll_y=y;if(y+line_height>w->scroll_y+inner.h)w->scroll_y=y+line_height-inner.h;w->scroll_y=fmaxf(w->scroll_y,0);
    }
    if(options.multiline&&cp_hit(u,inner)&&u->input.wheel){w->scroll_y=fminf(fmaxf((float)w->line_count*line_height-inner.h,0),fmaxf(w->scroll_y-u->input.wheel*line_height*3,0));u->input.wheel=0;}
    cp_irect clip=cp_clip_push(u->canvas,inner);size_t from=mini(visual_caret,visual_anchor),to=maxi(visual_caret,visual_anchor);
    uint32_t selection=u->theme.selection;
    for(size_t i=0;i<w->line_count;i++){
        float y=options.multiline?inner.y+(float)i*line_height-w->scroll_y:rect.y;
        cp_rect line_rect={inner.x-w->scroll_x,y,inner.w+w->scroll_x,options.multiline?line_height:rect.h};
        if(line_rect.y+line_rect.h<inner.y||line_rect.y>inner.y+inner.h)continue;
        edit_line l=w->lines[i];char *s=segment(w,display,l.start,l.end);if(!s)continue;
        if(from<l.end&&to>l.start){size_t a=maxi(from,l.start)-l.start,b=mini(to,l.end)-l.start;
            if(u->text_selection)u->text_selection(u->text_user,u->canvas,line_rect,s,a,b,u->theme.font_size,selection);
            else{float ax=caret_x(u,w,s,a),bx=caret_x(u,w,s,b);cp_fill_rect(u->canvas,(cp_rect){line_rect.x+fminf(ax,bx),line_rect.y,fabsf(bx-ax),line_rect.h},selection);}}
        if(options.password){if(u->text_backend)u->text_backend(u->text_user,u->canvas,line_rect,s,u->theme.font_size,u->theme.text,true);}
        else cp_label(u,line_rect,s,u->theme.text);
    }
    if(!n&&options.placeholder)cp_label(u,(cp_rect){inner.x,rect.y,inner.w,rect.h},options.placeholder,u->theme.muted);
    if(response.focused){
        float y=options.multiline?inner.y+(float)current*line_height-w->scroll_y:rect.y;
        cp_rect caret_rect={inner.x+cx-w->scroll_x,y+4,1,options.multiline?line_height-8:rect.h-8};
        if(fmodf(u->time,1)<0.6f)cp_fill_rect(u->canvas,caret_rect,u->theme.accent);
        float phase=u->time-floorf(u->time);u->wake_after=fminf(u->wake_after,fmaxf(phase<0.6f?0.6f-phase:1-phase,0.001f));
        if(!options.readonly){u->ime_active=true;u->ime_rect=caret_rect;}
        if(u->input.composition_active&&u->input.composition[0]){cp_rect composition={caret_rect.x,caret_rect.y,inner.w,line_height};cp_label(u,composition,u->input.composition,u->theme.accent);cp_fill_rect(u->canvas,(cp_rect){composition.x,composition.y+line_height-2,composition.w,1},u->theme.accent);}
    }
    if(response.focused&&!u->disabled){cp_edit_touch_end ends[2]={0};size_t positions[2]={mini(visual_caret,visual_anchor),maxi(visual_caret,visual_anchor)};for(unsigned i=0;i<2;i++){size_t row=line_at(w,positions[i]);edit_line l=w->lines[row];char *s=segment(w,display,l.start,l.end);if(s){float x=u->text_caret_side?u->text_caret_side(u->text_user,u->canvas,s,(cp_text_position){mini(positions[i],l.end)-l.start,i!=0},u->theme.font_size):caret_x(u,w,s,mini(positions[i],l.end)-l.start);float top=options.multiline?inner.y+(float)row*line_height-w->scroll_y:rect.y;float bottom=fminf(top+(options.multiline?line_height:rect.h),inner.y+inner.h);top=fmaxf(top,inner.y);x+=inner.x-w->scroll_x;ends[i]=(cp_edit_touch_end){x,top,bottom,bottom>top&&x>=inner.x&&x<=inner.x+inner.w};}}cp_edit_touch_write(u,response.id,ends[0],ends[1],options.readonly,options.password,caret==anchor);}
    u->caret_id=response.id;u->caret=cp_editor_caret(w->editor);cp_clip_pop(u->canvas,clip);return false;
}
bool cp_textarea(cp_ui *u,uint64_t id,cp_rect r,char *text,size_t cap){return cp_text_input_ex(u,id,r,text,cap,(cp_edit_options){.multiline=true,.wrap=true});}
bool cp_password_input(cp_ui *u,uint64_t id,cp_rect r,char *text,size_t cap){return cp_text_input_ex(u,id,r,text,cap,(cp_edit_options){.password=true});}
