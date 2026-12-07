#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "c_port.h"
#include "c_port_widgets.h"
#include <stdio.h>
#include <math.h>
typedef struct {int stage,failures;ULONGLONG deadline;} state;
#define CHECK(x) do{if(!(x)){fprintf(stderr,"native input stage=%d failure: %s\n",s->stage,#x);s->failures++;}}while(0)
/* Hidden validation windows do not receive ordinary paint messages. Explicitly
 * paint this test's own window after each queued input, without desktop input. */
static void post(state *s,HWND hwnd,UINT message,WPARAM wp,LPARAM lp){if(!PostMessageW(hwnd,message,wp,lp)){s->failures++;PostQuitMessage(2);}else if(message!=WM_PAINT&&message!=WM_CLOSE)PostMessageW(hwnd,WM_PAINT,0,0);}
static void frame(cp_ui *u,void *user){state *s=user;HWND hwnd=u->native_window;if(GetTickCount64()>s->deadline){s->failures++;PostQuitMessage(3);return;}
    switch(s->stage){
    case 0:s->stage=1;post(s,hwnd,WM_RBUTTONDOWN,MK_RBUTTON,MAKELPARAM(20,24));break;
    case 1:if(!u->input.secondary_pressed)break;CHECK(u->input.secondary_down);CHECK(fabsf(u->input.mouse_x-20/u->canvas->scale)<.01f);s->stage=2;CHECK(cp_wake(cp_window_waker(cp_window_from_ui(u))));post(s,hwnd,WM_PAINT,0,0);break;
    case 2:CHECK(u->input.secondary_down&&!u->input.secondary_pressed);s->stage=3;post(s,hwnd,WM_RBUTTONUP,0,MAKELPARAM(20,24));break;
    case 3:if(!u->input.secondary_released)break;CHECK(!u->input.secondary_down);s->stage=4;post(s,hwnd,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(40,48));break;
    case 4:if(!u->input.pressed)break;CHECK(u->input.down&&u->input.clicks==1);s->stage=5;post(s,hwnd,WM_LBUTTONUP,0,MAKELPARAM(40,48));break;
    case 5:if(!u->input.released)break;CHECK(!u->input.down&&u->input.clicks==1);s->stage=6;post(s,hwnd,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(40,48));break;
    case 6:if(!u->input.pressed)break;CHECK(u->input.down&&u->input.clicks==2);s->stage=7;post(s,hwnd,WM_LBUTTONUP,0,MAKELPARAM(40,48));break;
    case 7:if(!u->input.released)break;CHECK(!u->input.down&&u->input.clicks==2);s->stage=8;post(s,hwnd,WM_MOUSEHWHEEL,MAKEWPARAM(0,WHEEL_DELTA/2),0);break;
    case 8:if(!u->input.wheel_x)break;CHECK(u->input.wheel_x==.5f);s->stage=9;post(s,hwnd,WM_MOUSELEAVE,0,0);break;
    case 9:if(u->input.mouse_x>=0)break;CHECK(!cp_hit(u,(cp_rect){0,0,100,100}));s->stage=10;post(s,hwnd,WM_LBUTTONDOWN,MK_LBUTTON,MAKELPARAM(40,48));break;
    case 10:if(!u->input.pressed)break;CHECK(u->input.down);s->stage=11;post(s,hwnd,WM_CANCELMODE,0,0);break;
    case 11:if(!u->input.cancel)break;CHECK(u->input.released&&!u->input.down);s->stage=12;post(s,hwnd,WM_CLOSE,0,0);break;
    default:break;
    }
}
int main(void){state s={0};s.deadline=GetTickCount64()+5000;cp_window_desc desc={"C native input validation",180,100,true,frame,&s};int result=cp_run(&desc);printf("native input stages=%d/12 failures=%d exit=%d\n",s.stage,s.failures,result);return result||s.failures||s.stage!=12?1:0;}
