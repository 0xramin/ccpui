/* XML/tag/id rules adapted from cpui-notify toast.rs, Apache-2.0. */
#include "c_port_notify.h"
#include "c_port_edit.h"
#include <grapheme.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
typedef struct {char *p;size_t n,cap;bool failed;} builder;
static void append(builder *b,const char *s,size_t n){if(b->failed)return;if(n>SIZE_MAX-b->n-1){b->failed=true;return;}size_t need=b->n+n+1;if(need>b->cap){size_t cap=need<=SIZE_MAX/2?need*2:need;char *p=realloc(b->p,cap);if(!p){b->failed=true;return;}b->p=p;b->cap=cap;}memcpy(b->p+b->n,s,n);b->n+=n;b->p[b->n]=0;}
static void literal(builder *b,const char *s){append(b,s,strlen(s));}
static void escape(builder *b,const char *s,bool attribute){size_t length=strlen(s);for(size_t at=0;at<length;){uint_least32_t c;size_t n=grapheme_decode_utf8(s+at,length-at,&c);const char *part=NULL;
    switch(c){case '&':part="&amp;";break;case '<':part="&lt;";break;case '>':part="&gt;";break;case '"':part="&quot;";break;case '\'':part="&apos;";break;case 9:if(attribute)part="&#9;";break;case 10:if(attribute)part="&#10;";break;case 13:if(attribute)part="&#13;";break;default:break;}
    if(part)literal(b,part);else if((c>=32&&c!=0xfffe&&c!=0xffff)||c==9||c==10||c==13)append(b,s+at,n);at+=n;}}
char *cp_notification_xml(const char *key,const cp_notification *d){if(!key||!d||!d->title||!cp_utf8_valid(key,strlen(key))||!cp_utf8_valid(d->title,strlen(d->title))||(d->body&&!cp_utf8_valid(d->body,strlen(d->body))))return NULL;
    builder b={0};literal(&b,"<toast launch=\"");escape(&b,key,true);literal(&b,"\"><visual><binding template=\"ToastGeneric\"><text>");escape(&b,d->title,false);literal(&b,"</text>");if(d->body){literal(&b,"<text>");escape(&b,d->body,false);literal(&b,"</text>");}literal(&b,"</binding></visual>");if(d->silent)literal(&b,"<audio silent=\"true\"/>");literal(&b,"</toast>");if(b.failed){free(b.p);return NULL;}return b.p;}
static char *copy(const char *s){size_t n=strlen(s)+1;char *p=malloc(n);if(p)memcpy(p,s,n);return p;}
char *cp_notification_tag(const char *key){if(!key||!cp_utf8_valid(key,strlen(key)))return NULL;size_t units=0,length=strlen(key);uint64_t hash=UINT64_C(0xcbf29ce484222325);for(size_t i=0;i<length;i++)hash=(hash^(unsigned char)key[i])*UINT64_C(0x100000001b3);
    for(size_t at=0;at<length;){uint_least32_t c;at+=grapheme_decode_utf8(key+at,length-at,&c);units+=c>0xffff?2:1;}if(units<=64&&key[0]!='#')return copy(key);char text[18];snprintf(text,sizeof text,"#%016llx",(unsigned long long)hash);return copy(text);}
char *cp_notification_app_id(const char *stem){if(!stem||!cp_utf8_valid(stem,strlen(stem)))return NULL;char id[129];size_t out=0,length=strlen(stem);for(size_t at=0;at<length&&out<128;){uint_least32_t c;at+=grapheme_decode_utf8(stem+at,length-at,&c);id[out++]=(char)((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='.'||c=='-'||c=='_'?c:'_');}id[out]=0;return copy(out?id:"cpui-app");}
void cp_notification_free(char *p){free(p);}
