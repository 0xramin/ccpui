#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "c_port.h"
#include "c_port_edit.h"
#include <stdio.h>
#include <string.h>
typedef struct {cp_ui *ui;char value[4096],other[64];unsigned frames,depth,max_depth,nested_count;bool nested,gdi;} state;
static int checks,failures;
#define CHECK(x) do{checks++;if(!(x)){failures++;fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);}}while(0)
static void frame(cp_ui *u,void *user){state *s=user;if(s->gdi&&!s->ui)cp_native_color_text(u,false);s->ui=u;s->frames++;s->depth++;if(s->depth>s->max_depth)s->max_depth=s->depth;cp_text_input_ex(u,10,(cp_rect){10,10,380,36},s->value,sizeof s->value,(cp_edit_options){.autofocus=true});cp_text_input_ex(u,20,(cp_rect){10,60,380,36},s->other,sizeof s->other,(cp_edit_options){0});if(s->nested){s->nested=false;for(unsigned i=0;i<(s->nested_count?s->nested_count:100);i++)SendMessageW(u->native_window,WM_KEYDOWN,VK_BACK,(LPARAM)1|((LPARAM)1<<30));SendMessageW(u->native_window,WM_CHAR,'Q',1);}s->depth--;}
/* A native timer requests a redraw after test-owned application state changes. */
static void paint(HWND hwnd){SendMessageW(hwnd,WM_TIMER,1,0);SendMessageW(hwnd,WM_PAINT,0,0);}
static void reset(state *s,HWND hwnd,const char *text){strcpy_s(s->value,sizeof s->value,text);s->ui->focus=10;paint(hwnd);}
static void key(HWND hwnd,WPARAM key,unsigned repeat){SendMessageW(hwnd,WM_KEYDOWN,key,(LPARAM)1|(repeat?((LPARAM)1<<30):0));}
int main(int argc,char **argv){state s={0};s.gdi=argc>1&&!strcmp(argv[1],"--gdi");memset(s.value,'a',100);strcpy_s(s.other,sizeof s.other,"second");BYTE old[256],empty[256]={0};bool keyboard=GetKeyboardState(old)!=FALSE;if(keyboard)SetKeyboardState(empty);
 cp_window_desc desc={"C own-window native key ordering",420,130,false,frame,&s};cp_window_options options=cp_window_default_options();options.hidden=true;cp_window *w=cp_window_open_ex(&desc,&options);CHECK(w&&s.ui);if(!w||!s.ui)return 1;HWND hwnd=s.ui->native_window;DWORD pid=0;GetWindowThreadProcessId(hwnd,&pid);CHECK(IsWindow(hwnd)&&pid==GetCurrentProcessId());if(pid!=GetCurrentProcessId()){cp_window_destroy(w);return 1;}
 for(unsigned i=0;i<100;i++)key(hwnd,VK_BACK,i);paint(hwnd);CHECK(s.value[0]==0);
 reset(&s,hwnd,"abcd");key(hwnd,VK_BACK,0);SendMessageW(hwnd,WM_CHAR,'X',1);paint(hwnd);CHECK(!strcmp(s.value,"abcX"));
 SendMessageW(hwnd,WM_CHAR,'a',1);key(hwnd,VK_HOME,0);SendMessageW(hwnd,WM_CHAR,'Z',1);paint(hwnd);CHECK(!strcmp(s.value,"ZabcXa"));
 reset(&s,hwnd,"");for(unsigned i=0;i<1000;i++)SendMessageW(hwnd,WM_CHAR,'a'+i%26,1);paint(hwnd);CHECK(strlen(s.value)==1000);for(unsigned i=0;i<1000&&s.value[i];i++)CHECK(s.value[i]=='a'+i%26);
 reset(&s,hwnd,"");for(unsigned i=0;i<300;i++){SendMessageW(hwnd,WM_CHAR,0xd83d,1);SendMessageW(hwnd,WM_CHAR,0xde00,1);}paint(hwnd);CHECK(strlen(s.value)==1200&&cp_utf8_valid(s.value,strlen(s.value)));for(unsigned i=0;i<300&&strlen(s.value)>=4*(i+1);i++)CHECK(!memcmp(s.value+4*i,"\xf0\x9f\x98\x80",4));
 reset(&s,hwnd,"first");strcpy_s(s.other,sizeof s.other,"second");paint(hwnd);key(hwnd,VK_TAB,0);SendMessageW(hwnd,WM_CHAR,'Z',1);paint(hwnd);CHECK(!strcmp(s.value,"first"));CHECK(!strcmp(s.other,"secondZ"));CHECK(s.ui->focus==20);
 reset(&s,hwnd,"first");for(unsigned i=0;i<33;i++)key(hwnd,VK_TAB,i);paint(hwnd);CHECK(s.ui->focus==20);
 char many[101];memset(many,'a',100);many[100]=0;reset(&s,hwnd,many);s.nested=true;paint(hwnd);for(unsigned i=0;i<4;i++)paint(hwnd);CHECK(!strcmp(s.value,"Q"));CHECK(s.max_depth==1);
 char flood[1001];memset(flood,'a',1000);flood[1000]=0;reset(&s,hwnd,flood);s.nested_count=1000;s.nested=true;paint(hwnd);SendMessageW(hwnd,WM_CHAR,'R',1);for(unsigned i=0;i<16;i++)paint(hwnd);CHECK(!strcmp(s.value,"QR"));CHECK(s.max_depth==1);
 cp_window_destroy(w);if(keyboard)SetKeyboardState(old);printf("Own-window native key/text order: %d checks, %d failures, %u callbacks; no desktop input\n",checks,failures,s.frames);return failures?1:0;}
