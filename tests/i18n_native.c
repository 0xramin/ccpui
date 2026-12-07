#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "c_port_i18n.h"
#include <stdio.h>
#include <string.h>
typedef struct {cp_translations *catalog;LONG failures;unsigned frames;bool japanese;} context;
static void frame(cp_ui *u,void *user){context *c=user;if(u->translations!=c->catalog)cp_ui_translations(u,c->catalog);char text[128];cp_translate(c->catalog,"saved",NULL,0,text,sizeof text);c->japanese=!strcmp(text,"保存しました")&&!strcmp(u->locale.cancel,cp_locale_ja().cancel);c->frames++;cp_label(u,(cp_rect){10,10,200,32},text,u->theme.text);}
static DWORD WINAPI change(void *user){context *c=user;if(!cp_translations_set_language(c->catalog,"ja"))InterlockedIncrement(&c->failures);return 0;}
static DWORD WINAPI format_many(void *user){context *c=user;for(int i=0;i<1000;i++){char text[128];size_t n=cp_translate(c->catalog,"saved",NULL,0,text,sizeof text);if(!n||(strcmp(text,"Saved")&&strcmp(text,"保存しました")))InterlockedIncrement(&c->failures);}return 0;}
int main(void){cp_translations *t=cp_translations_create();if(!t)return 1;context a={t},b={t};int failures=0;
    if(cp_translations_add(t,"en","saved = Saved\n")||cp_translations_add(t,"ja","saved = 保存しました\n")||!cp_translations_set_language(t,"en"))failures++;
    cp_window_options options=cp_window_default_options();options.unfocused=true;cp_window_desc desc={"C translation wake test",240,100,false,frame,&a};cp_window *wa=cp_window_open_ex(&desc,&options);desc.user=&b;cp_window *wb=cp_window_open_ex(&desc,&options);if(!wa||!wb)failures++;
    HANDLE readers[8]={0};for(int i=0;i<8;i++){readers[i]=CreateThread(NULL,0,format_many,&a,0,NULL);if(!readers[i])failures++;}
    HANDLE setter=CreateThread(NULL,0,change,&a,0,NULL);if(!setter)failures++;else{if(WaitForSingleObject(setter,5000)!=WAIT_OBJECT_0)failures++;CloseHandle(setter);}
    ULONGLONG deadline=GetTickCount64()+5000;while(wa&&wb&&(!a.japanese||!b.japanese)&&GetTickCount64()<deadline){if(cp_windows_step(false)<=0)break;MsgWaitForMultipleObjects(0,NULL,FALSE,10,QS_ALLINPUT);}
    if(!a.japanese||!b.japanese||a.frames<2||b.frames<2)failures++;
    for(int i=0;i<8;i++)if(readers[i]){if(WaitForSingleObject(readers[i],10000)!=WAIT_OBJECT_0)failures++;CloseHandle(readers[i]);}
    failures+=(int)a.failures;cp_window_destroy(wa);cp_window_destroy(wb);if(!cp_translations_set_language(t,"en"))failures++;cp_translations_destroy(t);
    printf("Fluent native windows=%u/%u frames; 8 concurrent readers x 1000; worker language wake failures=%d\n",a.frames,b.frames,failures);return failures?1:0;
}
