#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include "drop_win32.h"
#include <stdlib.h>
#include <string.h>
#include <limits.h>
typedef struct {char **paths;size_t count,capacity;} paths;
struct cp_drop_store {paths pending,current;};
static void clear(paths *p){for(size_t i=0;i<p->count;i++)free(p->paths[i]);p->count=0;}
static void release(paths *p){clear(p);free(p->paths);memset(p,0,sizeof *p);}
static bool reserve(paths *p,size_t count){if(count<=p->capacity)return true;if(count>SIZE_MAX/sizeof(char *))return false;size_t cap=p->capacity?p->capacity:8;while(cap<count){if(cap>SIZE_MAX/2){cap=count;break;}cap*=2;}if(cap>SIZE_MAX/sizeof(char *))cap=count;char **next=realloc(p->paths,cap*sizeof *next);if(!next)return false;p->paths=next;p->capacity=cap;return true;}
bool cp_drop_push(cp_drop_store **out,void *handle){if(!out||!handle)return false;HDROP drop=handle;UINT count=DragQueryFileW(drop,UINT_MAX,NULL,0);if(!count)return true;paths incoming={0};if(!reserve(&incoming,count))return false;
 for(UINT i=0;i<count;i++){UINT length=DragQueryFileW(drop,i,NULL,0);if(length>=INT_MAX||length>SIZE_MAX/sizeof(WCHAR)-1){release(&incoming);return false;}WCHAR *wide=malloc(((size_t)length+1)*sizeof *wide);if(!wide){release(&incoming);return false;}UINT copied=DragQueryFileW(drop,i,wide,length+1);if(copied!=length){free(wide);release(&incoming);return false;}int bytes=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,wide,(int)length,NULL,0,NULL,NULL);if(bytes<=0){free(wide);release(&incoming);return false;}char *text=malloc((size_t)bytes+1);if(!text){free(wide);release(&incoming);return false;}int converted=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,wide,(int)length,text,bytes,NULL,NULL);free(wide);if(converted!=bytes){free(text);release(&incoming);return false;}text[bytes]=0;incoming.paths[incoming.count++]=text;}
 cp_drop_store *s=*out;if(!s){s=calloc(1,sizeof *s);if(!s){release(&incoming);return false;}*out=s;}if(incoming.count>SIZE_MAX-s->pending.count||!reserve(&s->pending,s->pending.count+incoming.count)){release(&incoming);return false;}memcpy(s->pending.paths+s->pending.count,incoming.paths,incoming.count*sizeof(char *));s->pending.count+=incoming.count;free(incoming.paths);return true;
}
void cp_drop_begin(cp_drop_store *s,cp_input *input){if(!input)return;input->dropped=NULL;input->dropped_count=0;if(!s)return;clear(&s->current);paths swap=s->current;s->current=s->pending;s->pending=swap;input->dropped=(const char *const *)s->current.paths;input->dropped_count=s->current.count;}
bool cp_drop_pending(const cp_drop_store *s){return s&&s->pending.count!=0;}
void cp_drop_dispose(cp_drop_store *s){if(s){release(&s->pending);release(&s->current);free(s);}}
