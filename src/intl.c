#include "c_port_intl.h"
#include "c_port_edit.h"
#include "linebreak.h"
#include <stdlib.h>
#include <string.h>
#include <limits.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <icu.h>
typedef UBreakIterator *(*open_break)(UBreakIteratorType,const char *,const UChar *,int32_t,UErrorCode *);
typedef int32_t (*next_break)(UBreakIterator *);
typedef void (*close_break)(UBreakIterator *);
static INIT_ONCE once=INIT_ONCE_STATIC_INIT;static HMODULE module;static open_break break_open;static next_break break_next;static close_break break_close;
static BOOL CALLBACK load_icu(PINIT_ONCE init,PVOID param,PVOID *context){(void)init;(void)param;(void)context;module=LoadLibraryExW(L"icu.dll",NULL,LOAD_LIBRARY_SEARCH_SYSTEM32);if(!module)return TRUE;
    FARPROC p=GetProcAddress(module,"ubrk_open");memcpy(&break_open,&p,sizeof p);p=GetProcAddress(module,"ubrk_next");memcpy(&break_next,&p,sizeof p);p=GetProcAddress(module,"ubrk_close");memcpy(&break_close,&p,sizeof p);return TRUE;
}
static bool available(void){InitOnceExecuteOnce(&once,load_icu,NULL,NULL);return break_open&&break_next&&break_close;}
#else
static bool available(void){return false;}
#endif
typedef struct {char *text;unsigned char *breaks;size_t length;uint64_t used;} entry;
typedef struct {entry entries[128];uint64_t clock,hits,misses;size_t bytes,count;} word_cache;
static bool spaceless(uint32_t c){return (c>=0xe00&&c<0xf00)||(c>=0x1000&&c<0x10a0)||(c>=0xa9e0&&c<0xaa00)||(c>=0xaa60&&c<0xaa80)||(c>=0x1780&&c<0x1800)||(c>=0x19e0&&c<0x1a00);}
static uint32_t scalar(const char *s,size_t *at){uint32_t c=(unsigned char)s[(*at)++];unsigned extra=0;if(c>=0xf0){c&=7;extra=3;}else if(c>=0xe0){c&=15;extra=2;}else if(c>=0xc0){c&=31;extra=1;}while(extra--)c=(c<<6)|((unsigned char)s[(*at)++]&63);return c;}
static void release(word_cache *c,entry *e){if(e->text){c->bytes-=2*(e->length+1);c->count--;free(e->text);free(e->breaks);memset(e,0,sizeof *e);}}
void cp_word_break_dispose(cp_ui *u){if(u&&u->word_break_store){word_cache *c=u->word_break_store;for(size_t i=0;i<128;i++)release(c,c->entries+i);free(c);u->word_break_store=NULL;}}
bool cp_ui_word_break(cp_ui *u,bool enabled){if(!u||(enabled&&!available()))return false;u->word_break=enabled;u->repaint=true;return true;}
cp_word_break_stats cp_ui_word_break_stats(const cp_ui *u){const word_cache *c=u?u->word_break_store:NULL;return c?(cp_word_break_stats){c->hits,c->misses,c->count,c->bytes}:(cp_word_break_stats){0};}
static bool dictionary(const char *s,size_t length,unsigned char *breaks){
#ifdef _WIN32
    if(!available()||length>INT_MAX||length>SIZE_MAX/sizeof(size_t)-1)return false;
    UChar *wide=malloc((length+1)*sizeof *wide);size_t *map=malloc((length+1)*sizeof *map);if(!wide||!map){free(wide);free(map);return false;}
    size_t count=0;for(size_t at=0;at<length;){size_t start=at;uint32_t c=scalar(s,&at);map[count]=start;if(c>0xffff){wide[count++]=(UChar)(0xd800+((c-0x10000)>>10));map[count]=SIZE_MAX;wide[count++]=(UChar)(0xdc00+((c-0x10000)&1023));}else wide[count++]=(UChar)c;}map[count]=length;
    UErrorCode status=U_ZERO_ERROR;UBreakIterator *iterator=break_open(UBRK_LINE,"und",wide,(int32_t)count,&status);bool ok=U_SUCCESS(status)&&iterator;
    if(ok){for(int32_t next=break_next(iterator);next!=UBRK_DONE;next=break_next(iterator))if(next>=0&&(size_t)next<=count&&map[next]!=SIZE_MAX)breaks[map[next]]=1;}
    if(iterator)break_close(iterator);free(wide);free(map);return ok;
#else
    (void)s;(void)length;(void)breaks;return false;
#endif
}
size_t cp_line_break_next_for(cp_ui *u,const char *text,size_t length,size_t at){
    if(!u||!u->word_break||!text||at>=length)return cp_line_break_next(text,length,at);
    /* The cache budget includes copied UTF-8 and one break byte per input byte. */
    if(length>1024*1024-1||!cp_utf8_valid(text,length))return cp_line_break_next(text,length,at);
    bool needed=false;for(size_t i=0;i<length;){if(spaceless(scalar(text,&i))){needed=true;break;}}if(!needed)return cp_line_break_next(text,length,at);
    word_cache *c=u->word_break_store;if(!c){c=calloc(1,sizeof *c);if(!c){u->failed=true;return cp_line_break_next(text,length,at);}u->word_break_store=c;}
    entry *e=NULL;for(size_t i=0;i<128;i++)if(c->entries[i].text&&c->entries[i].length==length&&!memcmp(c->entries[i].text,text,length)){e=c->entries+i;c->hits++;break;}
    if(!e){c->misses++;size_t need=2*(length+1);while(c->bytes+need>2*1024*1024||c->count==128){entry *old=NULL;for(size_t i=0;i<128;i++)if(c->entries[i].text&&(!old||c->entries[i].used<old->used))old=c->entries+i;if(!old)break;release(c,old);}
        for(size_t i=0;i<128;i++)if(!c->entries[i].text){e=c->entries+i;break;}if(!e)return cp_line_break_next(text,length,at);
        char *copy=malloc(length+1),*base=malloc(length);unsigned char *dict=calloc(length+1,1);if(!copy||!base||!dict){free(copy);free(base);free(dict);u->failed=true;return cp_line_break_next(text,length,at);}
        if(!dictionary(text,length,dict)){free(copy);free(base);free(dict);return cp_line_break_next(text,length,at);}memcpy(copy,text,length);copy[length]=0;
        set_linebreaks_utf8((const utf8_t *)text,length,"-strict",base);uint32_t before=0;
        for(size_t i=0;i<length;){size_t start=i;uint32_t after=scalar(text,&i);if(start)dict[start]=spaceless(before)&&spaceless(after)?dict[start]:(base[start-1]==LINEBREAK_ALLOWBREAK||base[start-1]==LINEBREAK_MUSTBREAK);before=after;}
        free(base);dict[length]=1;*e=(entry){copy,dict,length,0};c->bytes+=need;c->count++;
    }
    e->used=++c->clock;for(size_t i=at+1;i<=length;i++)if(e->breaks[i])return i;return length;
}
