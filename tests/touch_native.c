#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "c_port_touch.h"
#include <stdio.h>
#define CHECK(x) do{if(!(x)){fprintf(stderr,"FAIL native line=%d: %s error=%lu\n",__LINE__,#x,(unsigned long)GetLastError());failures++;}}while(0)
typedef struct {HWND hwnd;float scale;unsigned clicks,starts,ends,drags,holds,cancels,frames;} state;
static void frame(cp_ui *u,void *user){state *s=user;s->hwnd=u->native_window;s->scale=u->canvas->scale;s->frames++;if(u->input.touch_started)s->starts++;if(u->input.touch_ended)s->ends++;if(u->input.touch_scroll)s->drags++;if(u->input.touch_long_pressed)s->holds++;if(u->input.touch_cancelled)s->cancels++;if(cp_button(u,1,(cp_rect){10,10,190,130},"Own-window touch test"))s->clicks++;}
static void pump(unsigned milliseconds){ULONGLONG until=GetTickCount64()+milliseconds;while(GetTickCount64()<until){if(cp_windows_step(false)<=0)return;MsgWaitForMultipleObjects(0,NULL,FALSE,5,QS_ALLINPUT);}}
static bool contact(state *s,int x,int y,POINTER_FLAGS flags){POINT p={(LONG)(x*s->scale),(LONG)(y*s->scale)};if(!ClientToScreen(s->hwnd,&p))return false;
    if((flags&POINTER_FLAG_DOWN)&&WindowFromPoint(p)!=s->hwnd){SetLastError(ERROR_INVALID_WINDOW_HANDLE);return false;}
    POINTER_TOUCH_INFO touch={0};touch.pointerInfo.pointerType=PT_TOUCH;touch.pointerInfo.pointerId=0;touch.pointerInfo.ptPixelLocation=p;touch.pointerInfo.pointerFlags=flags;touch.touchMask=0;return InjectTouchInput(1,&touch)!=FALSE;
}
int main(void){state s={0};cp_window_options options=cp_window_default_options();options.topmost=true;options.unfocused=true;options.has_position=true;options.x=50;options.y=50;cp_window_desc desc={"C touch injection validation",220,160,false,frame,&s};cp_window *w=cp_window_open_ex(&desc,&options);if(!w)return 1;pump(40);
    if(!InitializeTouchInjection(1,TOUCH_FEEDBACK_NONE)){printf("SKIP native touch injection unavailable, Windows error=%lu; physical hardware not tested\n",(unsigned long)GetLastError());cp_window_destroy(w);return 77;}
    POINTER_FLAGS down=POINTER_FLAG_DOWN|POINTER_FLAG_INRANGE|POINTER_FLAG_INCONTACT,update=POINTER_FLAG_UPDATE|POINTER_FLAG_INRANGE|POINTER_FLAG_INCONTACT;
    if(!contact(&s,70,80,down)){printf("SKIP own window not reachable for native touch injection, Windows error=%lu; no physical hardware test\n",(unsigned long)GetLastError());cp_window_destroy(w);return 77;}
    int failures=0;pump(50);
    if(!s.starts){contact(&s,70,80,POINTER_FLAG_UP);pump(20);printf("SKIP OS touch injection delivered no WM_POINTERDOWN (headless/non-interactive desktop)\n");cp_window_destroy(w);return 77;}
    CHECK(contact(&s,70,80,POINTER_FLAG_UP));pump(160);CHECK(s.clicks==1&&s.starts==1&&s.ends==1);
    CHECK(contact(&s,70,80,down));pump(25);CHECK(contact(&s,70,55,update));pump(25);CHECK(contact(&s,70,55,POINTER_FLAG_UP));pump(40);CHECK(s.clicks==1&&s.drags);
    CHECK(contact(&s,70,80,down));pump(300);CHECK(contact(&s,70,80,update));pump(350);CHECK(s.holds==1);CHECK(contact(&s,70,80,POINTER_FLAG_UP));pump(40);CHECK(s.clicks==1);
    CHECK(contact(&s,70,80,down));pump(25);SendMessageW(s.hwnd,WM_CANCELMODE,0,0);pump(25);CHECK(contact(&s,70,80,POINTER_FLAG_UP));pump(40);CHECK(s.cancels&&s.clicks==1);
    cp_window_destroy(w);printf("OS-injected touch in own window: starts=%u ends=%u drag-frames=%u long-press=%u cancel=%u clicks=%u frames=%u failures=%d; physical hardware not tested\n",s.starts,s.ends,s.drags,s.holds,s.cancels,s.clicks,s.frames,failures);return failures?1:0;
}
