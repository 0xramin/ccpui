#define WIN32_LEAN_AND_MEAN
#include <stdbool.h>
#include <windows.h>
#include "c_port.h"
#include "../src/window_shell.h"
#include <stdio.h>
static int checks,failures;
#define CHECK(x) do{checks++;if(!(x)){if(failures<15)fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);failures++;}}while(0)
static void frame(cp_ui *u,void *user){(void)u;(void)user;}
int main(void){
    CHECK(!cp_app_set_badge("1",0xffcc2222,0xffffffff));CHECK(!cp_taskbar_badge_icon(NULL,32,0,0));CHECK(!cp_taskbar_badge_icon(L"1",7,0,0));
    HICON icon=cp_taskbar_badge_icon(L"12",32,0xffbb2222,0xffffffff);CHECK(icon!=NULL);if(!icon)return 1;
    ICONINFO ii={0};CHECK(GetIconInfo(icon,&ii)!=FALSE);uint32_t pixels[32*32];BITMAPINFO info={0};info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);info.bmiHeader.biWidth=32;info.bmiHeader.biHeight=-32;info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;info.bmiHeader.biCompression=BI_RGB;
    HDC dc=CreateCompatibleDC(NULL);CHECK(GetDIBits(dc,ii.hbmColor,0,32,pixels,&info,DIB_RGB_COLORS)==32);DeleteDC(dc);DeleteObject(ii.hbmColor);DeleteObject(ii.hbmMask);DestroyIcon(icon);
    CHECK(!(pixels[0]>>24));CHECK((pixels[16*32+16]>>24)==255);bool ink=false,edge=false;
    for(size_t i=0;i<32*32;i++){unsigned a=pixels[i]>>24,r=(pixels[i]>>16)&255,g=(pixels[i]>>8)&255,b=pixels[i]&255;CHECK(r<=a&&g<=a&&b<=a);ink|=g>100;edge|=a>0&&a<255;}CHECK(ink&&edge);
    DWORD gdi=GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS),users=GetGuiResources(GetCurrentProcess(),GR_USEROBJECTS);
    for(int i=0;i<100;i++){icon=cp_taskbar_badge_icon(L"123456",24,0xffbb2222,0xffffffff);CHECK(icon!=NULL);if(icon)DestroyIcon(icon);}
    CHECK(GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS)==gdi);CHECK(GetGuiResources(GetCurrentProcess(),GR_USEROBJECTS)==users);
    cp_window_desc desc={"C taskbar badge test",180,100,false,frame,NULL};cp_window *a=cp_window_open(&desc);CHECK(a!=NULL);CHECK(cp_app_set_badge("12",0xffbb2222,0xffffffff));CHECK(cp_app_set_badge("12",0xffbb2222,0xffffffff));CHECK(!cp_app_set_badge("\xc0\xaf",0,0));
    cp_window *b=cp_window_open(&desc);CHECK(b!=NULL);cp_window_destroy(a);CHECK(cp_app_set_badge(NULL,0,0));cp_window_destroy(b);CHECK(!cp_app_set_badge(NULL,0,0));
    printf("badge checks=%d failures=%d; shell display policy is not asserted\n",checks,failures);return failures?1:0;
}
