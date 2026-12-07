#include "c_port_table.h"
#include <stdlib.h>
#include <string.h>
static size_t words_for(size_t rows){return rows/64+(rows%64!=0);}
static unsigned count_bits(uint64_t x){x-=(x>>1)&UINT64_C(0x5555555555555555);x=(x&UINT64_C(0x3333333333333333))+((x>>2)&UINT64_C(0x3333333333333333));x=(x+(x>>4))&UINT64_C(0x0f0f0f0f0f0f0f0f);return (unsigned)((x*UINT64_C(0x0101010101010101))>>56);}
bool cp_row_selection_resize(cp_row_selection *s,size_t rows){if(!s)return false;size_t words=words_for(rows),old=words_for(s->rows);if(words>SIZE_MAX/sizeof(uint64_t))return false;
    if(words>s->capacity){size_t cap=words<=SIZE_MAX/2/sizeof(uint64_t)?words*2:words;uint64_t *p=realloc(s->words,cap*sizeof *p);if(!p)return false;memset(p+s->capacity,0,(cap-s->capacity)*sizeof *p);s->words=p;s->capacity=cap;}
    if(rows<s->rows){if(rows%64)s->words[words-1]&=(UINT64_C(1)<<(rows%64))-1;if(old>words)memset(s->words+words,0,(old-words)*sizeof(uint64_t));s->count=0;for(size_t i=0;i<words;i++)s->count+=count_bits(s->words[i]);}s->rows=rows;return true;}
void cp_row_selection_dispose(cp_row_selection *s){if(s){free(s->words);*s=(cp_row_selection){0};}}
bool cp_row_selection_contains(const cp_row_selection *s,size_t row){return s&&row<s->rows&&(s->words[row/64]&(UINT64_C(1)<<(row%64)))!=0;}
bool cp_row_selection_set(cp_row_selection *s,size_t row,bool selected){if(!s||row>=s->rows)return false;uint64_t mask=UINT64_C(1)<<(row%64),*word=s->words+row/64;bool old=(*word&mask)!=0;if(old==selected)return false;if(selected){*word|=mask;s->count++;}else{*word&=~mask;s->count--;}return true;}
bool cp_row_selection_clear(cp_row_selection *s){if(!s||!s->count)return false;memset(s->words,0,words_for(s->rows)*sizeof(uint64_t));s->count=0;return true;}
bool cp_row_selection_range(cp_row_selection *s,size_t first,size_t end,bool replace){if(!s)return false;if(first>s->rows)first=s->rows;if(end>s->rows)end=s->rows;if(end<first)end=first;bool changed=false;
    for(size_t i=0;i<words_for(s->rows);i++){size_t base=i*64;uint64_t mask=0;
        if(end>base&&(first<=base||first-base<64)){size_t lo=first>base?first-base:0,hi=end-base<64?end-base:64;if(hi>lo)mask=(hi==64?UINT64_MAX:(UINT64_C(1)<<hi)-1)&(UINT64_MAX<<lo);}
        uint64_t old=s->words[i],next=replace?mask:old|mask;if(next!=old){s->count-=count_bits(old);s->count+=count_bits(next);s->words[i]=next;changed=true;}}
    return changed;}
size_t cp_row_selection_next(const cp_row_selection *s,size_t from){if(!s||from>=s->rows)return SIZE_MAX;size_t i=from/64,n=words_for(s->rows);uint64_t word=s->words[i]&(UINT64_MAX<<(from%64));for(;;){if(word){unsigned bit=0;while(!(word&1)){word>>=1;bit++;}size_t row=i*64+bit;return row<s->rows?row:SIZE_MAX;}if(++i>=n)return SIZE_MAX;word=s->words[i];}}
