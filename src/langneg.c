/* C adaptation of fluent-langneg 0.13.1 Lookup, default features (no CLDR).
 * Apache-2.0; its small MockLikelySubtags table is intentionally retained. */
#include "ftl_internal.h"
#include <string.h>
typedef struct {char language[9],script[5],region[4],variants[32][9];size_t count;} langid;
static bool alpha(char c){return c>='a'&&c<='z';}
static bool digit(char c){return c>='0'&&c<='9';}
static bool parse(const char *text,langid *id){
    memset(id,0,sizeof *id);char part[9];size_t section=0;
    while(text&&*text){size_t n=0;bool letters=true,numbers=true;while(*text&&*text!='-'&&*text!='_'){if(n==8)return false;char c=*text++;if(c>='A'&&c<='Z')c+=32;if(!alpha(c))letters=false;if(!digit(c))numbers=false;if(!alpha(c)&&!digit(c))return false;part[n++]=c;}part[n]=0;
        if(!n)return false;
        if(!section){if(!letters||n<2)return false;strcpy(id->language,part);if(!strcmp(part,"und"))id->language[0]=0;}
        else if(!id->script[0]&&!id->region[0]&&!id->count&&letters&&n==4)strcpy(id->script,part);
        else if(!id->region[0]&&!id->count&&((n==2&&letters)||(n==3&&numbers)))strcpy(id->region,part);
        else{if(!((n>=5&&n<=8)||(n==4&&digit(part[0])))||id->count==32)return false;size_t i=0;while(i<id->count&&strcmp(id->variants[i],part)<0)i++;if(i<id->count&&!strcmp(id->variants[i],part))return false;memmove(id->variants+i+1,id->variants+i,(id->count-i)*sizeof *id->variants);strcpy(id->variants[i],part);id->count++;}
        section++;if(*text){text++;if(!*text)return false;}
    }return section!=0;
}
static bool field(const char *a,const char *b,bool arange,bool brange){return (arange&&!*a)||(brange&&!*b)||!strcmp(a,b);}
static bool matches(const langid *a,const langid *b,bool arange,bool brange){if(!field(a->language,b->language,arange,brange)||!field(a->script,b->script,arange,brange)||!field(a->region,b->region,arange,brange))return false;if((arange&&!a->count)||(brange&&!b->count))return true;if(a->count!=b->count)return false;for(size_t i=0;i<a->count;i++)if(strcmp(a->variants[i],b->variants[i]))return false;return true;}
static bool maximize(langid *id){
    if(!id->count&&!id->script[0]){
        if(!id->region[0]){if(!strcmp(id->language,"en")){strcpy(id->script,"latn");strcpy(id->region,"us");return true;}if(!strcmp(id->language,"fr")){strcpy(id->script,"latn");strcpy(id->region,"fr");return true;}if(!strcmp(id->language,"sr")){strcpy(id->script,"cyrl");strcpy(id->region,"sr");return true;}}
        if(!strcmp(id->language,"sr")&&!strcmp(id->region,"ru")){strcpy(id->script,"latn");strcpy(id->region,"sr");return true;}
        if(!strcmp(id->language,"az")&&!strcmp(id->region,"ir")){strcpy(id->script,"arab");return true;}
        if(!strcmp(id->language,"zh")&&(!strcmp(id->region,"gb")||!strcmp(id->region,"us"))){strcpy(id->script,"hant");return true;}
    }
    const char *regions[]={"az","bg","cs","de","es","fi","fr","hu","it","lt","lv","nl","pl","ro","ru"};for(size_t i=0;i<sizeof regions/sizeof *regions;i++)if(!strcmp(id->language,regions[i])){strcpy(id->region,regions[i]);return true;}return false;
}
static size_t lookup(langid *request,const char *const *available,size_t count,bool arange,bool brange){for(size_t i=0;i<count;i++){langid a;if(parse(available[i],&a)&&matches(&a,request,arange,brange))return i;}return SIZE_MAX;}
size_t ftl_language_choose(const char *tag,const char *const *available,size_t count){
    langid request;if(!parse(tag,&request))return SIZE_MAX;size_t found=lookup(&request,available,count,false,false);if(found!=SIZE_MAX)return found;
    found=lookup(&request,available,count,true,false);if(found!=SIZE_MAX)return found;if(!request.language[0])return SIZE_MAX;
    if(maximize(&request)){found=lookup(&request,available,count,true,false);if(found!=SIZE_MAX)return found;}
    request.count=0;found=lookup(&request,available,count,true,true);if(found!=SIZE_MAX)return found;
    request.region[0]=0;if(maximize(&request)){found=lookup(&request,available,count,true,false);if(found!=SIZE_MAX)return found;}
    request.region[0]=0;return lookup(&request,available,count,true,true);
}
