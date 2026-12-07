#include "c_port_widgets.h"
#include <stdlib.h>
#include <string.h>
typedef struct entry {
    struct entry *next;
    uint64_t id,seen;
    size_t bytes;
    cp_local_drop drop;
    void *user;
#ifdef _MSC_VER
    /* MSVC's C headers omit max_align_t. Six preceding 64-bit fields plus
     * these 16 bytes give a 64-byte header; malloc is 16-byte aligned on x64. */
    uint64_t alignment[2];
#else
    max_align_t alignment;
#endif
} entry;
#if defined(_WIN64)
_Static_assert(sizeof(entry)%16==0,"local state payload must retain malloc alignment");
#endif
typedef struct {entry **buckets;size_t capacity;cp_state_stats stats;} store;
uint64_t cp_ui_id(const cp_ui *u,uint64_t key){
    if(!key)return 0;if(!u->scope_depth)return key;uint64_t id=cp_id_u64(u->scope,key);return id?id:1;
}
bool cp_key_begin(cp_ui *u,uint64_t key){
    if(u->scope_depth==32){u->failed=true;return false;}
    u->scope_stack[u->scope_depth++]=u->scope;
    u->scope=cp_id_u64(u->scope?u->scope:UINT64_C(0x9e3779b97f4a7c15),key);return true;
}
void cp_key_end(cp_ui *u){if(u->scope_depth)u->scope=u->scope_stack[--u->scope_depth];else u->failed=true;}
static size_t bucket(uint64_t id,size_t cap){return (size_t)(id^(id>>32))&(cap-1);}
void *cp_local(cp_ui *u,uint64_t key,size_t bytes,cp_local_init init,cp_local_drop drop,void *user){
    uint64_t id=cp_ui_id(u,key);
    if(!id||!bytes||bytes>SIZE_MAX-sizeof(entry)){u->failed=true;return NULL;}
    store *s=u->state_store;
    if(!s){
        s=calloc(1,sizeof *s);if(!s){u->failed=true;return NULL;}s->capacity=64;s->buckets=calloc(s->capacity,sizeof *s->buckets);
        if(!s->buckets){free(s);u->failed=true;return NULL;}u->state_store=s;
    }
    size_t b=bucket(id,s->capacity);
    for(entry *e=s->buckets[b];e;e=e->next)if(e->id==id){
        if(e->bytes!=bytes||e->drop!=drop||e->user!=user){u->failed=true;return NULL;}e->seen=u->frame;return e+1;
    }
    entry *e=calloc(1,sizeof *e+bytes);if(!e){u->failed=true;return NULL;}
    e->id=id;e->seen=u->frame;e->bytes=bytes;e->drop=drop;e->user=user;
    if(init&&!init(e+1,user)){free(e);u->failed=true;return NULL;}
    e->next=s->buckets[b];s->buckets[b]=e;s->stats.entries++;s->stats.bytes+=bytes;s->stats.allocations++;
    if(s->stats.entries>s->capacity*2&&s->capacity<=SIZE_MAX/2/sizeof(entry *)){
        size_t cap=s->capacity*2;entry **next=calloc(cap,sizeof *next);
        if(next){for(size_t i=0;i<s->capacity;i++)for(entry *p=s->buckets[i];p;){entry *after=p->next;size_t at=bucket(p->id,cap);p->next=next[at];next[at]=p;p=after;}free(s->buckets);s->buckets=next;s->capacity=cap;}
    }
    return e+1;
}
cp_state_stats cp_ui_state_stats(const cp_ui *u){const store *s=u->state_store;return s?s->stats:(cp_state_stats){0};}
void cp_state_prune(cp_ui *u){
    store *s=u->state_store;if(!s)return;
    for(size_t i=0;i<s->capacity;i++){
        entry **slot=s->buckets+i;
        while(*slot){entry *e=*slot;
            if(u->frame-e->seen>2){*slot=e->next;if(e->drop)e->drop(e+1,e->user);s->stats.entries--;s->stats.bytes-=e->bytes;s->stats.frees++;free(e);}else slot=&e->next;
        }
    }
}
void cp_state_dispose(cp_ui *u){
    store *s=u->state_store;if(!s)return;
    for(size_t i=0;i<s->capacity;i++)for(entry *e=s->buckets[i];e;){entry *after=e->next;if(e->drop)e->drop(e+1,e->user);free(e);e=after;}
    free(s->buckets);free(s);u->state_store=NULL;
}
bool cp_ui_set_enabled(cp_ui *u,bool enabled){bool old=!u->disabled;u->disabled=!enabled;return old;}
