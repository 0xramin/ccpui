#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "c_port.h"
#include "c_port_access.h"
#include <stdio.h>
typedef struct {int frames;cp_window *seen;} state;
static void frame(cp_ui *u,void *user){state *s=user;s->frames++;s->seen=cp_window_from_ui(u);cp_label(u,(cp_rect){10,10,180,30},"Independent C window",u->theme.text);}
static DWORD WINAPI wake_thread(void *data){return cp_wake(*(cp_waker *)data)?0:1;}
static bool wait_frame(state *s,int previous){
    ULONGLONG until=GetTickCount64()+3000;
    while(s->frames<=previous&&GetTickCount64()<until){if(cp_windows_step(false)<0)return false;SwitchToThread();}return s->frames>previous;
}
int main(void){
    state a={0},b={0};cp_window_desc da={"C multiwindow A",220,100,false,frame,&a},db={"C multiwindow B",220,100,false,frame,&b};
    cp_window *wa=cp_window_open(&da),*wb=cp_window_open(&db);if(!wa||!wb)return 1;
    if(a.seen!=wa||b.seen!=wb||!cp_window_alive(wa)||!cp_window_alive(wb))return 2;
    if(!cp_window_set_title(wa,"C multiwindow / UTF-8"))return 3;
    cp_window_show(wa,true);cp_window_show(wb,true);for(int i=0;i<100;i++)cp_windows_step(false);
    int before=a.frames;cp_waker wake=cp_window_waker(wa);HANDLE thread=CreateThread(NULL,0,wake_thread,&wake,0,NULL);if(!thread)return 4;
    if(!wait_frame(&a,before))return 5;if(WaitForSingleObject(thread,3000)!=WAIT_OBJECT_0)return 6;DWORD code=1;GetExitCodeThread(thread,&code);CloseHandle(thread);if(code)return 7;
    cp_window_close(wa);if(cp_window_alive(wa)||!cp_window_alive(wb))return 8;cp_window_destroy(wa);if(cp_wake(wake))return 9;
    before=b.frames;if(!cp_wake(cp_window_waker(wb))||!wait_frame(&b,before))return 10;
    cp_window_close(wb);cp_window_destroy(wb);if(cp_uia_attached_windows())return 11;
    printf("multiwindow passed; A frames=%d B frames=%d; cross-thread wake and independent close passed\n",a.frames,b.frames);return 0;
}
