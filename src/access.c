#include "c_port_access.h"
#include "c_port_widgets.h"
#include <stdlib.h>
#include <string.h>
#include <math.h>
typedef struct {cp_access_node node;size_t name,value,description,placeholder,shortcut;} record;
typedef struct {record *records;size_t count,capacity;char *strings;size_t used,string_capacity;} buffer;
typedef struct {buffer front,back;uint64_t automatic,last;} access_store;
static access_store *get(cp_ui *u){
    if(!u->access_store){u->access_store=calloc(1,sizeof(access_store));if(!u->access_store)u->failed=true;}return u->access_store;
}
void cp_access_begin(cp_ui *u){access_store *s=u->access_store;if(s){s->back.count=s->back.used=0;s->automatic=s->last=0;}}
static bool copy_string(buffer *b,const char *text,size_t *at){
    if(!text)text="";size_t n=strlen(text)+1;if(n>SIZE_MAX-b->used)return false;
    if(b->used+n>b->string_capacity){size_t cap=b->used+n;if(cap<SIZE_MAX/2)cap*=2;char *p=realloc(b->strings,cap);if(!p)return false;b->strings=p;b->string_capacity=cap;}
    *at=b->used;memcpy(b->strings+b->used,text,n);b->used+=n;return true;
}
void cp_access_put_resolved(cp_ui *u,cp_access_node node){
    if(!node.id)return;access_store *s=get(u);if(!s)return;buffer *b=&s->back;size_t index=0;
    while(index<b->count&&b->records[index].node.id!=node.id)index++;
    if(index==b->capacity){size_t cap=b->capacity?b->capacity*2:64;if(cap>SIZE_MAX/sizeof(record)){u->failed=true;return;}record *p=realloc(b->records,cap*sizeof *p);if(!p){u->failed=true;return;}b->records=p;b->capacity=cap;}
    size_t name,value,description,placeholder,shortcut;if(!copy_string(b,node.name,&name)||!copy_string(b,node.value,&value)||!copy_string(b,node.description,&description)||!copy_string(b,node.placeholder,&placeholder)||!copy_string(b,node.shortcut,&shortcut)){u->failed=true;return;}
    node.name=node.value=node.description=node.placeholder=node.shortcut=NULL;if(u->disabled)node.flags|=CP_ACCESS_DISABLED;
    b->records[index]=(record){node,name,value,description,placeholder,shortcut};if(index==b->count)b->count++;s->last=node.id;
}
void cp_access_put(cp_ui *u,uint64_t id,cp_access_role role,cp_rect r,const char *name,const char *value,double number,double min,double max,unsigned flags){cp_access_put_resolved(u,(cp_access_node){cp_ui_id(u,id),u->popup_scope,role,r,name,value,number,min,max,flags});}
void cp_access_label(cp_ui *u,cp_rect r,const char *text){
    if(!text||!*text)return;access_store *s=get(u);if(!s)return;buffer *b=&s->back;
    for(size_t i=b->count;i-->0;){record *n=b->records+i;if(n->node.id==s->last){
        cp_rect p=n->node.rect;cp_access_role role=n->node.role;
        if(role==CP_ACCESS_MENU||role==CP_ACCESS_MENUBAR||role==CP_ACCESS_GROUP||role==CP_ACCESS_DIALOG||role==CP_ACCESS_LIST||role==CP_ACCESS_TREE||role==CP_ACCESS_TABLIST||role==CP_ACCESS_TABLE||role==CP_ACCESS_ROW)break;
        if(r.x>=p.x&&r.y>=p.y&&r.x+r.w<=p.x+p.w+1&&r.y+r.h<=p.y+p.h+1){
            if(n->node.role==CP_ACCESS_CUSTOM){size_t at;if(copy_string(b,text,&at))n->name=at;else u->failed=true;}return;
        }break;
    }}
    uint64_t id=cp_id_u64(UINT64_C(0xa11e000000000000),++s->automatic);id=cp_ui_id(u,id);
    cp_access_put_resolved(u,(cp_access_node){id,u->popup_scope,CP_ACCESS_TEXT,r,text,"",0,0,0,CP_ACCESS_READONLY});
}
void cp_access_finish(cp_ui *u){access_store *s=u->access_store;if(s){buffer swap=s->front;s->front=s->back;s->back=swap;}}
size_t cp_access_count(const cp_ui *u){const access_store *s=u->access_store;return s?s->front.count:0;}
bool cp_access_get(const cp_ui *u,size_t index,cp_access_node *out){
    const access_store *s=u->access_store;if(!out||!s||index>=s->front.count)return false;record r=s->front.records[index];*out=r.node;out->name=s->front.strings+r.name;out->value=s->front.strings+r.value;out->description=s->front.strings+r.description;out->placeholder=s->front.strings+r.placeholder;out->shortcut=s->front.strings+r.shortcut;return true;
}
bool cp_access_find(const cp_ui *u,uint64_t id,cp_access_node *out){for(size_t i=0;i<cp_access_count(u);i++){cp_access_node node;if(cp_access_get(u,i,&node)&&node.id==id){if(out)*out=node;return true;}}return false;}
void cp_access_dispose(cp_ui *u){access_store *s=u->access_store;if(s){free(s->front.records);free(s->front.strings);free(s->back.records);free(s->back.strings);free(s);u->access_store=NULL;}}

