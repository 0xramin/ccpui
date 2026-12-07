/* C adaptation of Project Fluent's recursive-descent syntax parser and dedent
 * rules. Apache-2.0; see third_party/fluent/NOTICE and LICENSE. */
#include "ftl_internal.h"
#include "c_port_edit.h"
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
void *ftl_alloc(ftl_arena *a,size_t n){
    size_t align=
#ifdef _MSC_VER
    16;
#else
    _Alignof(max_align_t);
#endif
    if(n>SIZE_MAX-align){a->failed=true;return NULL;}n=(n+align-1)/align*align;
    ftl_block *b=a->blocks;if(!b||n>b->capacity-b->used){size_t cap=n>8192?n:8192;if(cap>SIZE_MAX-sizeof *b){a->failed=true;return NULL;}b=calloc(1,sizeof *b+cap);if(!b){a->failed=true;return NULL;}b->capacity=cap;b->next=a->blocks;a->blocks=b;}
    void *p=(unsigned char *)(b+1)+b->used;b->used+=n;return p;
}
char *ftl_copy(ftl_arena *a,const char *s,size_t n){if(n==SIZE_MAX){a->failed=true;return NULL;}char *p=ftl_alloc(a,n+1);if(p){memcpy(p,s,n);p[n]=0;}return p;}
void ftl_free(ftl_arena *a){ftl_block *b=a->blocks;while(b){ftl_block *next=b->next;free(b);b=next;}memset(a,0,sizeof *a);}
typedef struct {ftl_resource *r;char *source;size_t at,length;const char *error;unsigned depth;} parser;
static bool letter(char c){return (c>='a'&&c<='z')||(c>='A'&&c<='Z');}
static bool digit(char c){return c>='0'&&c<='9';}
static bool idchar(char c){return letter(c)||digit(c)||c=='_'||c=='-';}
static char current(parser *p){return p->source[p->at];}
static bool expect(parser *p,char c){if(current(p)!=c){p->error="E0003";return false;}p->at++;return true;}
static void spaces(parser *p){while(current(p)==' ')p->at++;}
static void blank(parser *p){while(current(p)==' '||current(p)=='\n')p->at++;}
static bool line_end(parser *p){if(current(p)=='\n'){p->at++;return true;}if(!current(p))return true;p->error="E0003";return false;}
static size_t blank_block(parser *p,size_t at){for(;;){size_t start=at;while(p->source[at]==' ')at++;if(p->source[at]=='\n'){at++;continue;}if(!p->source[at])return at;return start;}}
static bool continuation(parser *p,size_t at){size_t start=at;while(p->source[at]==' ')at++;char c=p->source[at];return c=='{'||(at>start&&c&&c!='}'&&c!='.'&&c!='['&&c!='*');}
static ftl_node *node(parser *p,ftl_kind kind){ftl_node *n=ftl_alloc(&p->r->arena,sizeof *n);if(n)n->kind=kind;else p->error="OOM";return n;}
static const char *identifier(parser *p){size_t start=p->at;if(!letter(current(p))){p->error="E0004";return NULL;}while(idchar(current(p)))p->at++;char *name=ftl_copy(&p->r->arena,p->source+start,p->at-start);if(!name)p->error="OOM";return name;}
static void link(ftl_node ***tail,ftl_node *n){if(n){**tail=n;*tail=&n->next;}}
static ftl_node *pattern(parser *,bool);
static ftl_node *expression(parser *);
static ftl_node *inline_expression(parser *);
static ftl_node *maybe_pattern(parser *p){size_t save=p->at;spaces(p);if(current(p)&&current(p)!='\n')return pattern(p,false);size_t next=blank_block(p,p->at);if(continuation(p,next)){p->at=next;return pattern(p,true);}p->at=save;return NULL;}
static ftl_node *placeable(parser *p){if(++p->depth>128){p->error="DEPTH";p->depth--;return NULL;}if(!expect(p,'{')){p->depth--;return NULL;}blank(p);ftl_node *n=node(p,FTL_PLACEABLE);if(n)n->child=expression(p);if(!p->error)expect(p,'}');p->depth--;return n;}
static ftl_node *pattern(parser *p,bool block){
    ftl_node *result=node(p,FTL_PATTERN);if(!result)return NULL;ftl_node **tail=&result->child;size_t common=SIZE_MAX;
    if(block){size_t start=p->at;spaces(p);common=p->at-start;ftl_node *indent=node(p,FTL_INDENT);if(!indent)return result;indent->name=ftl_copy(&p->r->arena,p->source+start,p->at-start);link(&tail,indent);}
    while(current(p)&&!p->error){
        char ch=current(p);
        if(ch=='\n'){
            size_t save=p->at,next=blank_block(p,p->at);if(!continuation(p,next))break;
            size_t lines=0;for(size_t i=save;i<next;i++)if(p->source[i]=='\n')lines++;p->at=next;size_t start=p->at;spaces(p);size_t count=p->at-start;if(count<common)common=count;
            ftl_node *indent=node(p,FTL_INDENT);char *text=ftl_alloc(&p->r->arena,lines+count+1);if(!indent||!text)return result;memset(text,'\n',lines);memset(text+lines,' ',count);indent->name=text;link(&tail,indent);
        }else if(ch=='{')link(&tail,placeable(p));
        else if(ch=='}'){p->error="E0027";break;}
        else{size_t start=p->at;while(current(p)&&current(p)!='{'&&current(p)!='}'&&current(p)!='\n')p->at++;ftl_node *text=node(p,FTL_TEXT);if(!text)return result;text->name=ftl_copy(&p->r->arena,p->source+start,p->at-start);link(&tail,text);}
    }
    if(p->r->arena.failed)return result;
    ftl_node **slot=&result->child,*last=NULL;while(*slot){ftl_node *n=*slot;if(n->kind==FTL_INDENT){size_t length=strlen(n->name),remove=common<length?common:length;((char *)n->name)[length-remove]=0;n->kind=FTL_TEXT;if(!*n->name){*slot=n->next;continue;}}
        last=n;slot=&n->next;
    }
    if(last&&last->kind==FTL_TEXT){size_t length=strlen(last->name);while(length&&(last->name[length-1]==' '||last->name[length-1]=='\n'||last->name[length-1]=='\r'))length--;((char *)last->name)[length]=0;}
    return result;
}
static ftl_node *number(parser *p){size_t start=p->at;if(current(p)=='-')p->at++;if(!digit(current(p))){p->error="E0004";return NULL;}while(digit(current(p)))p->at++;if(current(p)=='.'){p->at++;if(!digit(current(p))){p->error="E0004";return NULL;}while(digit(current(p)))p->at++;}ftl_node *n=node(p,FTL_NUMBER);if(n)n->name=ftl_copy(&p->r->arena,p->source+start,p->at-start);return n;}
static int hex(char c){if(c>='0'&&c<='9')return c-'0';if(c>='a'&&c<='f')return c-'a'+10;if(c>='A'&&c<='F')return c-'A'+10;return -1;}
static size_t encode(char *s,uint32_t c){if(c>0x10ffff||(c>=0xd800&&c<=0xdfff))c=0xfffd;if(c<128){s[0]=(char)c;return 1;}if(c<2048){s[0]=(char)(0xc0|(c>>6));s[1]=(char)(0x80|(c&63));return 2;}if(c<65536){s[0]=(char)(0xe0|(c>>12));s[1]=(char)(0x80|(c>>6&63));s[2]=(char)(0x80|(c&63));return 3;}s[0]=(char)(0xf0|(c>>18));s[1]=(char)(0x80|(c>>12&63));s[2]=(char)(0x80|(c>>6&63));s[3]=(char)(0x80|(c&63));return 4;}
static ftl_node *string(parser *p){if(!expect(p,'"'))return NULL;size_t start=p->at,scan=start;while(scan<p->length&&p->source[scan]!='"'&&p->source[scan]!='\n'){if(p->source[scan]=='\\'&&scan+1<p->length)scan++;scan++;}
    char *out=ftl_alloc(&p->r->arena,scan-start+1);ftl_node *n=node(p,FTL_STRING);if(!out||!n)return NULL;size_t used=0;
    while(current(p)&&current(p)!='"'&&current(p)!='\n'&&!p->error){char c=current(p);p->at++;if(c!='\\'){out[used++]=c;continue;}c=current(p);if(!c){p->error="E0025";break;}p->at++;
        if(c=='\\'||c=='"')out[used++]=c;
        else if(c=='u'||c=='U'){unsigned count=c=='u'?4:6;uint32_t value=0;for(unsigned i=0;i<count;i++){int h=hex(current(p));if(h<0){p->error="E0026";break;}value=(value<<4)|(unsigned)h;p->at++;}if(!p->error)used+=encode(out+used,value);}
        else p->error="E0025";
    }
    if(current(p)=='\n')p->error="E0020";if(!p->error)expect(p,'"');out[used]=0;n->name=out;n->length=used;return n;
}
static ftl_node *arguments(parser *p){if(!expect(p,'('))return NULL;blank(p);ftl_node *first=NULL,**tail=&first;bool named=false;
    while(current(p)&&current(p)!=')'&&!p->error){ftl_node *value=inline_expression(p);if(!value)break;blank(p);ftl_node *arg=node(p,FTL_ARGUMENT);if(!arg)break;
        if(current(p)==':'){if(value->kind!=FTL_MESSAGE||value->attribute){p->error="E0009";break;}arg->name=value->name;named=true;p->at++;blank(p);
            for(ftl_node *old=first;old;old=old->next)if(old->name&&!strcmp(old->name,arg->name)){p->error="E0022";break;}
            if(current(p)=='"')value=string(p);else if(digit(current(p))||(current(p)=='-'&&digit(p->source[p->at+1])))value=number(p);else{p->error="E0014";break;}
        }else if(named){p->error="E0021";break;}arg->child=value;link(&tail,arg);blank(p);if(current(p)!=',')break;p->at++;blank(p);
    }if(!p->error)expect(p,')');return first;
}
static ftl_node *inline_impl(parser *);
static ftl_node *inline_expression(parser *p){if(++p->depth>256){p->depth--;p->error="DEPTH";return NULL;}ftl_node *n=inline_impl(p);p->depth--;return n;}
static ftl_node *inline_impl(parser *p){
    char c=current(p);if(c=='{')return placeable(p);if(digit(c)||(c=='-'&&digit(p->source[p->at+1])))return number(p);if(c=='"')return string(p);
    ftl_kind kind=FTL_MESSAGE;if(c=='$'){kind=FTL_VARIABLE;p->at++;}else if(c=='-'){kind=FTL_TERM;p->at++;}else if(!letter(c)){p->error="E0028";return NULL;}
    ftl_node *n=node(p,kind);if(!n)return NULL;n->name=identifier(p);if(p->error)return n;if(kind==FTL_VARIABLE)return n;
    if(kind==FTL_MESSAGE){size_t save=p->at;blank(p);if(current(p)=='('){n->kind=FTL_FUNCTION;for(const char *s=n->name;*s;s++)if(*s>='a'&&*s<='z')p->error="E0008";if(!p->error)n->args=arguments(p);return n;}p->at=save;}
    if(current(p)=='.'){p->at++;n->attribute=identifier(p);}
    if(kind==FTL_TERM){size_t save=p->at;blank(p);if(current(p)=='(')n->args=arguments(p);else p->at=save;}return n;
}
static ftl_node *expression(parser *p){ftl_node *selector=inline_expression(p);if(!selector||p->error)return selector;blank(p);
    if(current(p)=='-'&&p->source[p->at+1]=='>'){
        if(selector->kind==FTL_MESSAGE){p->error=selector->attribute?"E0018":"E0016";return selector;}if(selector->kind==FTL_TERM&&!selector->attribute){p->error="E0017";return selector;}if(selector->kind==FTL_PLACEABLE){p->error="E0029";return selector;}
        p->at+=2;spaces(p);if(!line_end(p))return selector;blank(p);ftl_node *result=node(p,FTL_SELECT);if(!result)return NULL;result->child=selector;ftl_node **tail=&result->variants;bool has_default=false;
        while((current(p)=='['||current(p)=='*')&&!p->error){ftl_node *v=node(p,FTL_VARIANT);if(!v)break;if(current(p)=='*'){if(has_default){p->error="E0015";break;}v->default_variant=has_default=true;p->at++;}if(!expect(p,'['))break;blank(p);
            ftl_node *key=digit(current(p))||current(p)=='-'?number(p):node(p,FTL_STRING);if(key&&key->kind==FTL_STRING){key->name=identifier(p);if(key->name)key->length=strlen(key->name);}v->args=key;blank(p);if(!expect(p,']'))break;v->child=maybe_pattern(p);if(!v->child&&!p->error)p->error="E0012";link(&tail,v);if(!line_end(p))break;blank(p);
        }
        if(!p->error&&!result->variants)p->error="E0011";if(!p->error&&!has_default)p->error="E0010";return result;
    }
    if(selector->kind==FTL_TERM&&selector->attribute)p->error="E0019";return selector;
}
ftl_resource *ftl_parse(const char *source){
    if(!source)return NULL;size_t length=strlen(source);if(!cp_utf8_valid(source,length))return NULL;ftl_resource *r=calloc(1,sizeof *r);if(!r)return NULL;
    char *text=ftl_alloc(&r->arena,length+1);if(!text){ftl_resource_free(r);return NULL;}size_t n=0;for(size_t i=0;i<length;i++){if(source[i]=='\r'&&i+1<length&&source[i+1]=='\n')continue;text[n++]=source[i];}
    parser p={r,text,0,n,NULL,0};ftl_entry **tail=&r->entries;ftl_problem **problems=&r->problems;
    while(p.at<n&&!r->arena.failed){p.at=blank_block(&p,p.at);if(!current(&p))break;size_t start=p.at;p.error=NULL;
        if(current(&p)=='#'){unsigned level=0;while(current(&p)=='#'&&level<3){p.at++;level++;}if(current(&p)&&current(&p)!=' '&&current(&p)!='\n')p.error="E0003";while(current(&p)&&current(&p)!='\n')p.at++;if(!p.error){line_end(&p);continue;}}
        else if(letter(current(&p))||current(&p)=='-'){
            ftl_entry *entry=ftl_alloc(&r->arena,sizeof *entry);if(!entry){p.error="OOM";break;}if(current(&p)=='-'){entry->term=true;p.at++;}entry->name=identifier(&p);spaces(&p);if(!p.error)expect(&p,'=');if(!p.error)entry->value=maybe_pattern(&p);
            if(entry->term&&!entry->value&&!p.error)p.error="E0006";ftl_node **attributes=&entry->attributes;
            while(!p.error){size_t save=p.at;blank(&p);if(current(&p)!='.'){p.at=save;break;}p.at++;ftl_node *attribute=node(&p,FTL_ATTRIBUTE);if(!attribute)break;attribute->name=identifier(&p);spaces(&p);if(!p.error)expect(&p,'=');if(!p.error)attribute->child=maybe_pattern(&p);if(!attribute->child&&!p.error)p.error="E0012";if(p.error&&(entry->value||entry->attributes)&&!r->arena.failed){p.at=save;p.error=NULL;break;}link(&attributes,attribute);}
            if(!entry->value&&!entry->attributes&&!p.error)p.error="E0005";if(!p.error)line_end(&p);
            if(!p.error){*tail=entry;tail=&entry->next;if(entry->term)r->stats.terms++;else r->stats.messages++;continue;}
        }else p.error="E0002";
        size_t error=p.at,line=1;for(size_t i=0;i<error&&i<n;i++)if(text[i]=='\n')line++;
        ftl_problem *problem=ftl_alloc(&r->arena,sizeof *problem);if(!problem)break;problem->code=p.error?p.error:"OOM";problem->line=line;*problems=problem;problems=&problem->next;r->stats.junk++;
        size_t rewind=p.at<n?p.at:n;while(rewind>start&&text[rewind-1]!='\n')rewind--;if(rewind>start)p.at=rewind;else p.at=start;
        if(p.at==start){while(p.at<n&&text[p.at]!='\n')p.at++;if(p.at<n)p.at++;}
        while(p.at<n&&!letter(current(&p))&&current(&p)!='-'&&current(&p)!='#'){while(p.at<n&&text[p.at]!='\n')p.at++;if(p.at<n)p.at++;}
    }
    if(r->arena.failed){ftl_resource_free(r);return NULL;}return r;
}
void ftl_resource_free(ftl_resource *r){if(r){ftl_free(&r->arena);free(r);}}
