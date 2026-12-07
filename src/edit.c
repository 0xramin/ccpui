#include "c_port_edit.h"
#include <stdlib.h>
#include <string.h>
typedef struct {char *text;size_t length,caret,anchor;bool before;} snapshot;
struct cp_editor {char *text;size_t capacity,length,caret,anchor;snapshot history[64];size_t count,index;uint64_t revision;bool before;};
static size_t min_size(size_t a,size_t b){return a<b?a:b;}
static size_t max_size(size_t a,size_t b){return a>b?a:b;}
static size_t snap(const cp_editor *e,size_t at){
    if(at>=e->length)return e->length;size_t i=0;
    while(i<at){size_t next=cp_grapheme_next(e->text,e->length,i);if(next>at)return i;i=next;}return i;
}
static void clear_history(cp_editor *e){for(size_t i=0;i<e->count;i++)free(e->history[i].text);e->count=0;e->index=0;}
cp_editor *cp_editor_create(const char *text,size_t capacity){
    if(!text||!capacity)return NULL;size_t length=strlen(text);if(length>=capacity||!cp_utf8_valid(text,length))return NULL;
    cp_editor *e=calloc(1,sizeof *e);if(!e)return NULL;e->text=malloc(capacity);if(!e->text){free(e);return NULL;}e->capacity=capacity;
    if(!cp_editor_reset(e,text)){cp_editor_destroy(e);return NULL;}return e;
}
void cp_editor_destroy(cp_editor *e){if(e){clear_history(e);free(e->text);free(e);}}
bool cp_editor_reset(cp_editor *e,const char *text){
    if(!e||!text)return false;size_t n=strlen(text);if(n>=e->capacity||!cp_utf8_valid(text,n))return false;
    char *copy=malloc(n+1);if(!copy)return false;memcpy(copy,text,n+1);
    memmove(e->text,text,n+1);clear_history(e);e->length=e->caret=e->anchor=n;e->history[0]=(snapshot){copy,n,n,n,true};e->count=1;e->before=true;e->revision++;return true;
}
const char *cp_editor_text(const cp_editor *e){return e?e->text:"";}
size_t cp_editor_length(const cp_editor *e){return e?e->length:0;}
size_t cp_editor_caret(const cp_editor *e){return e?e->caret:0;}
size_t cp_editor_anchor(const cp_editor *e){return e?e->anchor:0;}
uint64_t cp_editor_revision(const cp_editor *e){return e?e->revision:0;}
void cp_editor_select(cp_editor *e,size_t anchor,size_t caret){if(e){e->anchor=snap(e,anchor);e->caret=snap(e,caret);e->before=true;}}
cp_text_position cp_editor_position(const cp_editor *e){return e?(cp_text_position){e->caret,e->before}:(cp_text_position){0,true};}
void cp_editor_select_side(cp_editor *e,size_t anchor,cp_text_position position){if(e){e->anchor=snap(e,anchor);e->caret=snap(e,position.byte);e->before=position.before;}}
void cp_editor_select_all(cp_editor *e){if(e){e->anchor=0;e->caret=e->length;e->before=true;}}
void cp_editor_move(cp_editor *e,int direction,bool word,bool extend){
    if(!e||!direction)return;
    e->before=true;
    if(!extend&&!word&&e->anchor!=e->caret){e->caret=direction<0?min_size(e->caret,e->anchor):max_size(e->caret,e->anchor);e->anchor=e->caret;return;}
    if(direction<0)e->caret=word?cp_edit_word_previous(e->text,e->length,e->caret):cp_grapheme_previous(e->text,e->length,e->caret);
    else e->caret=word?cp_edit_word_next(e->text,e->length,e->caret):cp_grapheme_next(e->text,e->length,e->caret);
    if(!extend)e->anchor=e->caret;
}
void cp_editor_home(cp_editor *e,bool end,bool document,bool extend){
    if(!e)return;size_t at=e->caret;
    if(document)at=end?e->length:0;
    else if(end){while(at<e->length&&e->text[at]!='\n'&&e->text[at]!='\r')at++;}
    else{while(at>0&&e->text[at-1]!='\n'&&e->text[at-1]!='\r')at--;}
    e->caret=snap(e,at);e->before=true;if(!extend)e->anchor=e->caret;
}
static bool replace(cp_editor *e,size_t from,size_t to,const char *insert,size_t n){
    if(to<from||to>e->length||n>e->capacity-1-(e->length-(to-from)))return false;
    size_t length=e->length-(to-from)+n;char *copy=malloc(length+1);if(!copy)return false;
    memcpy(copy,e->text,from);memcpy(copy+from,insert,n);memcpy(copy+from+n,e->text+to,e->length-to+1);
    e->history[e->index].caret=e->caret;e->history[e->index].anchor=e->anchor;e->history[e->index].before=e->before;
    for(size_t i=e->index+1;i<e->count;i++)free(e->history[i].text);e->count=e->index+1;
    if(e->count==64){free(e->history[0].text);memmove(e->history,e->history+1,63*sizeof *e->history);e->count--;}
    memcpy(e->text,copy,length+1);e->length=length;e->caret=e->anchor=from+n;e->before=true;
    e->history[e->count]=(snapshot){copy,length,e->caret,e->anchor,true};e->index=e->count++;e->revision++;return true;
}
bool cp_editor_insert(cp_editor *e,const char *text){
    if(!e||!text)return false;size_t n=strlen(text);if(!cp_utf8_valid(text,n))return false;
    size_t from=min_size(e->caret,e->anchor),to=max_size(e->caret,e->anchor);if(!n&&from==to)return false;
    return replace(e,from,to,text,n);
}
static size_t characters(const char *text,size_t bytes){size_t count=0;for(size_t i=0;i<bytes;i++)if(((unsigned char)text[i]&0xc0)!=0x80)count++;return count;}
bool cp_editor_insert_limited(cp_editor *e,const char *text,size_t maximum){
    if(!e||!text||!*text)return false;size_t bytes=strlen(text);if(!cp_utf8_valid(text,bytes))return false;size_t from=min_size(e->caret,e->anchor),to=max_size(e->caret,e->anchor);
    size_t kept=characters(e->text,e->length)-characters(e->text+from,to-from),room=maximum>kept?maximum-kept:0,end=0,count=0;
    while(end<bytes&&count<room){end++;while(end<bytes&&((unsigned char)text[end]&0xc0)==0x80)end++;count++;}
    if(!end&&from==to)return false;return replace(e,from,to,text,end);
}
void cp_editor_select_word(cp_editor *e,size_t at,bool password){if(!e)return;if(password){cp_editor_select_all(e);return;}size_t from=0,to=0;for(size_t start=0;start<e->length;){size_t end=cp_word_next(e->text,e->length,start);from=start;to=end;if(at<end||end<=start)break;start=end;}cp_editor_select(e,from,to);}
bool cp_editor_delete(cp_editor *e,int direction,bool word){
    if(!e||!direction)return false;size_t from=min_size(e->caret,e->anchor),to=max_size(e->caret,e->anchor);
    if(from==to){if(direction<0)from=word?cp_edit_word_previous(e->text,e->length,from):cp_grapheme_previous(e->text,e->length,from);else to=word?cp_edit_word_next(e->text,e->length,to):cp_grapheme_next(e->text,e->length,to);}
    if(from==to)return false;return replace(e,from,to,"",0);
}
static void load(cp_editor *e,size_t index){snapshot s=e->history[index];memcpy(e->text,s.text,s.length+1);e->length=s.length;e->caret=s.caret;e->anchor=s.anchor;e->before=s.before;e->index=index;e->revision++;}
bool cp_editor_undo(cp_editor *e){if(!e||!e->index)return false;load(e,e->index-1);return true;}
bool cp_editor_redo(cp_editor *e){if(!e||e->index+1>=e->count)return false;load(e,e->index+1);return true;}
size_t cp_editor_selection(const cp_editor *e,char *out,size_t cap){
    if(!e)return 0;size_t from=min_size(e->anchor,e->caret),to=max_size(e->anchor,e->caret),n=to-from;
    if(out&&cap>n){memcpy(out,e->text+from,n);out[n]=0;}return n+1;
}
