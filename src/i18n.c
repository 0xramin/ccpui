/* Fluent catalog lifecycle and resolver in C. No Rust or managed runtime. */
#include "ftl_internal.h"
#include "c_port_edit.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <math.h>
#ifdef _WIN32
#include <locale.h>
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif
typedef struct {char *tag;ftl_resource *resources;cp_locale locale;bool custom_locale;} language;
typedef struct binding {const cp_ui *ui;
#ifdef _WIN32
    cp_waker waker;
#endif
    struct binding *next;} binding;
struct cp_translations {
#ifdef _WIN32
    SRWLOCK lock;
#endif
    binding *bindings;language *languages;size_t count,capacity,current;uint64_t revision;bool explicit_language;};
static void read_lock(const cp_translations *t){
#ifdef _WIN32
    if(t)AcquireSRWLockShared((SRWLOCK *)&t->lock);
#else
    (void)t;
#endif
}
static void read_unlock(const cp_translations *t){
#ifdef _WIN32
    if(t)ReleaseSRWLockShared((SRWLOCK *)&t->lock);
#else
    (void)t;
#endif
}
static void write_lock(cp_translations *t){
#ifdef _WIN32
    if(t)AcquireSRWLockExclusive(&t->lock);
#else
    (void)t;
#endif
}
static void write_unlock(cp_translations *t){
#ifdef _WIN32
    if(t)ReleaseSRWLockExclusive(&t->lock);
#else
    (void)t;
#endif
}
static bool same(const char *a,const char *b){if(!a||!b)return a==b;for(;*a&&*b;a++,b++){unsigned x=(unsigned char)*a,y=(unsigned char)*b;if(x>='A'&&x<='Z')x+=32;if(y>='A'&&y<='Z')y+=32;if(x!=y)return false;}return !*a&&!*b;}
static char *copy(const char *s){size_t n=strlen(s);char *p=malloc(n+1);if(p)memcpy(p,s,n+1);return p;}
static size_t choose(const cp_translations *t,const char *tag){const char *local[32],**tags=t->count<=32?local:malloc(t->count*sizeof *tags);if(!tags)return SIZE_MAX;for(size_t i=0;i<t->count;i++)tags[i]=t->languages[i].tag;size_t result=ftl_language_choose(tag,tags,t->count);if(tags!=local)free(tags);return result;}
static void changed(cp_translations *t){t->revision++;
#ifdef _WIN32
    for(binding *b=t->bindings;b;b=b->next)cp_wake(b->waker);
#endif
}
cp_translations *cp_translations_create(void){cp_translations *t=calloc(1,sizeof *t);if(t)t->revision=1;return t;}
void cp_translations_destroy(cp_translations *t){if(t){for(size_t i=0;i<t->count;i++){ftl_resource *r=t->languages[i].resources;while(r){ftl_resource *next=r->next;ftl_resource_free(r);r=next;}free(t->languages[i].tag);}free(t->languages);binding *b=t->bindings;while(b){binding *next=b->next;free(b);b=next;}free(t);}}
static size_t add_unlocked(cp_translations *t,const char *tag,const char *source){
    if(!t||!tag||!*tag||!source||!cp_utf8_valid(tag,strlen(tag)))return SIZE_MAX;ftl_resource *r=ftl_parse(source);if(!r)return SIZE_MAX;
    size_t i=0;for(;i<t->count;i++)if(same(tag,t->languages[i].tag))break;
    if(i==t->count){char *name=copy(tag);if(!name){ftl_resource_free(r);return SIZE_MAX;}if(t->count==t->capacity){size_t cap=t->capacity?t->capacity*2:4;if(cap<t->capacity||cap>SIZE_MAX/sizeof(language)){free(name);ftl_resource_free(r);return SIZE_MAX;}language *p=realloc(t->languages,cap*sizeof *p);if(!p){free(name);ftl_resource_free(r);return SIZE_MAX;}t->languages=p;t->capacity=cap;}
        t->languages[t->count++]=(language){.tag=name};
    }r->next=t->languages[i].resources;t->languages[i].resources=r;
    if(!t->explicit_language){cp_language_list requested=cp_preferred_languages();const char *p=requested.tags;for(size_t j=0;j<requested.count;j++){size_t found=choose(t,p);if(found!=SIZE_MAX){t->current=found;break;}p+=strlen(p)+1;}cp_languages_dispose(&requested);}
    changed(t);return r->stats.junk;
}
static bool locale_unlocked(cp_translations *t,const char *tag,const cp_locale *locale){if(!t||!tag||!locale)return false;for(size_t i=0;i<t->count;i++)if(same(tag,t->languages[i].tag)){cp_ui temp;cp_ui_init(&temp,NULL,NULL);bool ok=cp_set_locale(&temp,locale);cp_ui_dispose(&temp);if(!ok)return false;t->languages[i].locale=*locale;t->languages[i].custom_locale=true;changed(t);return true;}return false;}
size_t cp_translations_count(const cp_translations *t){read_lock(t);size_t n=t?t->count:0;read_unlock(t);return n;}
const char *cp_translations_tag(const cp_translations *t,size_t i){read_lock(t);const char *s=t&&i<t->count?t->languages[i].tag:NULL;read_unlock(t);return s;}
const char *cp_translations_language(const cp_translations *t){read_lock(t);const char *s=t&&t->count?t->languages[t->current].tag:NULL;read_unlock(t);return s;}
static bool set_language_unlocked(cp_translations *t,const char *tag){if(!t||!tag)return false;size_t i=choose(t,tag);if(i==SIZE_MAX)return false;t->explicit_language=true;if(i!=t->current){t->current=i;changed(t);}return true;}
static void update_unlocked(cp_ui *u){cp_translations *t=u?u->translations:NULL;if(!t||u->translation_revision==t->revision)return;u->translation_revision=t->revision;if(!t->count)return;language *l=t->languages+t->current;cp_locale locale=cp_locale_en();if(l->custom_locale)locale=l->locale;else cp_locale_for_language(l->tag,&locale);cp_set_locale(u,&locale);}
void cp_ui_translations(cp_ui *u,cp_translations *t){if(!u)return;cp_translations *old=u->translations;if(old){write_lock(old);binding **p=&old->bindings;while(*p&&(*p)->ui!=u)p=&(*p)->next;if(*p){binding *b=*p;*p=b->next;free(b);}write_unlock(old);}u->translations=t;u->translation_revision=0;
    if(t){binding *b=calloc(1,sizeof *b);if(!b){u->failed=true;u->translations=NULL;return;}b->ui=u;
#ifdef _WIN32
        b->waker=cp_window_waker(cp_window_from_ui(u));
#endif
        write_lock(t);b->next=t->bindings;t->bindings=b;write_unlock(t);cp_translations_update(u);
    }u->repaint=true;
}
bool cp_ui_set_language(cp_ui *u,const char *tag){if(!u||!cp_translations_set_language(u->translations,tag))return false;cp_translations_update(u);u->repaint=true;return true;}
static cp_translation_parse_stats stats_unlocked(const cp_translations *t){cp_translation_parse_stats result={0};if(t)for(size_t i=0;i<t->count;i++)for(ftl_resource *r=t->languages[i].resources;r;r=r->next){result.messages+=r->stats.messages;result.terms+=r->stats.terms;result.junk+=r->stats.junk;}return result;}
static ftl_entry *find_entry(language *l,const char *name,bool term){for(ftl_resource *r=l->resources;r;r=r->next){ftl_entry *found=NULL;for(ftl_entry *e=r->entries;e;e=e->next)if(e->term==term&&!strcmp(e->name,name))found=e;if(found)return found;}return NULL;}
static ftl_node *find_pattern(language *l,const char *id,const char *attribute,bool term){ftl_entry *e=find_entry(l,id,term);if(!e)return NULL;if(!attribute)return e->value;for(ftl_node *a=e->attributes;a;a=a->next)if(!strcmp(a->name,attribute))return a->child;return NULL;}
typedef struct {char *text;size_t count,capacity;bool failed,heap;char stack[512];} output;
static void output_free(output *o){if(o->heap)free(o->text);}
static void append_n(output *out,const char *s,size_t n){if(out->failed)return;if(n>SIZE_MAX-out->count-1){out->failed=true;return;}size_t needed=out->count+n+1;if(!out->text){out->text=out->stack;out->capacity=sizeof out->stack;}if(needed>out->capacity){size_t cap=needed>SIZE_MAX/2?needed:needed*2;char *p=out->heap?realloc(out->text,cap):malloc(cap);if(!p){out->failed=true;return;}if(!out->heap&&out->count)memcpy(p,out->text,out->count);out->text=p;out->capacity=cap;out->heap=true;}memcpy(out->text+out->count,s,n);out->count+=n;out->text[out->count]=0;}
static void append(output *o,const char *s){append_n(o,s,strlen(s));}
typedef enum {VALUE_TEXT,VALUE_NUMBER,VALUE_ERROR} value_kind;
typedef struct {value_kind kind;const char *text;double number;unsigned minimum;size_t length;} value;
typedef struct local_arg {const char *name;value value;struct local_arg *next;} local_arg;
typedef struct {language *language;const cp_translation_arg *args;size_t arg_count;local_arg *locals;bool in_term,dirty;unsigned depth,placeables;const ftl_node *stack[128];ftl_arena arena;} resolver;
static value resolve(resolver *,const ftl_node *);
static void write_pattern(resolver *,output *,const ftl_node *);
static const char *owned(resolver *r,const char *s){return ftl_copy(&r->arena,s,strlen(s));}
static value error_value(resolver *r,const ftl_node *n){output o={0};if(n){if(n->kind==FTL_VARIABLE)append(&o,"$");if(n->kind==FTL_TERM)append(&o,"-");append(&o,n->name?n->name:"???");if(n->attribute){append(&o,".");append(&o,n->attribute);}if(n->kind==FTL_FUNCTION)append(&o,"()");}else append(&o,"???");const char *s=o.failed?NULL:owned(r,o.text?o.text:"");output_free(&o);return (value){VALUE_ERROR,s?s:"???",0,0};}
#ifdef _WIN32
static INIT_ONCE i18n_locale_once=INIT_ONCE_STATIC_INIT;static _locale_t i18n_locale;
static BOOL CALLBACK init_i18n_locale(PINIT_ONCE once,PVOID parameter,PVOID *context){(void)once;(void)parameter;(void)context;i18n_locale=_create_locale(LC_NUMERIC,"C");return TRUE;}
#endif
static double parse_number(const char *text){
#ifdef _WIN32
    InitOnceExecuteOnce(&i18n_locale_once,init_i18n_locale,NULL,NULL);
    return i18n_locale?_strtod_l(text,NULL,i18n_locale):0;
#else
    return strtod(text,NULL);
#endif
}
static void write_value(output *o,value v){if(v.kind==VALUE_NUMBER){char number[1400];size_t n=ftl_number(v.number,number,sizeof number,v.minimum);if(n==SIZE_MAX)o->failed=true;else if(n<sizeof number)append_n(o,number,n);else{char *large=n<SIZE_MAX?malloc(n+1):NULL;if(!large)o->failed=true;else{ftl_number(v.number,large,n+1,v.minimum);append_n(o,large,n);free(large);}}}else{if(v.kind==VALUE_ERROR)append(o,"{");if(v.kind==VALUE_TEXT)append_n(o,v.text?v.text:"",v.length);else append(o,v.text?v.text:"");if(v.kind==VALUE_ERROR)append(o,"}");}}
static value pattern_value(resolver *r,const ftl_node *p){if(!p)return error_value(r,NULL);output o={0};write_pattern(r,&o,p);const char *text=o.failed?NULL:ftl_copy(&r->arena,o.text?o.text:"",o.count);output_free(&o);return text?(value){VALUE_TEXT,text,0,0,o.count}:error_value(r,NULL);}
static value resolve(resolver *r,const ftl_node *n){
    if(!n||r->dirty)return error_value(r,NULL);
    switch(n->kind){
    case FTL_STRING:return (value){VALUE_TEXT,n->name,0,0,n->length};
    case FTL_NUMBER:{const char *dot=strchr(n->name,'.');return (value){VALUE_NUMBER,NULL,parse_number(n->name),dot?(unsigned)strlen(dot+1):0};}
    case FTL_VARIABLE:
        if(r->in_term){for(local_arg *a=r->locals;a;a=a->next)if(!strcmp(a->name,n->name))return a->value;}
        else for(size_t i=r->arg_count;i>0;i--){const cp_translation_arg *a=r->args+i-1;if(a->name&&!strcmp(a->name,n->name))return a->kind==CP_ARG_NUMBER?(value){VALUE_NUMBER,NULL,a->number,0}:(value){VALUE_TEXT,a->text?a->text:"",0,0,a->text?(a->has_length?a->length:strlen(a->text)):0};}return error_value(r,n);
    case FTL_PLACEABLE:return resolve(r,n->child);
    case FTL_MESSAGE:case FTL_TERM:{ftl_node *p=find_pattern(r->language,n->name,n->attribute,n->kind==FTL_TERM);if(!p)return error_value(r,n);for(unsigned i=0;i<r->depth;i++)if(r->stack[i]==p)return error_value(r,n);
        local_arg *saved=r->locals;bool term=r->in_term;if(n->kind==FTL_TERM){local_arg *list=NULL;for(ftl_node *a=n->args;a;a=a->next)if(a->name){local_arg *item=ftl_alloc(&r->arena,sizeof *item);if(!item)break;item->name=a->name;item->value=resolve(r,a->child);item->next=list;list=item;}r->locals=list;r->in_term=true;}
        value result=pattern_value(r,p);r->locals=saved;r->in_term=term;return result;}
    case FTL_FUNCTION:/* CPUI does not register Fluent's optional builtins. */return error_value(r,n);
    case FTL_SELECT:{value selector=resolve(r,n->child);const ftl_node *fallback=NULL,*chosen=NULL;const char *categories[]={"zero","one","two","few","many","other"};
        for(const ftl_node *v=n->variants;v;v=v->next){if(v->default_variant)fallback=v;value key=resolve(r,v->args);bool matches=false;
            if(selector.kind==VALUE_NUMBER&&key.kind==VALUE_NUMBER)matches=selector.number==key.number;
            else if(selector.kind==VALUE_TEXT&&key.kind==VALUE_TEXT)matches=selector.length==key.length&&!memcmp(selector.text,key.text,key.length);
            else if(selector.kind==VALUE_NUMBER&&key.kind==VALUE_TEXT)matches=!strcmp(categories[ftl_plural(r->language->tag,selector.number,selector.minimum)],key.text);
            if(matches){chosen=v;break;}
        }if(!chosen)chosen=fallback;return chosen?pattern_value(r,chosen->child):error_value(r,NULL);}
    default:return error_value(r,NULL);
    }
}
static void write_pattern(resolver *r,output *o,const ftl_node *p){
    if(r->depth==128){write_value(o,error_value(r,NULL));return;}for(unsigned i=0;i<r->depth;i++)if(r->stack[i]==p){write_value(o,error_value(r,NULL));return;}r->stack[r->depth++]=p;
    for(const ftl_node *n=p->child;n&&!r->dirty&&!o->failed;n=n->next){if(n->kind==FTL_TEXT)append(o,n->name);else{if(++r->placeables>100){r->dirty=true;break;}write_value(o,resolve(r,n->child));}}r->depth--;
}
static size_t translate_unlocked(cp_translations *t,const char *id,const cp_translation_arg *args,size_t count,char *out,size_t capacity){
    if(!id||(!args&&count))return 0;for(size_t i=0;i<count;i++)if(!args[i].name||(args[i].kind==CP_ARG_STRING&&args[i].text&&!cp_utf8_valid(args[i].text,args[i].has_length?args[i].length:strlen(args[i].text))))return 0;
    output result={0};char local[256],*name=NULL;const char *dot=strchr(id,'.');if(dot){size_t n=(size_t)(dot-id);name=n<sizeof local?local:malloc(n+1);if(!name)return 0;memcpy(name,id,n);name[n]=0;}const char *key=dot?name:id;const char *attr=dot?dot+1:NULL;ftl_node *p=NULL;language *lang=NULL;
    if(t&&t->count&&key){lang=t->languages+t->current;p=find_pattern(lang,key,attr,false);if(!p){lang=t->languages;p=find_pattern(lang,key,attr,false);}}
    if(name&&name!=local)free(name);
    if(p){bool literal=true;size_t length=0;for(const ftl_node *part=p->child;part;part=part->next){if(part->kind!=FTL_TEXT){literal=false;break;}length+=strlen(part->name);}
        if(literal){if(out&&capacity>length){size_t at=0;for(const ftl_node *part=p->child;part;part=part->next){size_t n=strlen(part->name);memcpy(out+at,part->name,n);at+=n;}out[length]=0;}return length+1;}
        resolver r={0};r.language=lang;r.args=args;r.arg_count=count;write_pattern(&r,&result,p);if(r.arena.failed)result.failed=true;ftl_free(&r.arena);}else append(&result,id);
    size_t required=result.failed||result.count==SIZE_MAX?0:result.count+1;if(required&&out&&capacity>=required){if(result.count)memcpy(out,result.text,result.count);out[result.count]=0;}output_free(&result);return required;
}
typedef struct {const char **items;size_t count,capacity;bool failed;} variables;
static void variables_in(variables *v,const ftl_node *n){for(;n;n=n->next){if(n->kind==FTL_VARIABLE){bool seen=false;for(size_t i=0;i<v->count;i++)if(!strcmp(v->items[i],n->name))seen=true;if(!seen){if(v->count==v->capacity){size_t cap=v->capacity?v->capacity*2:8;const char **p=realloc(v->items,cap*sizeof *p);if(!p){v->failed=true;return;}v->items=p;v->capacity=cap;}v->items[v->count++]=n->name;}}
        if(n->kind==FTL_TERM)continue;variables_in(v,n->child);variables_in(v,n->args);variables_in(v,n->variants);
    }}
