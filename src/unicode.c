#include "c_port_edit.h"
#include "grapheme.h"
#include "linebreak.h"
#include <stdlib.h>
#include <string.h>
bool cp_utf8_valid(const char *s,size_t n){
    if(!s)return n==0;
    for(size_t i=0;i<n;){unsigned char c=(unsigned char)s[i++];if(c<0x80)continue;
        int extra;uint32_t value,minimum;
        if(c>=0xc2&&c<=0xdf){extra=1;value=c&31;minimum=0x80;}
        else if(c>=0xe0&&c<=0xef){extra=2;value=c&15;minimum=0x800;}
        else if(c>=0xf0&&c<=0xf4){extra=3;value=c&7;minimum=0x10000;}else return false;
        if((size_t)extra>n-i)return false;
        for(int j=0;j<extra;j++){unsigned char b=(unsigned char)s[i++];if((b&0xc0)!=0x80)return false;value=(value<<6)|(b&63);}
        if(value<minimum||value>0x10ffff||(value>=0xd800&&value<=0xdfff))return false;
    }return true;
}
size_t cp_grapheme_next(const char *s,size_t n,size_t at){
    if(!s||at>=n)return n;size_t delta=grapheme_next_character_break_utf8(s+at,n-at);return delta>n-at?n:at+delta;
}
size_t cp_grapheme_previous(const char *s,size_t n,size_t at){
    if(at>n)at=n;size_t last=0;
    for(size_t i=0;i<at;){last=i;size_t next=cp_grapheme_next(s,n,i);if(next<=i)break;if(next>=at)return last;i=next;}return last;
}
size_t cp_word_next(const char *s,size_t n,size_t at){if(!s||at>=n)return n;size_t delta=grapheme_next_word_break_utf8(s+at,n-at);return delta>n-at?n:at+delta;}
size_t cp_word_previous(const char *s,size_t n,size_t at){
    if(at>n)at=n;size_t last=0;for(size_t i=0;i<at;){last=i;size_t next=cp_word_next(s,n,i);if(next<=i||next>=at)return last;i=next;}return last;
}
size_t cp_line_break_next(const char *s,size_t n,size_t at){
    if(!s||at>=n)return n;char local[512],*breaks=n<=sizeof local?local:malloc(n);if(!breaks)return n;
    set_linebreaks_utf8((const utf8_t *)s,n,"-strict",breaks);size_t result=n;
    for(size_t i=at;i<n;i++)if(breaks[i]==LINEBREAK_ALLOWBREAK||breaks[i]==LINEBREAK_MUSTBREAK){result=i+1;break;}
    if(breaks!=local)free(breaks);return result;
}
bool cp_utf8_contains_folded(const char *haystack,const char *needle){
    if(!haystack||!needle)return false;
    size_t an=grapheme_to_lowercase_utf8(haystack,SIZE_MAX,NULL,0),bn=grapheme_to_lowercase_utf8(needle,SIZE_MAX,NULL,0);
    if(an==SIZE_MAX||bn==SIZE_MAX)return false;
    char *a=malloc(an+1),*b=malloc(bn+1);if(!a||!b){free(a);free(b);return false;}
    grapheme_to_lowercase_utf8(haystack,SIZE_MAX,a,an+1);grapheme_to_lowercase_utf8(needle,SIZE_MAX,b,bn+1);
    a[an]=0;b[bn]=0;bool found=strstr(a,b)!=NULL;free(a);free(b);return found;
}

#include "alphanumeric_data.h"
bool cp_word_has_letters(const char *s,size_t n){
    if(!s||!cp_utf8_valid(s,n))return false;
    for(size_t at=0;at<n;){uint32_t c=(unsigned char)s[at++];unsigned extra=0;
        if(c>=0xf0){c&=7;extra=3;}else if(c>=0xe0){c&=15;extra=2;}else if(c>=0xc0){c&=31;extra=1;}
        while(extra--)c=(c<<6)|((unsigned char)s[at++]&63);
        size_t lo=0,hi=sizeof cp_alphanumeric/sizeof *cp_alphanumeric;
        while(lo<hi){size_t mid=lo+(hi-lo)/2;if(c<cp_alphanumeric[mid][0])hi=mid;else if(c>cp_alphanumeric[mid][1])lo=mid+1;else return true;}
    }return false;
}
size_t cp_edit_word_previous(const char *s,size_t n,size_t at){
    if(!s)return 0;if(at>n)at=n;size_t previous=0;
    for(size_t i=0;i<at;){size_t end=cp_word_next(s,at,i);if(end<=i)break;if(cp_word_has_letters(s+i,end-i))previous=i;i=end;}return previous;
}
size_t cp_edit_word_next(const char *s,size_t n,size_t at){
    if(!s||at>=n)return n;
    for(size_t i=at;i<n;){size_t end=cp_word_next(s,n,i);if(end<=i)break;if(cp_word_has_letters(s+i,end-i))return end;i=end;}return n;
}

bool cp_text_paragraph_rtl(const char *text,size_t bytes,size_t at){
 if(!text||at>bytes)return false;size_t start=at,end=at;while(start&&text[start-1]!='\n'&&text[start-1]!='\r')start--;while(end<bytes&&text[end]!='\n'&&text[end]!='\r')end++;
 size_t cap=end-start;if(cap>SIZE_MAX/sizeof(uint_least32_t))return false;uint_least32_t local[256],*code=cap<=256?local:malloc(cap*sizeof *code);if(!code)return false;size_t count=0;
 for(size_t i=start;i<end;){uint_least32_t c;size_t n=grapheme_decode_utf8(text+i,end-i,&c);if(!n)break;code[count++]=c;i+=n;}
 enum grapheme_bidirectional_direction dir=GRAPHEME_BIDIRECTIONAL_DIRECTION_LTR;grapheme_bidirectional_preprocess_paragraph(code,count,GRAPHEME_BIDIRECTIONAL_DIRECTION_NEUTRAL,NULL,0,&dir);if(code!=local)free(code);return dir==GRAPHEME_BIDIRECTIONAL_DIRECTION_RTL;
}
