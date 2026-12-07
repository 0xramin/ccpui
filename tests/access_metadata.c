#include "c_port_access.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
static int checks, failures;
#define CHECK(x) do {checks++; if(!(x)){failures++;fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);}} while(0)
int main(void){
 cp_ui u; cp_ui_init(&u,NULL,NULL); cp_access_node n;
 cp_access_begin(&u);
 char name[]="Heading", hint[]="Search", shortcut[]="Ctrl+F";
 cp_access_put_resolved(&u,(cp_access_node){.id=42,.role=CP_ACCESS_CHECKBOX,.name=name,.value="",.description="Description",.flags=CP_ACCESS_MIXED});
 cp_access_set_details(&u,42,(cp_access_details){hint,shortcut,CP_ACCESS_CURRENT_PAGE,CP_ACCESS_SORT_DESCENDING,CP_ACCESS_LIVE_POLITE,0.25});
 name[0]=hint[0]=shortcut[0]='X';
 for(unsigned i=0;i<2000;i++)cp_access_put_resolved(&u,(cp_access_node){.id=100+i,.role=CP_ACCESS_TEXT,.name="Force snapshot allocation growth with a longer copied string"});
 cp_access_finish(&u);
 CHECK(cp_access_find(&u,42,&n)); CHECK(!strcmp(n.name,"Heading"));CHECK(!strcmp(n.placeholder,"Search"));CHECK(!strcmp(n.shortcut,"Ctrl+F"));CHECK(!strcmp(n.description,"Description"));
 CHECK(n.flags&CP_ACCESS_MIXED);CHECK(n.current==CP_ACCESS_CURRENT_PAGE);CHECK(n.sort==CP_ACCESS_SORT_DESCENDING);CHECK(n.live==CP_ACCESS_LIVE_POLITE);CHECK(n.step==0.25);
 cp_access_begin(&u);cp_access_put_resolved(&u,(cp_access_node){.id=42,.role=CP_ACCESS_PROGRESS,.name="Loading",.flags=CP_ACCESS_READONLY});
 cp_access_set_details(&u,42,(cp_access_details){.placeholder="Still loading",.step=NAN});
 cp_access_set_details(&u,42,(cp_access_details){.shortcut="Alt+L",.step=-1});cp_access_finish(&u);
 CHECK(cp_access_find(&u,42,&n));CHECK(n.role==CP_ACCESS_PROGRESS);CHECK(!strcmp(n.placeholder,"Still loading"));CHECK(!strcmp(n.shortcut,"Alt+L"));CHECK(n.step==0);CHECK(n.current==CP_ACCESS_CURRENT_NONE);
 CHECK(cp_access_previous(&u,42,&n));CHECK(!strcmp(n.placeholder,"Search"));CHECK(!strcmp(n.shortcut,"Ctrl+F"));
 cp_ui_dispose(&u);printf("Accessibility snapshot metadata: %d checks, %d failures\n",checks,failures);return failures?1:0;
}
