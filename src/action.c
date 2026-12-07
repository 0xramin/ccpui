/* C action registry and keymap; syntax/override rules follow CPUI action.rs. */
#include "c_port_action.h"
#include "c_port_widgets.h"
#include "c_port_access.h"
#include "c_port_edit.h"
#include "grapheme.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <ctype.h>
typedef struct {cp_shortcut key;uint64_t action;} binding;
struct cp_keymap {binding *bindings;size_t count,capacity;};
typedef struct {uint64_t action,trigger,queried,consumed;bool disabled;} action_state;
typedef struct {action_state *items;size_t count,capacity;} actions;
static const char *names[]={"backspace","delete","left","right","up","down","home","end","enter","tab","space","escape","pageup","pagedown","f1","f2","f3","f4","f5","f6","f7","f8","f9","f10","f11","f12"};
static bool same(cp_shortcut a,cp_shortcut b){return a.key==b.key&&a.mods==b.mods;}
static uint32_t lower(uint32_t key){if(key>0x10ffff)return key;uint_least32_t out[2]={key,0};return grapheme_to_lowercase(&key,1,out,2)==1?out[0]:key;}
static bool known(cp_shortcut key){return key.mods<16&&((key.key>32&&key.key<=0x10ffff&&!(key.key>=0xd800&&key.key<=0xdfff))||(key.key>=CP_KEY_BACKSPACE&&key.key<=CP_KEY_F12));}
static char *trim(char *s){while(isspace((unsigned char)*s))s++;size_t n=strlen(s);while(n&&isspace((unsigned char)s[n-1]))s[--n]=0;return s;}
bool cp_shortcut_parse(const char *text,cp_shortcut *out){
    if(!text||!out)return false;size_t n=strlen(text);if(n>=128)return false;char buffer[128];memcpy(buffer,text,n+1);char *s=trim(buffer);n=strlen(s);if(!n)return false;
    char *key=s,*mods=NULL;
    if(n==1&&s[0]=='-')key=s;
    else if(n>=2&&s[n-1]=='-'&&s[n-2]=='-'){s[n-2]=0;mods=s;key=(char *)"-";}
    else{char *split=strrchr(s,'-');if(split){*split=0;mods=s;key=split+1;}}
    cp_shortcut result={0};
    if(mods&&*mods)for(char *part=mods;part;){char *end=strchr(part,'-');if(end)*end=0;for(char *p=part;*p;p++)*p=(char)tolower((unsigned char)*p);
        if(!strcmp(part,"mod")||!strcmp(part,"ctrl"))result.mods|=CP_MOD_CTRL;
        else if(!strcmp(part,"alt"))result.mods|=CP_MOD_ALT;else if(!strcmp(part,"shift"))result.mods|=CP_MOD_SHIFT;else if(!strcmp(part,"cmd"))result.mods|=CP_MOD_CMD;else return false;part=end?end+1:NULL;}
    n=strlen(key);if(!cp_utf8_valid(key,n)||!n)return false;uint_least32_t cp;size_t read=grapheme_decode_utf8(key,n,&cp);
    if(read==n&&cp>32)result.key=lower(cp);
    else{for(char *p=key;*p;p++)*p=(char)tolower((unsigned char)*p);for(size_t i=0;i<sizeof names/sizeof names[0];i++)if(!strcmp(key,names[i]))result.key=CP_KEY_BACKSPACE+(uint32_t)i;
        if(!strcmp(key,"esc"))result.key=CP_KEY_ESCAPE;if(!strcmp(key,"return"))result.key=CP_KEY_ENTER;}
    if(!known(result))return false;*out=result;return true;
}
size_t cp_shortcut_format(cp_shortcut key,char *out,size_t capacity){
    if(!known(key))return 0;char text[128]="";if(key.mods&CP_MOD_CTRL)strcat(text,"mod-");if(key.mods&CP_MOD_CMD)strcat(text,"cmd-");if(key.mods&CP_MOD_ALT)strcat(text,"alt-");if(key.mods&CP_MOD_SHIFT)strcat(text,"shift-");
    size_t n=strlen(text);if(key.key>=CP_KEY_BACKSPACE)strcat(text,names[key.key-CP_KEY_BACKSPACE]);else{size_t bytes=grapheme_encode_utf8(lower(key.key),text+n,sizeof text-n-1);text[n+bytes]=0;}
    n=strlen(text)+1;if(out&&capacity>=n)memcpy(out,text,n);return n;
}
cp_keymap *cp_keymap_create(void){return calloc(1,sizeof(cp_keymap));}
void cp_keymap_destroy(cp_keymap *map){if(map){free(map->bindings);free(map);}}
bool cp_keymap_bind(cp_keymap *map,cp_shortcut key,uint64_t action,uint64_t *previous){
    if(previous)*previous=0;if(!map||!action||!known(key))return false;key.key=lower(key.key);
    for(size_t i=0;i<map->count;i++)if(same(map->bindings[i].key,key)){if(previous&&map->bindings[i].action!=action)*previous=map->bindings[i].action;memmove(map->bindings+i,map->bindings+i+1,(map->count-i-1)*sizeof(binding));map->count--;break;}
    if(map->count==map->capacity){size_t cap=map->capacity?map->capacity*2:16;if(cap<map->capacity||cap>SIZE_MAX/sizeof(binding))return false;binding *p=realloc(map->bindings,cap*sizeof *p);if(!p)return false;map->bindings=p;map->capacity=cap;}
    map->bindings[map->count++]=(binding){key,action};return true;
}
void cp_keymap_unbind(cp_keymap *map,uint64_t action){if(map){size_t n=0;for(size_t i=0;i<map->count;i++)if(map->bindings[i].action!=action)map->bindings[n++]=map->bindings[i];map->count=n;}}
size_t cp_keymap_keys(const cp_keymap *map,uint64_t action,cp_shortcut *out,size_t capacity){size_t n=0;if(map)for(size_t i=0;i<map->count;i++)if(map->bindings[i].action==action&&!(map->bindings[i].key.mods&CP_MOD_CMD)){if(out&&n<capacity)out[n]=map->bindings[i].key;n++;}return n;}
typedef struct {cp_shortcut key;char *text;} parsed_key;
size_t cp_keymap_overrides(cp_keymap *map,const char *text,const cp_action_def *defs,size_t count,cp_keymap_report report,void *user){
    if(!map||!text||(!defs&&count))return SIZE_MAX;size_t bytes=strlen(text);if(bytes==SIZE_MAX)return SIZE_MAX;char *copy=malloc(bytes+1);bool *replaced=count?calloc(count,sizeof(bool)):NULL;
    if(!copy||(count&&!replaced)){free(copy);free(replaced);return SIZE_MAX;}memcpy(copy,text,bytes+1);char *cursor=copy;if(bytes>=3&&!memcmp(cursor,"\xef\xbb\xbf",3))cursor+=3;
    size_t problems=0,line_number=0;
    while(cursor){line_number++;char *next_line=strchr(cursor,'\n');if(next_line)*next_line++=0;char *line=trim(cursor);cursor=next_line;if(!*line||*line=='#')continue;
        char *eq=strchr(line,'=');if(!eq){problems++;if(report)report(line_number,CP_KEYMAP_SYNTAX,line,0,user);continue;}*eq=0;char *name=trim(line),*keys=trim(eq+1);size_t action=0;
        for(;action<count;action++)if(defs[action].name&&!strcmp(name,defs[action].name))break;
        if(action==count||!defs[action].id){problems++;if(report)report(line_number,CP_KEYMAP_UNKNOWN_ACTION,name,0,user);continue;}
        parsed_key *parsed=NULL;size_t used=0,capacity=0,words=0;char *start=keys;
        for(char *p=keys;;p++){
            bool split=*p==0;
            if(*p==','){char *end=p;while(end>start&&isspace((unsigned char)end[-1]))end--;char *begin=start;while(begin<end&&isspace((unsigned char)*begin))begin++;
                bool awaits=end>begin&&end[-1]=='-'&&(end-begin)!=1&&!(end-begin>=2&&end[-2]=='-');split=end>begin&&!awaits;}
            if(!split)continue;char saved=*p;*p=0;char *piece=trim(start);
            if(*piece){words++;cp_shortcut key;if(!cp_shortcut_parse(piece,&key)){problems++;if(report)report(line_number,CP_KEYMAP_UNKNOWN_KEY,piece,0,user);}
                else{if(used==capacity){size_t cap=capacity?capacity*2:8;if(cap<capacity||cap>SIZE_MAX/sizeof(parsed_key)){free(parsed);goto failure;}parsed_key *grown=realloc(parsed,cap*sizeof *grown);if(!grown){free(parsed);goto failure;}parsed=grown;capacity=cap;}parsed[used++]=(parsed_key){key,piece};}}
            if(!saved)break;start=p+1;
        }
        if(used||!words){if(!replaced[action]){cp_keymap_unbind(map,defs[action].id);replaced[action]=true;}
            for(size_t i=0;i<used;i++){uint64_t previous;if(!cp_keymap_bind(map,parsed[i].key,defs[action].id,&previous)){free(parsed);goto failure;}if(previous){problems++;if(report)report(line_number,CP_KEYMAP_TAKEN,parsed[i].text,previous,user);}}}
        free(parsed);
    }
    free(copy);free(replaced);return problems;
failure:free(copy);free(replaced);return SIZE_MAX;
}
typedef struct {char *text;size_t length,capacity;} output;
static bool append(output *out,const char *text){size_t n=strlen(text);if(n>SIZE_MAX-out->length-1)return false;size_t need=out->length+n+1;
    if(need>out->capacity){size_t cap=need;if(cap<SIZE_MAX/2)cap*=2;char *p=realloc(out->text,cap);if(!p)return false;out->text=p;out->capacity=cap;}
    memcpy(out->text+out->length,text,n+1);out->length+=n;return true;
}
size_t cp_keymap_text(const cp_keymap *map,const cp_action_def *defs,size_t count,char *out,size_t capacity){
    if(!map||(!defs&&count))return 0;output text={0};bool ok=append(&text,"");
    for(size_t i=0;ok&&i<count;i++){if(!defs[i].name||strpbrk(defs[i].name,"=\r\n")){ok=false;break;}ok=append(&text,defs[i].name)&&append(&text," =");bool first=true;
        for(size_t j=0;ok&&j<map->count;j++)if(map->bindings[j].action==defs[i].id){char key[128];if(!cp_shortcut_format(map->bindings[j].key,key,sizeof key)){ok=false;break;}ok=append(&text,first?" ":", ")&&append(&text,key);first=false;}if(ok)ok=append(&text,"\n");}
    size_t required=ok?text.length+1:0;if(required&&out&&capacity>=required)memcpy(out,text.text,required);free(text.text);return required;
}
static bool editing_claims(cp_ui *u,cp_shortcut key){
    cp_access_node node;if(!u->focus||!cp_access_find(u,u->focus,&node))return false;
    if(node.role==CP_ACCESS_SLIDER&&(key.key==CP_KEY_LEFT||key.key==CP_KEY_RIGHT||key.key==CP_KEY_UP||key.key==CP_KEY_DOWN||key.key==CP_KEY_HOME||key.key==CP_KEY_END))return true;
    if(node.role==CP_ACCESS_TABLE){if((key.mods&CP_MOD_CTRL)&&key.key=='a'&&(node.flags&CP_ACCESS_MULTISELECT))return true;if(key.key==CP_KEY_UP||key.key==CP_KEY_DOWN||key.key==CP_KEY_HOME||key.key==CP_KEY_END||key.key==CP_KEY_PAGEUP||key.key==CP_KEY_PAGEDOWN||key.key==CP_KEY_ENTER)return true;}
    if(node.flags&CP_ACCESS_SELECTABLE){
        if(key.key<128&&(key.mods&CP_MOD_CTRL)&&!(key.mods&CP_MOD_ALT)&&(key.key=='a'||key.key=='c'))return true;
        if(key.key>=CP_KEY_LEFT&&key.key<=CP_KEY_END)return true;
    }
    if(node.role==CP_ACCESS_EDIT||node.role==CP_ACCESS_SPINBUTTON){
        if(key.key<0x110000){if(!(key.mods&(CP_MOD_CTRL|CP_MOD_CMD)))return true;return key.key<128&&!(key.mods&CP_MOD_ALT)&&strchr("acxvzy",(int)key.key)!=NULL;}
        return key.key!=CP_KEY_ESCAPE&&key.key<CP_KEY_F1;
    }
    return key.key==CP_KEY_ENTER||key.key==CP_KEY_SPACE;
}
bool cp_shortcut_pressed(cp_ui *u,cp_shortcut key){
    if(!u||u->disabled||!known(key)||(key.mods&CP_MOD_CMD)||(u->modal_id&&u->popup_scope!=u->modal_id)||editing_claims(u,key))return false;
    size_t count=u->input.key_count;if(count>32)count=32;
    for(size_t i=0;i<count;i++)if(lower(u->input.keys[i].key)==lower(key.key)&&u->input.keys[i].mods==key.mods)return true;return false;
}
static action_state *get(cp_ui *u,uint64_t key){
    if(!key)return NULL;actions *a=u->action_store;if(!a){a=calloc(1,sizeof *a);if(!a){u->failed=true;return NULL;}u->action_store=a;}
    for(size_t i=0;i<a->count;i++)if(a->items[i].action==key)return a->items+i;
    if(a->count==a->capacity){size_t cap=a->capacity?a->capacity*2:16;if(cap<a->capacity||cap>SIZE_MAX/sizeof(action_state)){u->failed=true;return NULL;}action_state *p=realloc(a->items,cap*sizeof *p);if(!p){u->failed=true;return NULL;}a->items=p;a->capacity=cap;}
    a->items[a->count]=(action_state){.action=key};return a->items+a->count++;
}
void cp_ui_keymap(cp_ui *u,const cp_keymap *map){if(u)u->keymap=map;}
void cp_action_enable(cp_ui *u,uint64_t key,bool enabled){if(!u)return;action_state *state=get(u,key);if(state)state->disabled=!enabled;}
bool cp_action_enabled(cp_ui *u,uint64_t key){if(!u)return false;action_state *state=get(u,key);return state&&!state->disabled;}
void cp_action_trigger(cp_ui *u,uint64_t key){if(!u)return;action_state *state=get(u,key);if(state&&!state->disabled){state->trigger=state->queried==u->frame?u->frame+1:u->frame;if(state->trigger>u->frame)u->repaint=true;}}
bool cp_action_pressed(cp_ui *u,uint64_t key){
    if(!u)return false;action_state *state=get(u,key);if(!state||state->disabled)return false;state->queried=u->frame;
    if(state->trigger&&state->trigger==u->frame)return true;const cp_keymap *map=u->keymap;
    if(map)for(size_t i=0;i<map->count;i++)if(map->bindings[i].action==key&&cp_shortcut_pressed(u,map->bindings[i].key))return true;return false;
}
bool cp_action_take(cp_ui *u,uint64_t key){if(!cp_action_pressed(u,key))return false;action_state *state=get(u,key);if(state->consumed==u->frame)return false;state->consumed=u->frame;u->repaint=true;return true;}
bool cp_action_button(cp_ui *u,uint64_t widget,cp_rect r,const char *text,uint64_t action){bool previous=cp_ui_set_enabled(u,!u->disabled&&cp_action_enabled(u,action));bool clicked=cp_button(u,widget,r,text);cp_ui_set_enabled(u,previous);cp_shortcut key;const cp_keymap *map=u->keymap;if(map&&cp_keymap_keys(map,action,&key,1)){char shortcut[128];if(cp_shortcut_format(key,shortcut,sizeof shortcut))cp_access_set_details(u,cp_ui_id(u,widget),(cp_access_details){.shortcut=shortcut});}if(clicked)cp_action_trigger(u,action);return clicked;}
void cp_actions_dispose(cp_ui *u){if(u&&u->action_store){actions *a=u->action_store;free(a->items);free(a);u->action_store=NULL;}}