size_t cp_access_build_count(const cp_ui *u){const access_store *s=u->access_store;return s?s->back.count:0;}
uint64_t cp_access_annotate_field(cp_ui *u,size_t from,const char *label,const char *description,unsigned flags){
    access_store *s=u->access_store;if(!s)return 0;buffer *b=&s->back;
    for(size_t i=from;i<b->count;i++){record *r=b->records+i;if(r->node.role==CP_ACCESS_TEXT||r->node.role==CP_ACCESS_MENU||r->node.role==CP_ACCESS_MENUBAR||r->node.role==CP_ACCESS_GROUP||r->node.role==CP_ACCESS_DIALOG||r->node.role==CP_ACCESS_LIST||r->node.role==CP_ACCESS_TREE||r->node.role==CP_ACCESS_TABLIST||r->node.role==CP_ACCESS_ROW)continue;
        size_t name,desc;if(!copy_string(b,label,&name)||!copy_string(b,description,&desc)){u->failed=true;return 0;}r->name=name;r->description=desc;r->node.flags|=flags;
        return r->node.flags&CP_ACCESS_DISABLED?0:r->node.id;
    }return 0;
}

cp_access_group cp_access_group_begin(cp_ui *u,uint64_t id,cp_access_role role,cp_rect rect,const char *label,unsigned flags){cp_access_put(u,id,role,rect,label,"",0,0,0,flags);return (cp_access_group){cp_access_build_count(u),cp_ui_id(u,id),u->popup_scope};}
void cp_access_group_end(cp_ui *u,cp_access_group group){access_store *s=u->access_store;if(!s)return;buffer *b=&s->back;bool selection=false;
    for(size_t i=group.from;i<b->count;i++){cp_access_node *n=&b->records[i].node;if(n->id!=group.id&&n->parent==group.parent){n->parent=group.id;if(n->role==CP_ACCESS_LISTITEM||n->role==CP_ACCESS_TAB||n->role==CP_ACCESS_TREEITEM)selection=true;}}
    if(selection)cp_access_flags(u,group.id,CP_ACCESS_SELECTION_CONTAINER,CP_ACCESS_SELECTION_CONTAINER);
}
void cp_access_flags(cp_ui *u,uint64_t id,unsigned mask,unsigned value){access_store *s=u->access_store;if(!s)return;for(size_t i=0;i<s->back.count;i++){cp_access_node *n=&s->back.records[i].node;if(n->id==id){n->flags=(n->flags&~mask)|(value&mask);return;}}}
void cp_access_set_position(cp_ui *u,uint64_t id,size_t total,size_t position,unsigned level){access_store *s=u->access_store;if(!s)return;for(size_t i=0;i<s->back.count;i++){cp_access_node *n=&s->back.records[i].node;if(n->id==id){n->size_of_set=total;n->position_in_set=position;n->level=level;return;}}}

bool cp_access_previous(const cp_ui *u,uint64_t id,cp_access_node *out){const access_store *s=u->access_store;if(!s||!out)return false;const buffer *b=&s->back;for(size_t i=0;i<b->count;i++){record r=b->records[i];if(r.node.id!=id)continue;*out=r.node;out->name=b->strings+r.name;out->value=b->strings+r.value;out->description=b->strings+r.description;out->placeholder=b->strings+r.placeholder;out->shortcut=b->strings+r.shortcut;return true;}return false;}

void cp_access_set_details(cp_ui *u,uint64_t id,cp_access_details details){access_store *s=u?u->access_store:NULL;if(!s)return;buffer *b=&s->back;for(size_t i=0;i<b->count;i++){record *r=b->records+i;if(r->node.id!=id)continue;size_t placeholder=r->placeholder,shortcut=r->shortcut;if((details.placeholder&&!copy_string(b,details.placeholder,&placeholder))||(details.shortcut&&!copy_string(b,details.shortcut,&shortcut))){u->failed=true;return;}r->placeholder=placeholder;r->shortcut=shortcut;r->node.current=details.current;r->node.sort=details.sort;r->node.live=details.live;r->node.step=isfinite(details.step)&&details.step>0?details.step:0;return;}}

void cp_access_set_numeric(cp_ui *u,uint64_t id,cp_access_role role,double value,double minimum,double maximum,double step){access_store *s=u?u->access_store:NULL;if(!s)return;for(size_t i=0;i<s->back.count;i++){cp_access_node *n=&s->back.records[i].node;if(n->id!=id)continue;n->role=role;n->number=value;n->min=minimum;n->max=maximum;n->step=isfinite(step)&&step>0?step:0;return;}}
