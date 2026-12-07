#include "c_port_notify.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
static int checks,failures;
#define CHECK(x) do{checks++;if(!(x)){if(failures<15)fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);failures++;}}while(0)
extern int cp_notify_self_test(void);
extern int cp_notify_live_test(void);
static unsigned nibble(char c){return c>='0'&&c<='9'?(unsigned)(c-'0'):c>='a'&&c<='f'?(unsigned)(c-'a'+10):16;}
static char *decode(const char *hex){if(!strcmp(hex,"-"))hex="";size_t n=strlen(hex);if(n%2)return NULL;char *p=malloc(n/2+1);if(!p)return NULL;for(size_t i=0;i<n;i+=2){unsigned a=nibble(hex[i]),b=nibble(hex[i+1]);if(a>15||b>15){free(p);return NULL;}p[i/2]=(char)(a*16+b);}p[n/2]=0;return p;}
static int reference(const char *path){FILE *f=fopen(path,"r");if(!f)return 1;char type;int count=0,silent;char key[32768],title[32768],body[32768],xml[32768],tag[32768],id[32768];
    while(fscanf(f," %c",&type)==1){if(type!='X'||fscanf(f,"%32767s%32767s%32767s%d%32767s%32767s%32767s",key,title,body,&silent,xml,tag,id)!=7){fclose(f);return 1;}
        char *k=decode(key),*t=decode(title),*b=strcmp(body,"~")?decode(body):NULL,*x=decode(xml),*g=decode(tag),*a=decode(id);if(!k||!t||!x||!g||!a){fclose(f);return 1;}cp_notification d={t,b,false,silent!=0};
        char *actual=cp_notification_xml(k,&d);CHECK(actual&&!strcmp(actual,x));free(actual);actual=cp_notification_tag(k);CHECK(actual&&!strcmp(actual,g));free(actual);actual=cp_notification_app_id(k);CHECK(actual&&!strcmp(actual,a));free(actual);
        free(k);free(t);free(b);free(x);free(g);free(a);count++;
    }fclose(f);printf("original notification formatting cases=%d\n",count);return count==256?0:1;
}
int main(int argc,char **argv){
    if(argc==2&&!strcmp(argv[1],"--live"))return cp_notify_live_test()?1:0;
    if(argc==2&&reference(argv[1]))return 2;
    cp_notification d={"Approval needed","Run it?",false,false};char *s=cp_notification_xml("task-42",&d);
    CHECK(s&&!strcmp(s,"<toast launch=\"task-42\"><visual><binding template=\"ToastGeneric\"><text>Approval needed</text><text>Run it?</text></binding></visual></toast>"));free(s);
    d=(cp_notification){"Done",NULL,false,true};s=cp_notification_xml("k",&d);CHECK(s&&!strcmp(s,"<toast launch=\"k\"><visual><binding template=\"ToastGeneric\"><text>Done</text></binding></visual><audio silent=\"true\"/></toast>"));free(s);
    d=(cp_notification){"<a href=\"x\">R&D</a>","it's\x01\tok\xef\xbf\xbf",false,false};s=cp_notification_xml("a\tb\nc\rd",&d);
    CHECK(s&&strstr(s,"launch=\"a&#9;b&#10;c&#13;d\""));CHECK(s&&strstr(s,"<text>&lt;a href=&quot;x&quot;&gt;R&amp;D&lt;/a&gt;</text>"));CHECK(s&&strstr(s,"<text>it&apos;s\tok</text>"));free(s);
    char key[300];memset(key,'k',65);key[65]=0;s=cp_notification_tag(key);CHECK(s&&strlen(s)==17&&s[0]=='#');char *again=cp_notification_tag(s);CHECK(again&&strcmp(again,s));free(again);free(s);
    key[64]=0;s=cp_notification_tag(key);CHECK(s&&!strcmp(s,key));free(s);key[0]=0;for(int i=0;i<32;i++)strcat(key,"\xf0\x9f\x98\x80");s=cp_notification_tag(key);CHECK(s&&!strcmp(s,key));free(s);strcat(key,"x");s=cp_notification_tag(key);CHECK(s&&strlen(s)==17);free(s);
    s=cp_notification_app_id("Agent Console 2.0");CHECK(s&&!strcmp(s,"Agent_Console_2.0"));free(s);s=cp_notification_app_id("\xe6\x8e\xa7\xe5\x88\xb6\xe5\x8f\xb0");CHECK(s&&!strcmp(s,"___"));free(s);s=cp_notification_app_id("");CHECK(s&&!strcmp(s,"cpui-app"));free(s);
    CHECK(!cp_notification_xml("\xc0\xaf",&d));CHECK(!cp_notification_tag("\xc0\xaf"));CHECK(!cp_notification_app_id("\xc0\xaf"));CHECK(!cp_notification_xml("x",NULL));
    printf("notification content checks=%d failures=%d\n",checks,failures);return failures+cp_notify_self_test()?1:0;
}
