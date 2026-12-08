/* Windows taskbar badges. C COM ABI; native GDI glyphs, not upstream font pixels. */
#define WIN32_LEAN_AND_MEAN
#define UNICODE
#define COBJMACROS
#include <stdbool.h>
#include <windows.h>
#include <shobjidl.h>
#include <math.h>
#include <stdlib.h>
#include "window_shell.h"
HICON cp_taskbar_badge_icon(const wchar_t *text,int size,uint32_t fill,uint32_t ink){
    if(!text||size<8||size>256)return NULL;
    HDC dc=CreateCompatibleDC(NULL);if(!dc)return NULL;HICON icon=NULL;HBITMAP image=NULL,mask=NULL;HFONT font=NULL;HGDIOBJ old_bitmap=NULL,old_font=NULL;
    BITMAPINFO info={0};info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);info.bmiHeader.biWidth=size;info.bmiHeader.biHeight=-size;info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;info.bmiHeader.biCompression=BI_RGB;
    uint32_t *pixels=NULL;image=CreateDIBSection(dc,&info,DIB_RGB_COLORS,(void **)&pixels,NULL,0);if(!image||!pixels)goto done;
    old_bitmap=SelectObject(dc,image);if(!old_bitmap||old_bitmap==HGDI_ERROR){old_bitmap=NULL;goto done;}
    int px=(int)roundf(size*.7f);font=CreateFontW(-px,0,0,0,FW_BOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,DEFAULT_PITCH,L"Segoe UI");if(!font)goto done;
    old_font=SelectObject(dc,font);if(!old_font||old_font==HGDI_ERROR){old_font=NULL;goto done;}
    SIZE measured={0};int length=lstrlenW(text);if(!GetTextExtentPoint32W(dc,text,length,&measured))goto done;
    if(measured.cx>size*.8f){SelectObject(dc,old_font);DeleteObject(font);px=(int)fmaxf(6,floorf(px*size*.8f/measured.cx));
        font=CreateFontW(-px,0,0,0,FW_BOLD,FALSE,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,ANTIALIASED_QUALITY,DEFAULT_PITCH,L"Segoe UI");if(!font)goto done;SelectObject(dc,font);}
    PatBlt(dc,0,0,size,size,BLACKNESS);SetBkMode(dc,TRANSPARENT);SetTextColor(dc,RGB(255,255,255));RECT r={size/10,0,size-size/10,size};
    DrawTextW(dc,text,length,&r,DT_CENTER|DT_VCENTER|DT_SINGLELINE|DT_NOPREFIX);GdiFlush();
    for(int y=0;y<size;y++)for(int x=0;x<size;x++){
        float dx=x+.5f-size*.5f,dy=y+.5f-size*.5f,a=fminf(1,fmaxf(0,size*.5f+.5f-sqrtf(dx*dx+dy*dy)));
        unsigned alpha=(unsigned)roundf(a*255),glyph=(pixels[y*size+x]>>8)&255;uint32_t out=alpha<<24;
        for(unsigned shift=0;shift<=16;shift+=8){unsigned color=((((fill>>shift)&255)*(255-glyph)+((ink>>shift)&255)*glyph)+127)/255;out|=((color*alpha+127)/255)<<shift;}pixels[y*size+x]=out;
    }
    size_t mask_bytes=(size_t)((size+15)/16)*2*(size_t)size;void *zero=calloc(1,mask_bytes);mask=zero?CreateBitmap(size,size,1,1,zero):NULL;free(zero);if(mask){ICONINFO ii={TRUE,0,0,mask,image};icon=CreateIconIndirect(&ii);}
done:
    if(old_font)SelectObject(dc,old_font);if(font)DeleteObject(font);if(old_bitmap)SelectObject(dc,old_bitmap);if(image)DeleteObject(image);if(mask)DeleteObject(mask);DeleteDC(dc);return icon;
}
bool cp_taskbar_overlay(HWND hwnd,const wchar_t *text,uint32_t fill,uint32_t ink){
    HRESULT init=CoInitializeEx(NULL,COINIT_APARTMENTTHREADED);ITaskbarList3 *taskbar=NULL;bool ok=false;
    HRESULT hr=CoCreateInstance(&CLSID_TaskbarList,NULL,CLSCTX_INPROC_SERVER,&IID_ITaskbarList3,(void **)&taskbar);
    if(SUCCEEDED(hr)&&taskbar){HICON icon=text?cp_taskbar_badge_icon(text,GetSystemMetricsForDpi(SM_CXSMICON,GetDpiForWindow(hwnd)),fill,ink):NULL;
        if(!text||icon)ok=SUCCEEDED(ITaskbarList3_HrInit(taskbar))&&SUCCEEDED(ITaskbarList3_SetOverlayIcon(taskbar,hwnd,icon,text?text:L""));
        if(icon)DestroyIcon(icon);ITaskbarList3_Release(taskbar);}
    if(SUCCEEDED(init))CoUninitialize();return ok;
}
