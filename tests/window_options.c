#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "c_port.h"
#include "c_port_theme.h"
#include "c_port_platform.h"
#include <stdio.h>
#include <math.h>
static int checks,failures;static HWND native;static cp_ui *alpha_ui;static unsigned alpha_calls;
static void alpha_frame(cp_ui *u,void *user){(void)user;native=u->native_window;alpha_ui=u;alpha_calls++;cp_fill_rect(u->canvas,(cp_rect){10,10,40,30},0x80ff0000);}
#define CHECK(x) do{checks++;if(!(x)){if(failures<15)fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);failures++;}}while(0)
static void frame(cp_ui *u,void *user){(void)user;native=u->native_window;}
static bool close_enough(float a,float b){return fabsf(a-b)<1.1f;}
int main(void){
    cp_window_desc desc={"C window options",240,160,false,frame,NULL};cp_window_options options=cp_window_default_options();options.min_width=120;options.min_height=80;options.max_width=400;options.max_height=300;
    cp_window *w=cp_window_open_ex(&desc,&options);CHECK(w&&native);if(!w)return 1;cp_window_state s;
    CHECK(cp_window_get_state(w,&s)&&close_enough(s.width,240)&&close_enough(s.height,160));CHECK(!cp_window_set_size(w,NAN,100));CHECK(!cp_window_set_position(w,INFINITY,0));
    CHECK(cp_window_set_size(w,999,1));CHECK(cp_window_get_state(w,&s)&&close_enough(s.width,400)&&close_enough(s.height,80));
    CHECK(cp_window_set_limits(w,150,90,320,240));CHECK(cp_window_get_state(w,&s)&&close_enough(s.width,320)&&close_enough(s.height,90));CHECK(!cp_window_set_limits(w,400,90,320,240));
    CHECK(cp_window_set_position(w,25,30));CHECK(cp_window_get_state(w,&s)&&close_enough(s.x,25)&&close_enough(s.y,30));
    CHECK(cp_window_set_topmost(w,true));CHECK(cp_window_get_state(w,&s)&&s.topmost);CHECK(cp_window_set_topmost(w,false));
    CHECK(cp_window_set_click_through(w,true));CHECK(cp_window_get_state(w,&s)&&s.click_through);CHECK((GetWindowLongPtrW(native,GWL_EXSTYLE)&(WS_EX_TRANSPARENT|WS_EX_LAYERED))==(WS_EX_TRANSPARENT|WS_EX_LAYERED));
    CHECK(cp_window_set_click_through(w,false));CHECK(cp_window_get_state(w,&s)&&!s.click_through);
    float width=s.width,height=s.height;CHECK(cp_window_set_fullscreen(w,true));CHECK(cp_window_get_state(w,&s)&&s.fullscreen&&s.width>width);CHECK(!cp_window_set_size(w,200,100));CHECK(cp_window_set_fullscreen(w,true));
    CHECK(cp_window_set_fullscreen(w,false));CHECK(cp_window_get_state(w,&s)&&!s.fullscreen&&close_enough(s.width,width)&&close_enough(s.height,height));
    CHECK(cp_window_request_attention(w,CP_ATTENTION_INFORMATIONAL));CHECK(cp_window_request_attention(w,CP_ATTENTION_INFORMATIONAL));CHECK(cp_window_request_attention(w,CP_ATTENTION_NONE));CHECK(!cp_window_request_attention(w,(cp_attention)3));
    cp_window_close(w);CHECK(!cp_window_set_size(w,200,100)&&!cp_window_get_state(w,&s));cp_window_destroy(w);
    options=cp_window_default_options();options.decorated=false;options.resizable=false;options.click_through=true;w=cp_window_open_ex(&desc,&options);CHECK(w&&cp_window_get_state(w,&s)&&s.click_through);CHECK(!(GetWindowLongPtrW(native,GWL_STYLE)&WS_CAPTION));cp_window_destroy(w);
    options.max_width=20;options.min_width=30;CHECK(!cp_window_open_ex(&desc,&options));
    options=cp_window_default_options();options.transparent=true;options.unfocused=true;options.skip_taskbar=true;options.hidden=true;options.has_position=true;options.x=95;options.y=85;
    desc.frame=alpha_frame;w=cp_window_open_ex(&desc,&options);CHECK(w&&alpha_ui);if(w){
        CHECK(alpha_calls==1);CHECK(!IsWindowVisible(native));CHECK((GetWindowLongPtrW(native,GWL_EXSTYLE)&(WS_EX_TOOLWINDOW|WS_EX_LAYERED))==(WS_EX_TOOLWINDOW|WS_EX_LAYERED));CHECK(!(GetWindowLongPtrW(native,GWL_STYLE)&WS_CAPTION));
        CHECK(cp_window_get_state(w,&s)&&close_enough(s.x,95)&&close_enough(s.y,85));
        cp_canvas *c=alpha_ui->canvas;CHECK(c&&c->pixels[0]==0);int x=(int)(20*c->scale),y=(int)(20*c->scale);CHECK(c->pixels[(size_t)y*c->stride+x]==0x80800000);
        CHECK(cp_window_set_click_through(w,true)&&cp_window_set_click_through(w,false));CHECK(GetWindowLongPtrW(native,GWL_EXSTYLE)&WS_EX_LAYERED);
        uint8_t icon[16*16*4];for(size_t i=0;i<sizeof icon;i+=4){icon[i]=255;icon[i+1]=100;icon[i+2]=20;icon[i+3]=128;}
        CHECK(!cp_window_set_icon(w,icon,0,16,64));CHECK(cp_window_set_icon(w,icon,16,16,64));HICON h=(HICON)SendMessageW(native,WM_GETICON,ICON_BIG,0);CHECK(h!=NULL);
        ICONINFO details={0};CHECK(GetIconInfo(h,&details));if(details.hbmColor)DeleteObject(details.hbmColor);if(details.hbmMask)DeleteObject(details.hbmMask);
        MSG msg;while(PeekMessageW(&msg,NULL,0,0,PM_REMOVE)){TranslateMessage(&msg);DispatchMessageW(&msg);}
        GdiFlush();
        DWORD gdi=GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS),objects=GetGuiResources(GetCurrentProcess(),GR_USEROBJECTS);
        for(int i=0;i<200;i++)CHECK(cp_window_set_icon(w,icon,16,16,64));
        while(PeekMessageW(&msg,NULL,0,0,PM_REMOVE)){TranslateMessage(&msg);DispatchMessageW(&msg);}
        GdiFlush();
        CHECK(GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS)<=gdi+32&&GetGuiResources(GetCurrentProcess(),GR_USEROBJECTS)<=objects+32);
        CHECK(cp_window_set_icon(w,NULL,0,0,0)&&!SendMessageW(native,WM_GETICON,ICON_BIG,0));
        CHECK(cp_window_set_appearance(w,CP_APPEARANCE_LIGHT,cp_light_theme(),cp_dark_theme(),1.5f));CHECK(alpha_ui->theme.text==cp_light_theme().text&&alpha_ui->theme.text_scale==1.5f&&!(alpha_ui->theme.background>>24));
        CHECK(cp_window_set_appearance(w,CP_APPEARANCE_DARK,cp_light_theme(),cp_dark_theme(),1));CHECK(alpha_ui->theme.text==cp_dark_theme().text);
        CHECK(cp_window_set_appearance(w,CP_APPEARANCE_SYSTEM,cp_light_theme(),cp_dark_theme(),0));CHECK(alpha_ui->theme.text==(cp_system_dark()?cp_dark_theme():cp_light_theme()).text&&alpha_ui->theme.text_scale==cp_system_text_scale());
        CHECK(!cp_window_set_appearance(w,(cp_appearance)9,cp_light_theme(),cp_dark_theme(),1));CHECK(!cp_window_set_appearance(w,CP_APPEARANCE_LIGHT,cp_light_theme(),cp_dark_theme(),NAN));
        SendMessageW(native,WM_SETTINGCHANGE,0,0);CHECK(alpha_ui->theme.text_scale==cp_system_text_scale());
        CHECK(cp_window_set_size(w,180,110));CHECK(cp_wake(cp_window_waker(w)));SendMessageW(native,WM_PAINT,0,0);CHECK(alpha_calls>=2&&alpha_ui->canvas->pixels[0]==0);cp_window_destroy(w);
    }
    options=cp_window_default_options();options.has_position=true;options.x=NAN;CHECK(!cp_window_open_ex(&desc,&options));
    CHECK(!cp_font_resource_create(NULL,100));CHECK(!cp_font_resource_create("invalid",7));
    printf("window options checks=%d failures=%d\n",checks,failures);return failures?1:0;
}