static bool same_variables(const ftl_node *a,const ftl_node *b,bool *failed){variables x={0},y={0};variables_in(&x,a);variables_in(&y,b);bool equal=x.count==y.count;for(size_t i=0;equal&&i<x.count;i++){bool found=false;for(size_t j=0;j<y.count;j++)if(!strcmp(x.items[i],y.items[j]))found=true;equal=found;}*failed|=x.failed||y.failed;free(x.items);free(y.items);return equal;}
static void report(cp_translation_report fn,void *user,const char *tag,const char *name,const char *attr,const char *problem){if(!fn)return;if(!attr){fn(tag,name,0,problem,user);return;}size_t a=strlen(name),b=strlen(attr);char *id=malloc(a+b+2);if(!id)return;memcpy(id,name,a);id[a]='.';memcpy(id+a+1,attr,b+1);fn(tag,id,0,problem,user);free(id);}
static size_t check_unlocked(const cp_translations *t,cp_translation_report fn,void *user){
    if(!t)return 0;size_t problems=0;bool failed=false;
    for(size_t i=0;i<t->count;i++)for(ftl_resource *r=t->languages[i].resources;r;r=r->next)for(ftl_problem *p=r->problems;p;p=p->next){problems++;if(fn)fn(t->languages[i].tag,"",p->line,p->code,user);}
    if(!t->count)return problems;
    for(size_t i=1;i<t->count;i++)for(int pass=0;pass<2;pass++){language *from=t->languages+(pass?i:0),*other=t->languages+(pass?0:i);
        for(ftl_resource *r=from->resources;r;r=r->next)for(ftl_entry *e=r->entries;e;e=e->next){if(e->term||find_entry(from,e->name,false)!=e)continue;
            for(ftl_node *a=NULL;;){const char *attr=a?a->name:NULL;const ftl_node *own=a?a->child:e->value;if(own){ftl_node *match=find_pattern(other,e->name,attr,false);if(!match){problems++;report(fn,user,t->languages[i].tag,e->name,attr,pass?"not in source":"missing");}else if(pass&&!same_variables(own,match,&failed)){problems++;report(fn,user,t->languages[i].tag,e->name,attr,"variables differ");}}
                if(!a)a=e->attributes;else a=a->next;if(!a)break;
            }
        }
    }return failed?SIZE_MAX:problems;
}

size_t cp_translations_add(cp_translations *t,const char *tag,const char *source){write_lock(t);size_t n=add_unlocked(t,tag,source);write_unlock(t);return n;}
bool cp_translations_locale(cp_translations *t,const char *tag,const cp_locale *locale){write_lock(t);bool ok=locale_unlocked(t,tag,locale);write_unlock(t);return ok;}
bool cp_translations_set_language(cp_translations *t,const char *tag){write_lock(t);bool ok=set_language_unlocked(t,tag);write_unlock(t);return ok;}
size_t cp_translations_check(const cp_translations *t,cp_translation_report callback,void *user){read_lock(t);size_t n=check_unlocked(t,callback,user);read_unlock(t);return n;}
size_t cp_translate(cp_translations *t,const char *id,const cp_translation_arg *args,size_t count,char *out,size_t capacity){read_lock(t);size_t n=translate_unlocked(t,id,args,count,out,capacity);read_unlock(t);return n;}
void cp_translations_update(cp_ui *u){cp_translations *t=u?u->translations:NULL;read_lock(t);update_unlocked(u);read_unlock(t);}
cp_translation_parse_stats cp_translations_parse_stats(const cp_translations *t){read_lock(t);cp_translation_parse_stats s=stats_unlocked(t);read_unlock(t);return s;}
