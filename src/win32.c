/* Win32/GDI/Uniscribe backend. Pure C; no Rust or C++ runtime. */
#define WIN32_LEAN_AND_MEAN
#define UNICODE
#define _UNICODE
#include <windows.h>
#include <windowsx.h>
#include <imm.h>
#include <shellapi.h>
#include <usp10.h>
#include <math.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include "c_port.h"
#include "c_port_edit.h"
#include "c_port_access.h"
#include "c_port_scene.h"
#include "c_port_draw.h"
#include "c_port_effects.h"
#include "c_port_platform.h"
#include "c_port_theme.h"
#include "c_port_i18n.h"
#include "text_color_win32.h"
#include "text_visual.h"
#include "font_memory_win32.h"
#include "c_port_touch.h"
#include "window_shell.h"
#include "drop_win32.h"
#include "touchpad_win32.h"
#ifndef DM_POINTERHITTEST
#define DM_POINTERHITTEST 0x0250
#endif
enum {TEXT_CACHE_SLOTS=128,TEXT_CACHE_UNITS=524288};
typedef struct {char *utf8;wchar_t *utf16;size_t bytes,length;int px,weight;bool italic;wchar_t family[128];uint64_t hash;HFONT font;SCRIPT_STRING_ANALYSIS analysis;float baseline,cap_height;uint64_t used;uint8_t *mask;int mask_width,mask_height;} text_run;
typedef struct input_pending {struct input_pending *next;cp_key_event key;size_t bytes;char text[1];} input_pending;
typedef HRESULT (WINAPI *dwm_flush_fn)(void);
typedef struct {
    CRITICAL_SECTION lock;
    CONDITION_VARIABLE changed;
    HWND hwnd;
    UINT wake_message;
    uint64_t generation;
    HANDLE thread;
    HMODULE dwm;
    dwm_flush_fn flush;
    LONG refs;
    LONG failed;
    LONG wake_pending;
    bool running,closed;
} frame_clock;
struct cp_window {
    HWND hwnd;DWORD owner;uint64_t generation;UINT wake_message;
    HDC dc;
    HBITMAP bitmap;
    HGDIOBJ original_bitmap;
    wchar_t font_family[128];int font_weight;bool font_italic;
    text_run runs[TEXT_CACHE_SLOTS];size_t cache_units,mask_bytes;uint64_t cache_clock,cache_hits,cache_misses;
    cp_canvas canvas;cp_scene *scene;cp_scene_stats scene_stats;cp_layer alpha;HICON icon;cp_dw_text *color_text;uint64_t font_generation;
    cp_ui ui;
    cp_drop_store *drops;cp_touchpad *touchpad;cp_input input;cp_touch touch;bool pointer_touch_supported;
    cp_window_desc desc;
    bool running,dirty,rendering,draining_input,was_animating,clock_tried,full_present_needed;int timer_kind;frame_clock *clock;input_pending *input_first,*input_last;
    struct cp_window *next;UINT taskbar_created;
    cp_window_options options;bool fullscreen;DWORD restore_style;WINDOWPLACEMENT placement;cp_attention attention;
    cp_rect max_rect;bool has_max_rect;
    bool appearance_set;cp_appearance appearance;cp_theme light_theme,dark_theme;float text_scale;
    int error;
    wchar_t high_surrogate;DWORD last_click;POINT click_point;unsigned click_count;bool have_click,tracking_mouse;
    LARGE_INTEGER start,last,frequency;
};
#ifdef _MSC_VER
#define CP_THREAD __declspec(thread)
#else
#define CP_THREAD _Thread_local
#endif
static CP_THREAD cp_window *windows;
static CP_THREAD wchar_t *app_badge;
static CP_THREAD uint32_t badge_fill,badge_ink;
typedef struct {HKEY key;HANDLE event;} setting_watch;
static CP_THREAD setting_watch settings[2];
static void watch_settings(void){
    const wchar_t *paths[2]={L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",L"Software\\Microsoft\\Accessibility"};
    for(int i=0;i<2;i++){setting_watch *s=settings+i;if(s->event)continue;
        if(RegOpenKeyExW(HKEY_CURRENT_USER,paths[i],0,KEY_NOTIFY,&s->key)!=ERROR_SUCCESS)continue;s->event=CreateEventW(NULL,FALSE,FALSE,NULL);
        if(!s->event||RegNotifyChangeKeyValue(s->key,FALSE,REG_NOTIFY_CHANGE_LAST_SET,s->event,TRUE)!=ERROR_SUCCESS){if(s->event)CloseHandle(s->event);RegCloseKey(s->key);memset(s,0,sizeof *s);}
    }
}
static void close_settings(void){for(int i=0;i<2;i++){if(settings[i].key)RegCloseKey(settings[i].key);if(settings[i].event)CloseHandle(settings[i].event);memset(settings+i,0,sizeof settings[i]);}}
static float elapsed_time(const cp_window *w){LARGE_INTEGER now;QueryPerformanceCounter(&now);return (float)((double)(now.QuadPart-w->start.QuadPart)/w->frequency.QuadPart);}
static void request_redraw(cp_window *w){w->dirty=true;if(w->hwnd)RedrawWindow(w->hwnd,NULL,NULL,RDW_INTERNALPAINT);}
static bool clock_active(const cp_window *w){return w->was_animating&&w->clock&&InterlockedCompareExchange(&w->clock->failed,0,0)==0;}
static void touchpad_wake(void *user){request_redraw((cp_window *)user);}
static void refresh_appearance(cp_window *w){if(!w->appearance_set)return;bool dark=w->appearance==CP_APPEARANCE_DARK||(w->appearance==CP_APPEARANCE_SYSTEM&&cp_system_dark());
    w->ui.theme=cp_theme_text_scale(dark?w->dark_theme:w->light_theme,w->text_scale>0?w->text_scale:cp_system_text_scale());if(w->options.transparent)w->ui.theme.background&=0xffffff;
    w->full_present_needed=true;request_redraw(w);
}
static void settings_changed(void){for(cp_window *w=windows;w;w=w->next)if(w->hwnd)refresh_appearance(w);}
static wchar_t *wide(const char *s){
    int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s,-1,NULL,0);if(!n)return NULL;
    wchar_t *p=malloc((size_t)n*sizeof *p);if(!p)return NULL;
    if(!MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s,-1,p,n)){free(p);return NULL;}return p;
}
static bool resize(cp_window *w,int width,int height){
    if(width<=0||height<=0)return true;
    float scale=(float)GetDpiForWindow(w->hwnd)/96.0f;
    if(w->bitmap&&w->canvas.width==width&&w->canvas.height==height&&w->canvas.scale==scale)return true;
    BITMAPINFO info={0};info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
    info.bmiHeader.biWidth=width;info.bmiHeader.biHeight=-height;
    info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;info.bmiHeader.biCompression=BI_RGB;
    void *pixels=NULL;HBITMAP next=CreateDIBSection(w->dc,&info,DIB_RGB_COLORS,&pixels,NULL,0);
    if(!next)return false;
    HGDIOBJ previous=SelectObject(w->dc,next);
    if(!previous||previous==HGDI_ERROR){DeleteObject(next);return false;}
    if(!w->original_bitmap)w->original_bitmap=previous;
    if(w->bitmap)DeleteObject(w->bitmap);w->bitmap=next;
    if(!cp_canvas_init(&w->canvas,pixels,width,height,width,scale)){w->error=3;return false;}
    w->full_present_needed=true;w->dirty=true;return true;
}
static void run_free(cp_window *w,text_run *r){
    if(r->mask){w->mask_bytes-=(size_t)r->mask_width*r->mask_height;free(r->mask);}
    if(r->analysis)ScriptStringFree(&r->analysis);if(r->font)DeleteObject(r->font);
    if(r->utf8)w->cache_units-=r->bytes+r->length;free(r->utf8);free(r->utf16);memset(r,0,sizeof *r);
}
static uint64_t fnv1a_bytes(uint64_t h,const void *data,size_t n){const unsigned char *p=(const unsigned char *)data;for(size_t i=0;i<n;i++){h^=p[i];h*=UINT64_C(1099511628211);}return h;}
static text_run *shape(cp_window *w,cp_canvas *c,const char *utf8,float size){
    if(!utf8||!*utf8||!isfinite(size))return NULL;
    int px=(int)roundf(fmaxf(1,fminf(512,size*c->scale)));size_t bytes=strlen(utf8);
    uint64_t hash=UINT64_C(14695981039346656037);unsigned char ital=w->font_italic?1:0;
    hash=fnv1a_bytes(hash,&px,sizeof px);hash=fnv1a_bytes(hash,&w->font_weight,sizeof w->font_weight);hash=fnv1a_bytes(hash,&ital,1);
    hash=fnv1a_bytes(hash,w->font_family,wcslen(w->font_family)*sizeof(wchar_t));hash=fnv1a_bytes(hash,utf8,bytes);
    for(size_t i=0;i<TEXT_CACHE_SLOTS;i++){text_run *r=w->runs+i;if(r->utf8&&r->hash==hash&&r->px==px&&r->weight==w->font_weight&&r->italic==w->font_italic&&!wcscmp(r->family,w->font_family)&&r->bytes==bytes&&!memcmp(r->utf8,utf8,bytes)){r->used=++w->cache_clock;w->cache_hits++;return r;}}
    w->cache_misses++;wchar_t *s=wide(utf8);if(!s)return NULL;size_t length=wcslen(s);if(!length||length>100000){free(s);return NULL;}
    size_t units=bytes+length;if(units>TEXT_CACHE_UNITS){free(s);return NULL;}
    size_t slot=0;
    for(;;){
        bool empty=false;slot=0;
        for(size_t i=0;i<TEXT_CACHE_SLOTS;i++){if(!w->runs[i].utf8){slot=i;empty=true;break;}if(w->runs[i].used<w->runs[slot].used)slot=i;}
        if(empty&&w->cache_units+units<=TEXT_CACHE_UNITS)break;
        if(empty){slot=0;for(size_t i=1;i<TEXT_CACHE_SLOTS;i++)if(w->runs[i].utf8&&(!w->runs[slot].utf8||w->runs[i].used<w->runs[slot].used))slot=i;}
        run_free(w,w->runs+slot);
    }
    char *copy=malloc(bytes+1);if(!copy){free(s);return NULL;}memcpy(copy,utf8,bytes+1);
    HFONT font=CreateFontW(-px,0,0,0,w->font_weight,w->font_italic,FALSE,FALSE,DEFAULT_CHARSET,OUT_DEFAULT_PRECIS,CLIP_DEFAULT_PRECIS,CLEARTYPE_QUALITY,DEFAULT_PITCH,w->font_family);
    int saved=font?SaveDC(w->dc):0;if(!saved){if(font)DeleteObject(font);free(s);free(copy);return NULL;}
    SelectObject(w->dc,font);SCRIPT_STRING_ANALYSIS analysis=NULL;
    HRESULT hr=ScriptStringAnalyse(w->dc,s,(int)length,(int)length*3/2+16,-1,SSA_GLYPHS|SSA_FALLBACK|SSA_LINK,0,NULL,NULL,NULL,NULL,NULL,&analysis);
    float gdi_baseline=0.0f,gdi_cap=0.0f;
    if(SUCCEEDED(hr)&&analysis){
        UINT otm_bytes=GetOutlineTextMetricsW(w->dc,0,NULL);
        if(otm_bytes>=sizeof(OUTLINETEXTMETRICW)){
            OUTLINETEXTMETRICW *otm=malloc(otm_bytes);
            if(otm&&GetOutlineTextMetricsW(w->dc,otm_bytes,otm)){
                gdi_baseline=(float)otm->otmTextMetrics.tmAscent;
                if(otm->otmsCapEmHeight>0&&otm->otmEMSquare>0)gdi_cap=(float)px*(float)otm->otmsCapEmHeight/(float)otm->otmEMSquare;
                else if(otm->otmTextMetrics.tmAscent>otm->otmTextMetrics.tmInternalLeading)gdi_cap=(float)(otm->otmTextMetrics.tmAscent-otm->otmTextMetrics.tmInternalLeading);
            }
            free(otm);
        }
        if(gdi_baseline<=0.0f){TEXTMETRICW tm;if(GetTextMetricsW(w->dc,&tm)){gdi_baseline=(float)tm.tmAscent;if(tm.tmAscent>tm.tmInternalLeading)gdi_cap=(float)(tm.tmAscent-tm.tmInternalLeading);}}
    }
    RestoreDC(w->dc,saved);
    if(FAILED(hr)||!analysis){if(analysis)ScriptStringFree(&analysis);DeleteObject(font);free(s);free(copy);return NULL;}
    text_run *r=w->runs+slot;memset(r,0,sizeof *r);r->utf8=copy;r->utf16=s;r->bytes=bytes;r->length=length;r->px=px;r->font=font;r->analysis=analysis;r->baseline=gdi_baseline;r->cap_height=gdi_cap;r->used=++w->cache_clock;
    r->hash=hash;r->weight=w->font_weight;r->italic=w->font_italic;wcscpy_s(r->family,128,w->font_family);w->cache_units+=units;return r;
}
bool cp_native_text_cache_stats(const cp_ui *u,cp_text_cache_stats *out){
    if(!u||!out||!u->native_window)return false;const cp_window *w=u->text_user;if(!w||w->hwnd!=u->native_window)return false;
    size_t entries=0;for(size_t i=0;i<TEXT_CACHE_SLOTS;i++)if(w->runs[i].utf8)entries++;
    *out=(cp_text_cache_stats){w->cache_hits,w->cache_misses,entries,w->cache_units,w->mask_bytes};if(w->color_text){cp_text_cache_stats s=cp_dw_text_stats(w->color_text);out->hits+=s.hits;out->misses+=s.misses;out->entries+=s.entries;out->units+=s.units;out->glyph_bytes+=s.glyph_bytes;}return true;
}
static bool set_font(void *user,const cp_font_desc *font){
    cp_window *w=user;wchar_t name[128];int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,font->family,-1,name,128);if(!n)return false;
    wcscpy_s(w->font_family,128,name);w->font_weight=font->weight;w->font_italic=font->italic;return true;
}
bool cp_native_font(cp_ui *u,const char *family,int weight,bool italic){return u&&u->native_window&&cp_set_font(u,family,weight,italic);}
void cp_native_text_cache_clear(cp_ui *u){
    if(!u||!u->native_window)return;cp_window *w=u->text_user;if(!w||w->hwnd!=u->native_window)return;for(size_t i=0;i<TEXT_CACHE_SLOTS;i++)run_free(w,w->runs+i);cp_dw_text_clear(w->color_text);
}
static float text_gdi(void *user,cp_canvas *c,cp_rect r,const char *utf8,float size,uint32_t color,bool draw){
    cp_window *w=user;text_run *run=shape(w,c,utf8,size);if(!run)return 0;const SIZE *bounds=ScriptString_pSize(run->analysis);if(!bounds)return 0;
    float advance=bounds->cx/c->scale;if(!draw||!(color>>24))return advance;
    double xd=round((double)r.x*c->scale);
    double yd=(run->cap_height>0.0f&&run->baseline>0.0f)?round(((double)r.y+r.h*0.5)*c->scale+run->cap_height*0.5-run->baseline):round(((double)r.y+r.h*0.5)*c->scale)-bounds->cy/2;
    if(!isfinite(xd)||!isfinite(yd)||fabs(xd)>16777216||fabs(yd)>16777216)return advance;
    int pad=run->px,x=(int)xd-pad,y=(int)yd-pad;
    int width=bounds->cx+pad*2,height=bounds->cy+pad*2;if(width<=0||height<=0)return advance;
    if(run->mask){cp_mask(c,x,y,run->mask_width,run->mask_height,run->mask,run->mask_width,color);return advance;}
    bool keep=(size_t)width<=(1024*1024)/(size_t)height;int crop_x=0,crop_y=0;
    if(!keep){int right=x+width,bottom=y+height;crop_x=c->clip.x0>x?c->clip.x0-x:0;crop_y=c->clip.y0>y?c->clip.y0-y:0;right=right<c->clip.x1?right:c->clip.x1;bottom=bottom<c->clip.y1?bottom:c->clip.y1;width=right-(x+crop_x);height=bottom-(y+crop_y);}
    if(width<=0||height<=0||(size_t)width>SIZE_MAX/4/(size_t)height)return advance;size_t count=(size_t)width*height;
    uint8_t *mask=malloc(count);if(!mask)return advance;
    BITMAPINFO info={0};info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);info.bmiHeader.biWidth=width;info.bmiHeader.biHeight=-height;info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;info.bmiHeader.biCompression=BI_RGB;
    uint32_t *pixels=NULL;HBITMAP bitmap=CreateDIBSection(w->dc,&info,DIB_RGB_COLORS,(void **)&pixels,NULL,0);int saved=bitmap?SaveDC(w->dc):0;
    if(!saved){if(bitmap)DeleteObject(bitmap);free(mask);return advance;}
    memset(pixels,0,count*4);SelectObject(w->dc,bitmap);SelectObject(w->dc,run->font);SelectClipRgn(w->dc,NULL);SetBkMode(w->dc,TRANSPARENT);SetTextColor(w->dc,RGB(255,255,255));
    HRESULT hr=ScriptStringOut(run->analysis,pad-crop_x,pad-crop_y,0,NULL,0,0,FALSE);GdiFlush();
    if(SUCCEEDED(hr))for(size_t i=0;i<count;i++){uint32_t p=pixels[i];mask[i]=(uint8_t)((((p>>16)&255)+(((p>>8)&255)<<1)+(p&255)+2)>>2);}
    RestoreDC(w->dc,saved);DeleteObject(bitmap);if(FAILED(hr)){free(mask);return advance;}
    if(keep){
        while(w->mask_bytes+count>8*1024*1024){text_run *old=NULL;for(size_t i=0;i<TEXT_CACHE_SLOTS;i++)if(w->runs[i].mask&&(!old||w->runs[i].used<old->used))old=w->runs+i;if(!old)break;
            w->mask_bytes-=(size_t)old->mask_width*old->mask_height;free(old->mask);old->mask=NULL;}
        run->mask=mask;run->mask_width=width;run->mask_height=height;w->mask_bytes+=count;
    }
    cp_mask(c,x+crop_x,y+crop_y,width,height,mask,width,color);if(!keep)free(mask);return advance;
}
static float text(void *user,cp_canvas *c,cp_rect r,const char *utf8,float size,uint32_t color,bool draw){cp_window *w=user;float advance=0;if(w->color_text&&cp_dw_text_draw(w->color_text,&w->ui.font,c,r,utf8,size,color,draw,&advance))return advance;advance=text_gdi(user,c,r,utf8,size,color,draw);if(w->color_text)for(size_t i=0;i<TEXT_CACHE_SLOTS;i++)run_free(w,w->runs+i);return advance;}
bool cp_native_color_text(cp_ui *u,bool enabled){if(!u||!u->native_window)return false;cp_window *w=u->text_user;if(w->hwnd!=u->native_window||w->owner!=GetCurrentThreadId())return false;if(enabled&&!w->color_text){w->color_text=cp_dw_text_create();if(!w->color_text)return false;}if(!enabled){if(w->scene)cp_scene_invalidate(w->scene);cp_dw_text_destroy(w->color_text);w->color_text=NULL;}for(size_t i=0;i<TEXT_CACHE_SLOTS;i++)run_free(w,w->runs+i);w->full_present_needed=true;u->text_revision++;u->repaint=true;return true;}
static float geometry(cp_window *w,cp_canvas *c,const char *utf8,float size,int kind,size_t from,size_t to,float x,cp_rect rect,uint32_t color,size_t *byte){
    if(byte)*byte=0;
    size_t bytes=strlen(utf8);if(!bytes)return 0;
    text_run *run=shape(w,c,utf8,size);if(!run)return 0;wchar_t *s=run->utf16;size_t length=run->length;
    SCRIPT_STRING_ANALYSIS analysis=run->analysis;float result=0;
    {
        if(from>bytes)from=bytes;if(to>bytes)to=bytes;
        int a=from?MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,utf8,(int)from,NULL,0):0;
        int b=to?MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,utf8,(int)to,NULL,0):0;
        if(kind==0){
            int position=0;
            if(a==(int)length)ScriptStringCPtoX(analysis,(int)length-1,TRUE,&position);else ScriptStringCPtoX(analysis,a,FALSE,&position);
            result=position/c->scale;
        }else if(kind==1){
            int cp=0,trailing=0;ScriptStringXtoCP(analysis,(int)roundf(x*c->scale),&cp,&trailing);int at=cp+trailing;
            if(at<0)at=0;if(at>(int)length)at=(int)length;
            if(at>0&&at<(int)length&&s[at]>=0xdc00&&s[at]<=0xdfff)at--;
            int n=at?WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,s,at,NULL,0,NULL,NULL):0;if(byte)*byte=n>0?(size_t)n:0;
        }else if(kind==2){
            for(int at=a;at<b;at++){
                int left=0,right=0;ScriptStringCPtoX(analysis,at,FALSE,&left);ScriptStringCPtoX(analysis,at,TRUE,&right);
                if(left>right){int swap=left;left=right;right=swap;}
                cp_fill_rect(c,(cp_rect){rect.x+left/c->scale,rect.y,(right-left)/c->scale,rect.h},color);
            }
        }
    }
    return result;
}
static bool gdi_point(void *user,size_t unit,bool before,float *x,float *other){text_run *r=user;if(unit>r->length)unit=r->length;BOOL trailing=FALSE;if((before&&unit)||unit==r->length){unit--;if(unit&&r->utf16[unit]>=0xdc00&&r->utf16[unit]<=0xdfff)unit--;trailing=TRUE;}int a=0,b=0;HRESULT ha=ScriptStringCPtoX(r->analysis,(int)unit,trailing,&a),hb=ScriptStringCPtoX(r->analysis,(int)unit,!trailing,&b);*x=(float)a;*other=(float)b;return SUCCEEDED(ha)&&SUCCEEDED(hb);}
static float text_caret_side(void *user,cp_canvas *c,const char *s,cp_text_position pos,float size){cp_window *w=user;if(!s||!*s)return 0;if(w->color_text)return cp_dw_text_caret(w->color_text,&w->ui.font,c,s,pos.byte,size,pos.before);text_run *r=shape(w,c,s,size);if(!r)return 0;size_t at=pos.byte>r->bytes?r->bytes:pos.byte;size_t unit=at?(size_t)MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s,(int)at,NULL,0):0;float x=0,other=0;gdi_point(r,unit,pos.before,&x,&other);return x/c->scale;}
static cp_text_position text_hit_side(void *user,cp_canvas *c,const char *s,float x,float size){cp_window *w=user;cp_text_position p={0,true};if(!s||!*s)return p;if(w->color_text){p.byte=cp_dw_text_hit(w->color_text,&w->ui.font,c,s,x,size,&p.before);return p;}text_run *r=shape(w,c,s,size);if(!r)return p;int unit=0,trailing=0;ScriptStringXtoCP(r->analysis,(int)roundf(x*c->scale),&unit,&trailing);int at=unit+trailing;if(at<0)at=0;if(at>(int)r->length)at=(int)r->length;if(at>0&&at<(int)r->length&&r->utf16[at]>=0xdc00&&r->utf16[at]<=0xdfff)at--;int bytes=at?WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,r->utf16,at,NULL,0,NULL,NULL):0;p.byte=bytes>0?(size_t)bytes:0;p.before=trailing!=0;return p;}
static cp_text_position text_move_side(void *user,cp_canvas *c,const char *s,cp_text_position from,int direction,bool word,float size){cp_window *w=user;if(w->color_text)return cp_dw_text_move(w->color_text,&w->ui.font,c,s,from,direction,word,size);text_run *r=shape(w,c,s,size);return r?cp_visual_neighbor(s,from,direction,word,gdi_point,r):(cp_text_position){SIZE_MAX,true};}
static float text_caret(void *user,cp_canvas *c,const char *s,size_t at,float size){return text_caret_side(user,c,s,(cp_text_position){at,true},size);}
static size_t text_hit(void *user,cp_canvas *c,const char *s,float x,float size){return text_hit_side(user,c,s,x,size).byte;}
static void text_selection(void *user,cp_canvas *c,cp_rect r,const char *s,size_t a,size_t b,float size,uint32_t color){cp_window *w=user;if(w->color_text&&cp_dw_text_selection(w->color_text,&w->ui.font,c,r,s,a,b,size,color))return;geometry(user,c,s,size,2,a,b,0,r,color,NULL);}
static size_t text_move(void *user,cp_canvas *c,const char *s,size_t at,int direction,bool word,float size){return text_move_side(user,c,s,(cp_text_position){at,true},direction,word,size).byte;}
static void render_frame(cp_window *);
static void modifiers(cp_window *);
static void drain_input(cp_window *);
static void input_error(cp_window *w){w->error=7;PostQuitMessage(7);}
static bool queue_input(cp_window *w,cp_key_event key,const char *text,size_t bytes){
    if(bytes>SIZE_MAX-sizeof(input_pending)){input_error(w);return false;}input_pending *e=malloc(sizeof *e+bytes);if(!e){input_error(w);return false;}
    e->next=NULL;e->key=key;e->bytes=bytes;if(bytes)memcpy(e->text,text,bytes);e->text[bytes]=0;
    if(w->input_last)w->input_last->next=e;else w->input_first=e;w->input_last=e;return true;
}
static void input_changed(cp_window *w){request_redraw(w);}
static void accept_key(cp_window *w,cp_key_event key){
    if(w->input.key_count==32||w->input.tab)render_frame(w);if(w->error)return;
    w->input.keys[w->input.key_count++]=key;
    w->input.ctrl=(key.mods&CP_MOD_CTRL)!=0;w->input.shift=(key.mods&CP_MOD_SHIFT)!=0;w->input.alt=(key.mods&CP_MOD_ALT)!=0;w->input.cmd=(key.mods&CP_MOD_CMD)!=0;
    bool plain=!(key.mods&(CP_MOD_CTRL|CP_MOD_ALT|CP_MOD_CMD));
    switch(key.key){case CP_KEY_TAB:w->input.tab=true;break;case CP_KEY_ENTER:w->input.enter=true;if(plain)w->input.activate=true;break;case CP_KEY_SPACE:if(plain)w->input.activate=true;break;
    case CP_KEY_BACKSPACE:w->input.backspace=true;break;case CP_KEY_DELETE:w->input.delete_key=true;break;case CP_KEY_LEFT:w->input.left=true;break;case CP_KEY_RIGHT:w->input.right=true;break;
    case CP_KEY_UP:w->input.up=true;break;case CP_KEY_DOWN:w->input.down_key=true;break;case CP_KEY_HOME:w->input.home=true;break;case CP_KEY_END:w->input.end=true;break;case CP_KEY_ESCAPE:w->input.escape=true;break;default:break;}
    if((key.mods&CP_MOD_CTRL)&&!(key.mods&(CP_MOD_ALT|CP_MOD_CMD))){
        bool shift=(key.mods&CP_MOD_SHIFT)!=0;
        if(!shift&&(key.key=='a'||key.key=='A'))w->input.select_all=true;
        if(!shift&&(key.key=='c'||key.key=='C'))w->input.copy=true;
        if(!shift&&(key.key=='x'||key.key=='X'))w->input.cut=true;
        if(!shift&&(key.key=='v'||key.key=='V'))w->input.paste=true;
        if(key.key=='z'||key.key=='Z'){if(shift)w->input.redo=true;else w->input.undo=true;}
        if(!shift&&(key.key=='y'||key.key=='Y'))w->input.redo=true;
    }
    input_changed(w);
}
static bool pending_command(const cp_input *in){for(size_t i=0;i<in->key_count;i++){cp_key_event k=in->keys[i];if((k.key>=CP_KEY_BACKSPACE&&k.key!=CP_KEY_SPACE)||(k.mods&(CP_MOD_CTRL|CP_MOD_CMD)))return true;}return false;}
static void accept_text(cp_window *w,const char *text,size_t bytes){
    /* Text after an editing/focus command belongs to a later UI pass. */
    if(pending_command(&w->input))render_frame(w);
    size_t from=0;while(from<bytes&&!w->error){size_t used=strlen(w->input.text),room=sizeof w->input.text-used-1,n=bytes-from;if(n>room)n=room;
        if(from+n<bytes)while(n&&((unsigned char)text[from+n]&0xc0)==0x80)n--;
        if(!n){render_frame(w);continue;}memcpy(w->input.text+used,text+from,n);w->input.text[used+n]=0;from+=n;input_changed(w);
        if(from<bytes)render_frame(w);
    }
}
static void drain_input(cp_window *w){
    if(w->rendering||w->draining_input)return;w->draining_input=true;
    unsigned budget=256; /* Yield pathological callback-generated input floods. */
    while(w->input_first&&!w->error&&budget--){input_pending *e=w->input_first;w->input_first=e->next;if(!w->input_first)w->input_last=NULL;
        if(e->key.key)accept_key(w,e->key);else accept_text(w,e->text,e->bytes);free(e);
    }w->draining_input=false;modifiers(w);if(w->input_first&&w->hwnd){input_changed(w);PostMessageW(w->hwnd,WM_PAINT,0,0);}
}
static void submit_key(cp_window *w,cp_key_event key){
    if(w->rendering||w->draining_input||w->input_first){if(queue_input(w,key,NULL,0))drain_input(w);return;}
    w->draining_input=true;accept_key(w,key);w->draining_input=false;drain_input(w);
}
static void append_wide(cp_window *w,const wchar_t *s,int count){
    int n=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,s,count,NULL,0,NULL,NULL);if(n<=0)return;char local[256],*text=(size_t)n<sizeof local?local:malloc((size_t)n+1);if(!text){input_error(w);return;}
    if(WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,s,count,text,n,NULL,NULL)!=n){if(text!=local)free(text);return;}text[n]=0;
    if(w->rendering||w->draining_input||w->input_first){if(queue_input(w,(cp_key_event){0},text,(size_t)n))drain_input(w);}
    else{w->draining_input=true;accept_text(w,text,(size_t)n);w->draining_input=false;drain_input(w);}
    if(text!=local)free(text);
}
static void reset_input(cp_window *w){
    cp_input old=w->input;w->input=(cp_input){0};
    w->input.mouse_x=old.mouse_x;w->input.mouse_y=old.mouse_y;w->input.down=old.down;w->input.secondary_down=old.secondary_down;w->input.middle_down=old.middle_down;w->input.clicks=old.clicks;
    w->input.ctrl=old.ctrl;w->input.shift=old.shift;w->input.alt=old.alt;w->input.cmd=old.cmd;
    w->input.touch=w->touch.active;w->input.touch_id=w->touch.id;w->input.touch_start_x=w->touch.start_x;w->input.touch_start_y=w->touch.start_y;
    w->input.composition_active=old.composition_active;memcpy(w->input.composition,old.composition,sizeof old.composition);
}
static HCURSOR cursor(cp_cursor cursor){
    const wchar_t *id=IDC_ARROW;switch(cursor){case CP_CURSOR_POINTER:id=IDC_HAND;break;case CP_CURSOR_TEXT:id=IDC_IBEAM;break;case CP_CURSOR_RESIZE_H:id=IDC_SIZEWE;break;
    case CP_CURSOR_RESIZE_V:id=IDC_SIZENS;break;case CP_CURSOR_MOVE:case CP_CURSOR_GRAB:case CP_CURSOR_GRABBING:id=IDC_SIZEALL;break;case CP_CURSOR_NOT_ALLOWED:id=IDC_NO;break;case CP_CURSOR_CROSSHAIR:id=IDC_CROSS;break;case CP_CURSOR_WAIT:id=IDC_WAIT;break;default:break;}return LoadCursorW(NULL,id);
}
static void frame_clock_release(frame_clock *c){
    if(!c||InterlockedDecrement(&c->refs)!=0)return;
    DeleteCriticalSection(&c->lock);
    if(c->dwm)FreeLibrary(c->dwm);
    free(c);
}
static DWORD WINAPI frame_clock_thread(LPVOID param){
    frame_clock *c=param;
    LARGE_INTEGER freq,last,now;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&last);
    for(;;){
        EnterCriticalSection(&c->lock);
        bool woke=false;
        while(!c->running&&!c->closed){woke=true;SleepConditionVariableCS(&c->changed,&c->lock,INFINITE);}
        bool closed=c->closed;
        LeaveCriticalSection(&c->lock);
        if(closed)break;
        if(woke)QueryPerformanceCounter(&last);
        if(c->flush()<0){
            InterlockedExchange(&c->failed,1);
            if(InterlockedCompareExchange(&c->wake_pending,1,0)==0)PostMessageW(c->hwnd,c->wake_message,(WPARAM)c->generation,0);
            break;
        }
        QueryPerformanceCounter(&now);
        double elapsed_ms=(double)(now.QuadPart-last.QuadPart)*1000.0/(double)freq.QuadPart;
        if(elapsed_ms<2.0)Sleep(2);
        QueryPerformanceCounter(&last);
        EnterCriticalSection(&c->lock);
        bool running=c->running;closed=c->closed;
        LeaveCriticalSection(&c->lock);
        if(closed)break;
        if(running&&InterlockedCompareExchange(&c->wake_pending,1,0)==0){
            if(!PostMessageW(c->hwnd,c->wake_message,(WPARAM)c->generation,0)){InterlockedExchange(&c->wake_pending,0);break;}
        }
    }
    frame_clock_release(c);
    return 0;
}
static void frame_clock_ensure(cp_window *w){
    if(w->clock_tried||!w->hwnd||!w->wake_message)return;
    w->clock_tried=true;
    HMODULE dwm=LoadLibraryExW(L"dwmapi.dll",NULL,LOAD_LIBRARY_SEARCH_SYSTEM32);
    if(!dwm)return;
    dwm_flush_fn flush=NULL;FARPROC p=GetProcAddress(dwm,"DwmFlush");memcpy(&flush,&p,sizeof p);
    if(!flush){FreeLibrary(dwm);return;}
    frame_clock *c=calloc(1,sizeof *c);
    if(!c){FreeLibrary(dwm);return;}
    InitializeCriticalSection(&c->lock);
    InitializeConditionVariable(&c->changed);
    c->hwnd=w->hwnd;c->wake_message=w->wake_message;c->generation=w->generation;
    c->dwm=dwm;c->flush=flush;c->refs=2;
    c->thread=CreateThread(NULL,0,frame_clock_thread,c,0,NULL);
    if(!c->thread){DeleteCriticalSection(&c->lock);FreeLibrary(dwm);free(c);return;}
    w->clock=c;
}
static bool frame_clock_set_running(cp_window *w,bool running){
    if(running&&!w->clock_tried)frame_clock_ensure(w);
    frame_clock *c=w->clock;
    if(!c||InterlockedCompareExchange(&c->failed,0,0)!=0)return false;
    EnterCriticalSection(&c->lock);
    bool wake=running&&!c->running;
    c->running=running;
    LeaveCriticalSection(&c->lock);
    if(wake)WakeConditionVariable(&c->changed);
    return true;
}
typedef struct {cp_window *window;float time,dt;} alpha_frame;
static void paint_alpha(cp_canvas *canvas,void *user){alpha_frame *a=user;cp_window *w=a->window;cp_ui_begin(&w->ui,canvas,&w->input,a->time,a->dt);w->desc.frame(&w->ui,w->desc.user);cp_ui_end(&w->ui);}
static bool present_alpha(cp_window *w){if(!w->hwnd)return true;RECT rect;if(!GetWindowRect(w->hwnd,&rect))return false;POINT target={rect.left,rect.top},origin={0};SIZE size={w->canvas.width,w->canvas.height};BLENDFUNCTION blend={AC_SRC_OVER,0,255,AC_SRC_ALPHA};return UpdateLayeredWindow(w->hwnd,NULL,&target,&size,w->dc,&origin,0,&blend,ULW_ALPHA)!=FALSE;}
static void render_frame(cp_window *w){
    /* A synchronous native dialog runs a nested Windows message loop. It must
     * never re-enter the application's UI callback while that callback is live. */
    if(w->rendering)return;w->rendering=true;
    LARGE_INTEGER now;QueryPerformanceCounter(&now);
    float t=(float)((double)(now.QuadPart-w->start.QuadPart)/w->frequency.QuadPart);
    float dt=(float)((double)(now.QuadPart-w->last.QuadPart)/w->frequency.QuadPart);w->last=now;
    float max_dt=(w->was_animating||w->desc.animated)?0.05f:(1.0f/60.0f);
    if(dt>max_dt)dt=max_dt;
    uint64_t generation=cp_font_memory_generation();if(w->font_generation!=generation){w->font_generation=generation;cp_native_text_cache_clear(&w->ui);w->ui.text_revision++;}
    float touch_wake=cp_touch_poll(&w->touch,&w->input,t);
    if(w->touchpad){
        cp_touchpad_motion tm={0};
        if(cp_touchpad_poll(w->touchpad,&tm)){
            float s=w->canvas.scale?w->canvas.scale:1.0f;
            float px=-tm.pan_x/s,py=-tm.pan_y/s;
            if(w->input.shift&&px==0.0f){px=py;py=0.0f;}
            w->input.scroll_px_x+=px;
            w->input.scroll_px_y+=py;
            if((px!=0.0f||py!=0.0f)&&w->input.wheel_time<=0.0f)w->input.wheel_time=t;
            if(tm.zoom>0.0f&&tm.zoom!=1.0f)w->input.pinch+=logf(tm.zoom)*5.0f;
        }
    }
    cp_uia_input(w->ui.native_access,&w->input);
    cp_drop_begin(w->drops,&w->input);
    if(w->options.transparent){
        alpha_frame a={w,t,dt};bool ok=cp_layer_render(&w->alpha,w->canvas.width,w->canvas.height,w->canvas.scale,paint_alpha,&a);
        w->ui.canvas=&w->canvas;
        if(ok){for(int y=0;y<w->canvas.height;y++)memcpy(w->canvas.pixels+(size_t)y*w->canvas.stride,w->alpha.pixels+(size_t)y*w->alpha.width,(size_t)w->canvas.width*4);ok=present_alpha(w);}
        if(!ok){w->error=6;PostQuitMessage(6);}
    }else{
        if(w->scene&&!cp_scene_begin(w->scene,&w->canvas)){w->error=5;w->rendering=false;PostQuitMessage(5);return;}
        cp_ui_begin(&w->ui,&w->canvas,&w->input,t,dt);
        w->desc.frame(&w->ui,w->desc.user);cp_ui_end(&w->ui);
        if(w->scene&&!cp_scene_end(w->scene,&w->scene_stats)){w->error=5;PostQuitMessage(5);}
    }
    if(touch_wake<w->ui.wake_after)w->ui.wake_after=touch_wake;
    cp_uia_frame(w->ui.native_access);
    POINT pointer;if(w->hwnd&&GetCursorPos(&pointer)&&WindowFromPoint(pointer)==w->hwnd)SetCursor(cursor(w->ui.cursor));
    if(w->ui.ime_active){
        HIMC imc=ImmGetContext(w->hwnd);if(imc){
            cp_rect caret=w->ui.ime_rect;float scale=w->canvas.scale;
            COMPOSITIONFORM form={0};form.dwStyle=CFS_POINT;form.ptCurrentPos.x=(LONG)roundf(caret.x*scale);form.ptCurrentPos.y=(LONG)roundf(caret.y*scale);ImmSetCompositionWindow(imc,&form);
            CANDIDATEFORM candidate={0};candidate.dwStyle=CFS_CANDIDATEPOS;candidate.ptCurrentPos.x=form.ptCurrentPos.x;candidate.ptCurrentPos.y=form.ptCurrentPos.y+(LONG)roundf(caret.h*scale);ImmSetCandidateWindow(imc,&candidate);ImmReleaseContext(w->hwnd,imc);
        }
    }
    bool gesturing=w->touchpad&&cp_touchpad_running(w->touchpad);
    w->was_animating=w->ui.repaint||gesturing;
    if(w->hwnd){
        if(w->ui.repaint||gesturing||w->desc.animated){
            if(frame_clock_set_running(w,true)){
                if(w->timer_kind!=0){KillTimer(w->hwnd,1);w->timer_kind=0;}
            }else if(w->timer_kind!=1){
                SetTimer(w->hwnd,1,10,NULL);w->timer_kind=1;
            }
        }else{
            frame_clock_set_running(w,false);
            float delay=w->ui.wake_after;
            if(isfinite(delay)){double ms=ceil((double)delay*1000);if(ms<1)ms=1;if(ms>2147483647)ms=2147483647;SetTimer(w->hwnd,1,(UINT)ms,NULL);w->timer_kind=2;}
            else if(w->timer_kind!=0){KillTimer(w->hwnd,1);w->timer_kind=0;}
        }
    }
    reset_input(w);w->dirty=false;w->rendering=false;
    bool held=w->input_first!=NULL;drain_input(w);if(cp_drop_pending(w->drops)){input_changed(w);held=true;}if(held&&w->dirty&&w->hwnd)PostMessageW(w->hwnd,WM_PAINT,0,0);
}
static void modifiers(cp_window *w){
    w->input.ctrl=(GetKeyState(VK_CONTROL)&0x8000)!=0;w->input.shift=(GetKeyState(VK_SHIFT)&0x8000)!=0;w->input.alt=(GetKeyState(VK_MENU)&0x8000)!=0;
    w->input.cmd=(GetKeyState(VK_LWIN)&0x8000)!=0||(GetKeyState(VK_RWIN)&0x8000)!=0;
}
static void key_event(cp_window *w,WPARAM key,LPARAM message){
    uint32_t code=0;switch(key){case VK_BACK:code=CP_KEY_BACKSPACE;break;case VK_DELETE:code=CP_KEY_DELETE;break;case VK_LEFT:code=CP_KEY_LEFT;break;case VK_RIGHT:code=CP_KEY_RIGHT;break;
    case VK_UP:code=CP_KEY_UP;break;case VK_DOWN:code=CP_KEY_DOWN;break;case VK_HOME:code=CP_KEY_HOME;break;case VK_END:code=CP_KEY_END;break;case VK_RETURN:code=CP_KEY_ENTER;break;
    case VK_TAB:code=CP_KEY_TAB;break;case VK_SPACE:code=CP_KEY_SPACE;break;case VK_ESCAPE:code=CP_KEY_ESCAPE;break;case VK_PRIOR:code=CP_KEY_PAGEUP;break;case VK_NEXT:code=CP_KEY_PAGEDOWN;break;default:break;}
    if(key>=VK_F1&&key<=VK_F12)code=CP_KEY_F1+(uint32_t)(key-VK_F1);
    uint32_t mods=(GetKeyState(VK_CONTROL)&0x8000?CP_MOD_CTRL:0)|(GetKeyState(VK_SHIFT)&0x8000?CP_MOD_SHIFT:0)|(GetKeyState(VK_MENU)&0x8000?CP_MOD_ALT:0)|(GetKeyState(VK_LWIN)&0x8000||GetKeyState(VK_RWIN)&0x8000?CP_MOD_CMD:0);
    if(!code){
        if((mods&CP_MOD_CTRL)&&!(mods&CP_MOD_ALT)&&key>='A'&&key<='Z')code=(uint32_t)('a'+(key-'A'));
        else{BYTE state[256];wchar_t chars[4];if(GetKeyboardState(state)){state[VK_CONTROL]=state[VK_LCONTROL]=state[VK_RCONTROL]=state[VK_MENU]=state[VK_LMENU]=state[VK_RMENU]=0;
            int n=ToUnicodeEx((UINT)key,(UINT)((message>>16)&255),state,chars,4,4,GetKeyboardLayout(0));if(n==1&&chars[0]>32)code=chars[0];else if(n==2&&chars[0]>=0xd800&&chars[0]<=0xdbff&&chars[1]>=0xdc00&&chars[1]<=0xdfff)code=0x10000+((chars[0]-0xd800)<<10)+(chars[1]-0xdc00);}}
    }
    if(!code)return;
    submit_key(w,(cp_key_event){code,mods,(message&((LPARAM)1<<30))!=0});
}
static void primary_press(cp_window *w,LPARAM coordinates){
    POINT point={GET_X_LPARAM(coordinates),GET_Y_LPARAM(coordinates)};DWORD now=(DWORD)GetMessageTime();UINT dpi=GetDpiForWindow(w->hwnd);
    bool sequence=w->have_click&&(DWORD)(now-w->last_click)<=GetDoubleClickTime()&&abs(point.x-w->click_point.x)<=GetSystemMetricsForDpi(SM_CXDOUBLECLK,dpi)/2&&abs(point.y-w->click_point.y)<=GetSystemMetricsForDpi(SM_CYDOUBLECLK,dpi)/2;
    w->click_count=sequence&&w->click_count<UINT_MAX?w->click_count+1:1;w->last_click=now;w->click_point=point;w->have_click=true;w->input.clicks=w->click_count;
}
static double touch_time(cp_window *w){LARGE_INTEGER now;QueryPerformanceCounter(&now);return (double)(now.QuadPart-w->start.QuadPart)/w->frequency.QuadPart;}
static bool promoted_touch_mouse(void){ULONG_PTR extra=(ULONG_PTR)GetMessageExtraInfo();return (extra&0xffffff00u)==0xff515700u&&(extra&0x80u)!=0;}
static bool touch_grabbed(cp_window *w,float x,float y){size_t count=cp_access_count(&w->ui);for(size_t i=count;i>0;i--){cp_access_node n;if(!cp_access_get(&w->ui,i-1,&n)||(n.flags&CP_ACCESS_DISABLED)||x<n.rect.x||x>=n.rect.x+n.rect.w||y<n.rect.y||y>=n.rect.y+n.rect.h)continue;
    if(w->ui.modal_id){uint64_t parent=n.id;bool modal=false;for(unsigned depth=0;parent&&depth<64;depth++){if(parent==w->ui.modal_id){modal=true;break;}cp_access_node ancestor;if(!cp_access_find(&w->ui,parent,&ancestor))break;parent=ancestor.parent;}if(!modal)continue;}
    if(n.role==CP_ACCESS_SLIDER||(n.flags&CP_ACCESS_DRAGGABLE))return true;
    /* A frontmost interactive item owns this position; do not grab a slider
     * obscured by a later button/input. Containers/text labels have no drag. */
    if(n.role==CP_ACCESS_BUTTON||n.role==CP_ACCESS_EDIT||n.role==CP_ACCESS_SPINBUTTON||n.role==CP_ACCESS_SWITCH||n.role==CP_ACCESS_MENUITEM_CHECKBOX||n.role==CP_ACCESS_CHECKBOX||n.role==CP_ACCESS_RADIO||n.role==CP_ACCESS_MENUITEM||n.role==CP_ACCESS_TAB)return false;
}return false;}
static bool pointer_touch(cp_window *w,UINT message,WPARAM wp){UINT32 id=GET_POINTERID_WPARAM(wp);POINTER_INFO info;if(!GetPointerInfo(id,&info)||info.pointerType!=PT_TOUCH)return false;w->pointer_touch_supported=true;POINT at=info.ptPixelLocation;if(!ScreenToClient(w->hwnd,&at))return true;float scale=w->canvas.scale?w->canvas.scale:1,x=at.x/scale,y=at.y/scale;double now=touch_time(w);
    if(info.pointerFlags&POINTER_FLAG_CANCELED){cp_touch_end(&w->touch,&w->input,id,x,y,true,now);return true;}
    if(message==WM_POINTERDOWN){if(!w->touch.active){bool grabbed=touch_grabbed(w,x,y),caught=cp_scroll_touch_catch(&w->ui);if(cp_touch_start(&w->touch,&w->input,id,x,y,now,grabbed,caught)&&grabbed)SetFocus(w->hwnd);}}
    else if(message==WM_POINTERUP||(info.pointerFlags&POINTER_FLAG_CANCELED)){bool ended=cp_touch_end(&w->touch,&w->input,id,x,y,(info.pointerFlags&POINTER_FLAG_CANCELED)!=0,now);if(ended&&w->input.pressed&&!w->input.cancel){primary_press(w,MAKELPARAM(at.x,at.y));SetFocus(w->hwnd);}}
    else cp_touch_move(&w->touch,&w->input,id,x,y);
    return true;
}
static LRESULT CALLBACK procedure(HWND hwnd,UINT msg,WPARAM wp,LPARAM lp){
    cp_window *w=(cp_window *)GetWindowLongPtrW(hwnd,GWLP_USERDATA);
    if(msg==WM_NCCREATE){w=((CREATESTRUCTW *)lp)->lpCreateParams;w->hwnd=hwnd;SetWindowLongPtrW(hwnd,GWLP_USERDATA,(LONG_PTR)w);}
    if(!w)return DefWindowProcW(hwnd,msg,wp,lp);
    if(w->wake_message&&msg==w->wake_message){if((uint64_t)wp!=w->generation)return 0;if(w->clock)InterlockedExchange(&w->clock->wake_pending,0);request_redraw(w);return 0;}
    if(w->taskbar_created&&msg==w->taskbar_created){cp_taskbar_overlay(hwnd,app_badge,badge_fill,badge_ink);return 0;}
    if(w->pointer_touch_supported&&msg>=WM_MOUSEFIRST&&msg<=WM_MOUSELAST&&promoted_touch_mouse())return 0;
    switch(msg){
    case WM_POINTERDOWN:case WM_POINTERUPDATE:case WM_POINTERUP:if(pointer_touch(w,msg,wp))break;return DefWindowProcW(hwnd,msg,wp,lp);
    case WM_POINTERCAPTURECHANGED:if(w->touch.active&&w->touch.id==GET_POINTERID_WPARAM(wp))cp_touch_cancel(&w->touch,&w->input,touch_time(w));break;
    case WM_SETTINGCHANGE:case WM_THEMECHANGED:refresh_appearance(w);break;
    case WM_GETMINMAXINFO:{
        if(w->fullscreen)return DefWindowProcW(hwnd,msg,wp,lp);
        MINMAXINFO *limits=(MINMAXINFO *)lp;UINT dpi=GetDpiForWindow(hwnd);if(!dpi)dpi=96;
        RECT small={0,0,MulDiv(w->options.min_width,(int)dpi,96),MulDiv(w->options.min_height,(int)dpi,96)};
        RECT big={0,0,MulDiv(w->options.max_width,(int)dpi,96),MulDiv(w->options.max_height,(int)dpi,96)};
        DWORD style=(DWORD)GetWindowLongPtrW(hwnd,GWL_STYLE),ex=(DWORD)GetWindowLongPtrW(hwnd,GWL_EXSTYLE);
        AdjustWindowRectExForDpi(&small,style,FALSE,ex,dpi);AdjustWindowRectExForDpi(&big,style,FALSE,ex,dpi);
        limits->ptMinTrackSize=(POINT){small.right-small.left,small.bottom-small.top};limits->ptMaxTrackSize=(POINT){big.right-big.left,big.bottom-big.top};return 0;
    }
    case WM_GETOBJECT:if(cp_uia_root_request((intptr_t)lp)&&w->ui.native_access)return (LRESULT)cp_uia_getobject(w->ui.native_access,(uintptr_t)wp,(intptr_t)lp);return DefWindowProcW(hwnd,msg,wp,lp);
    case WM_APP+0x31:break;
    case WM_SIZE:
        if(w->dc&&!resize(w,LOWORD(lp),HIWORD(lp))){w->error=3;DestroyWindow(hwnd);}return 0;
    case WM_NCHITTEST:{
        if(!w->options.decorated&&!w->fullscreen){
            POINT pt={GET_X_LPARAM(lp),GET_Y_LPARAM(lp)};RECT wr;
            if(GetWindowRect(hwnd,&wr)){
                if(w->has_max_rect){
                    POINT cp=pt;
                    if(ScreenToClient(hwnd,&cp)){
                        float s=w->canvas.scale?w->canvas.scale:1.0f;
                        float lx=cp.x/s,ly=cp.y/s;
                        if(lx>=w->max_rect.x&&ly>=w->max_rect.y&&lx<w->max_rect.x+w->max_rect.w&&ly<w->max_rect.y+w->max_rect.h)return HTMAXBUTTON;
                    }
                }
                if(w->options.resizable&&!IsZoomed(hwnd)){
                    UINT dpi=GetDpiForWindow(hwnd);if(!dpi)dpi=96;int b=MulDiv(6,(int)dpi,96);
                    bool left=pt.x>=wr.left&&pt.x<wr.left+b,right=pt.x<=wr.right&&pt.x>=wr.right-b;
                    bool top=pt.y>=wr.top&&pt.y<wr.top+b,bottom=pt.y<=wr.bottom&&pt.y>=wr.bottom-b;
                    if(top&&left)return HTTOPLEFT;if(top&&right)return HTTOPRIGHT;
                    if(bottom&&left)return HTBOTTOMLEFT;if(bottom&&right)return HTBOTTOMRIGHT;
                    if(left)return HTLEFT;if(right)return HTRIGHT;if(top)return HTTOP;if(bottom)return HTBOTTOM;
                }
            }
            return HTCLIENT;
        }
        return DefWindowProcW(hwnd,msg,wp,lp);
    }
    case WM_DPICHANGED:{if(app_badge)cp_taskbar_overlay(hwnd,app_badge,badge_fill,badge_ink);RECT *r=(RECT *)lp;SetWindowPos(hwnd,NULL,r->left,r->top,r->right-r->left,r->bottom-r->top,SWP_NOZORDER|SWP_NOACTIVATE);RECT cr;if(w->dc&&GetClientRect(hwnd,&cr))resize(w,cr.right,cr.bottom);return 0;}
    case WM_MOUSEMOVE:
        if(!w->tracking_mouse){TRACKMOUSEEVENT event={sizeof event,TME_LEAVE,hwnd,0};w->tracking_mouse=TrackMouseEvent(&event)!=FALSE;}
        w->input.mouse_x=GET_X_LPARAM(lp)/(w->canvas.scale?w->canvas.scale:1);
        w->input.mouse_y=GET_Y_LPARAM(lp)/(w->canvas.scale?w->canvas.scale:1);
        if(clock_active(w)&&!w->input.down&&!w->input.secondary_down){w->dirty=true;return 0;}
        break;
    case WM_MOUSELEAVE:w->tracking_mouse=false;if(!w->touch.active)w->input.mouse_x=w->input.mouse_y=-1e9f;break;
    case WM_LBUTTONDOWN:{
        if(w->touch.active){cp_touch_cancel(&w->touch,&w->input,touch_time(w));w->ui.active=0;w->input.released=w->input.cancel=false;}w->touch.tapped_until=0;w->input.touch=w->input.touch_visual_pressed=false;
        primary_press(w,lp);
        float s=w->canvas.scale?w->canvas.scale:1.0f;
        w->input.mouse_x=GET_X_LPARAM(lp)/s;w->input.mouse_y=GET_Y_LPARAM(lp)/s;
        w->input.down=true;w->input.pressed=true;SetCapture(hwnd);SetFocus(hwnd);break;}
    case WM_LBUTTONUP:{
        float s=w->canvas.scale?w->canvas.scale:1.0f;
        w->input.mouse_x=GET_X_LPARAM(lp)/s;w->input.mouse_y=GET_Y_LPARAM(lp)/s;
        w->input.down=false;w->input.released=true;if(!w->input.secondary_down&&!w->input.middle_down)ReleaseCapture();break;}
    case WM_MBUTTONDOWN:{
        if(w->touch.active){cp_touch_cancel(&w->touch,&w->input,touch_time(w));w->ui.active=0;w->input.released=w->input.cancel=false;}w->touch.tapped_until=0;w->input.touch=w->input.touch_visual_pressed=false;
        w->have_click=false;
        float s=w->canvas.scale?w->canvas.scale:1.0f;
        w->input.mouse_x=GET_X_LPARAM(lp)/s;w->input.mouse_y=GET_Y_LPARAM(lp)/s;w->input.middle_down=w->input.middle_pressed=true;SetCapture(hwnd);SetFocus(hwnd);break;}
    case WM_MBUTTONUP:{
        float s=w->canvas.scale?w->canvas.scale:1.0f;
        w->input.mouse_x=GET_X_LPARAM(lp)/s;w->input.mouse_y=GET_Y_LPARAM(lp)/s;w->input.middle_down=false;w->input.middle_released=true;if(!w->input.down&&!w->input.secondary_down)ReleaseCapture();break;}
    case WM_RBUTTONDOWN:{
        if(w->touch.active){cp_touch_cancel(&w->touch,&w->input,touch_time(w));w->ui.active=0;w->input.released=w->input.cancel=false;}w->touch.tapped_until=0;w->input.touch=w->input.touch_visual_pressed=false;
        w->have_click=false;
        float s=w->canvas.scale?w->canvas.scale:1.0f;
        w->input.mouse_x=GET_X_LPARAM(lp)/s;w->input.mouse_y=GET_Y_LPARAM(lp)/s;w->input.secondary_down=w->input.secondary_pressed=true;SetCapture(hwnd);SetFocus(hwnd);break;}
    case WM_RBUTTONUP:{
        float s=w->canvas.scale?w->canvas.scale:1.0f;
        w->input.mouse_x=GET_X_LPARAM(lp)/s;w->input.mouse_y=GET_Y_LPARAM(lp)/s;w->input.secondary_down=false;w->input.secondary_released=true;if(!w->input.down&&!w->input.middle_down)ReleaseCapture();break;}
    case WM_MOUSEHWHEEL:
        w->input.wheel_x+=(float)GET_WHEEL_DELTA_WPARAM(wp)/WHEEL_DELTA;
        if(w->input.wheel_time<=0.0f)w->input.wheel_time=elapsed_time(w);
        if(clock_active(w)){w->dirty=true;return 0;}
        break;
    case WM_CAPTURECHANGED:if(w->input.secondary_down){w->input.secondary_down=false;w->input.secondary_released=true;w->input.cancel=true;}if(w->input.middle_down){w->input.middle_down=false;w->input.middle_released=true;w->input.cancel=true;}if(w->input.down){w->input.down=false;w->input.released=true;w->input.cancel=true;}break;
    case WM_CANCELMODE:cp_touch_cancel(&w->touch,&w->input,touch_time(w));if(w->input.secondary_down){w->input.secondary_down=false;w->input.secondary_released=true;}if(w->input.middle_down){w->input.middle_down=false;w->input.middle_released=true;}w->input.cancel=true;if(w->input.down){w->input.down=false;w->input.released=true;}ReleaseCapture();break;
    case WM_MOUSEWHEEL:{float d=(float)GET_WHEEL_DELTA_WPARAM(wp)/WHEEL_DELTA;if((GET_KEYSTATE_WPARAM(wp)&MK_CONTROL)||(GetKeyState(VK_CONTROL)&0x8000))w->input.pinch+=d;else{w->input.wheel+=d;if(w->input.wheel_time<=0.0f)w->input.wheel_time=elapsed_time(w);}if(clock_active(w)){w->dirty=true;return 0;}break;}
    case DM_POINTERHITTEST:{
        if(w->touchpad){
            UINT32 pid=GET_POINTERID_WPARAM(wp);
            POINTER_INPUT_TYPE kind=0;
            if(GetPointerType(pid,&kind)&&kind==PT_TOUCHPAD&&cp_touchpad_contact(w->touchpad,pid))request_redraw(w);
        }
        return DefWindowProcW(hwnd,msg,wp,lp);
    }
    case WM_SYSKEYDOWN:if(wp==VK_F4||wp==VK_SPACE||wp==VK_TAB||wp==VK_ESCAPE)return DefWindowProcW(hwnd,msg,wp,lp);
    case WM_KEYDOWN:
        key_event(w,wp,lp);
        break;
    case WM_CHAR:{
        wchar_t ch=(wchar_t)wp;
        if(ch>=0xd800&&ch<=0xdbff)w->high_surrogate=ch;
        else if(ch>=0xdc00&&ch<=0xdfff&&w->high_surrogate){wchar_t pair[2]={w->high_surrogate,ch};append_wide(w,pair,2);w->high_surrogate=0;}
        else{w->high_surrogate=0;if(ch>=32&&ch!=127)append_wide(w,&ch,1);}break;
    }
    case WM_IME_COMPOSITION:
        if(lp&GCS_COMPSTR){
            HIMC imc=ImmGetContext(hwnd);if(imc){
                LONG bytes=ImmGetCompositionStringW(imc,GCS_COMPSTR,NULL,0);w->input.composition[0]=0;w->input.composition_active=true;
                if(bytes>0&&bytes<65536){wchar_t *s=malloc((size_t)bytes);if(s){ImmGetCompositionStringW(imc,GCS_COMPSTR,s,(DWORD)bytes);int n=WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,s,bytes/2,NULL,0,NULL,NULL);if(n>0&&n<(int)sizeof w->input.composition){WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,s,bytes/2,w->input.composition,n,NULL,NULL);w->input.composition[n]=0;}free(s);}}
                ImmReleaseContext(hwnd,imc);
            }
        }
        if(lp&GCS_RESULTSTR){
            HIMC imc=ImmGetContext(hwnd);if(imc){
                LONG bytes=ImmGetCompositionStringW(imc,GCS_RESULTSTR,NULL,0);
                if(bytes>0&&bytes<65536){wchar_t *s=malloc((size_t)bytes);if(s){ImmGetCompositionStringW(imc,GCS_RESULTSTR,s,(DWORD)bytes);append_wide(w,s,bytes/2);free(s);}}
                ImmReleaseContext(hwnd,imc);
            }
            w->input.composition_active=false;w->input.composition[0]=0;request_redraw(w);return 0;
        }
        return DefWindowProcW(hwnd,msg,wp,lp);
    case WM_DROPFILES:{bool ok=cp_drop_push(&w->drops,(HDROP)wp);DragFinish((HDROP)wp);if(!ok)input_error(w);break;}
    case WM_IME_ENDCOMPOSITION:w->input.composition_active=false;w->input.composition[0]=0;break;
    case WM_KEYUP:case WM_SYSKEYUP:modifiers(w);break;
    case WM_SETFOCUS:modifiers(w);cp_window_request_attention(w,CP_ATTENTION_NONE);break;
    case WM_KILLFOCUS:cp_touch_cancel(&w->touch,&w->input,touch_time(w));if(w->input.secondary_down){w->input.secondary_down=false;w->input.secondary_released=true;}if(w->input.middle_down){w->input.middle_down=false;w->input.middle_released=true;}w->input.down=false;w->input.released=true;w->input.cancel=true;w->input.ctrl=w->input.shift=w->input.alt=w->input.cmd=false;w->high_surrogate=0;break;
    case WM_SETCURSOR:if(LOWORD(lp)==HTCLIENT){SetCursor(cursor(w->ui.cursor));return TRUE;}return DefWindowProcW(hwnd,msg,wp,lp);
    case WM_TIMER:break;
    case WM_ERASEBKGND:return 1;
    case WM_SHOWWINDOW:if(wp)w->full_present_needed=true;return DefWindowProcW(hwnd,msg,wp,lp);
    case WM_PAINT:{
        PAINTSTRUCT ps;BeginPaint(hwnd,&ps);EndPaint(hwnd,&ps);
        if(w->canvas.pixels){
            bool did_render=false;
            if((w->dirty||(w->touchpad&&cp_touchpad_running(w->touchpad)))&&!w->rendering){
                render_frame(w);
                did_render=true;
            }
            if(!w->options.transparent){
                int cw=w->canvas.width,ch=w->canvas.height;
                cp_irect os_r={ps.rcPaint.left,ps.rcPaint.top,ps.rcPaint.right,ps.rcPaint.bottom};
                cp_irect dmg=did_render&&w->scene?w->scene_stats.damage:(cp_irect){0};
                bool need_full=w->full_present_needed||!w->scene||(did_render&&w->scene_stats.fallback);
                w->full_present_needed=false;
                cp_irect pr=need_full?(cp_irect){0,0,cw,ch}:(cp_irect){0};
                if(!need_full){
                    if(dmg.x1>dmg.x0&&dmg.y1>dmg.y0)pr=dmg;
                    if(os_r.x1>os_r.x0&&os_r.y1>os_r.y0){
                        if(pr.x1<=pr.x0||pr.y1<=pr.y0)pr=os_r;
                        else pr=(cp_irect){os_r.x0<pr.x0?os_r.x0:pr.x0,os_r.y0<pr.y0?os_r.y0:pr.y0,os_r.x1>pr.x1?os_r.x1:pr.x1,os_r.y1>pr.y1?os_r.y1:pr.y1};
                    }
                    if(pr.x0<0)pr.x0=0;if(pr.y0<0)pr.y0=0;if(pr.x1>cw)pr.x1=cw;if(pr.y1>ch)pr.y1=ch;
                }
                if(pr.x1>pr.x0&&pr.y1>pr.y0){
                    HDC dc=GetDC(hwnd);
                    if(dc){BitBlt(dc,pr.x0,pr.y0,pr.x1-pr.x0,pr.y1-pr.y0,w->dc,pr.x0,pr.y0,SRCCOPY);ReleaseDC(hwnd,dc);}
                }
            }
        }
        return 0;
    }
    case WM_CLOSE:DestroyWindow(hwnd);return 0;
    case WM_DESTROY:w->running=false;return 0;
    case WM_NCDESTROY:cp_uia_detach(w->ui.native_access);w->ui.native_access=NULL;w->ui.native_window=NULL;w->hwnd=NULL;SetWindowLongPtrW(hwnd,GWLP_USERDATA,0);return DefWindowProcW(hwnd,msg,wp,lp);
    default:return DefWindowProcW(hwnd,msg,wp,lp);
    }
    request_redraw(w);return 0;
}
static volatile LONG64 next_generation;
#ifdef _MSC_VER
static __declspec(thread) int quit_code;
#else
static _Thread_local int quit_code;
#endif
bool cp_window_alive(const cp_window *w){return w&&w->running&&w->hwnd;}
cp_window *cp_window_from_ui(cp_ui *u){return u&&u->native_window&&u->text_backend==text?(cp_window *)u->text_user:NULL;}
void cp_window_close(cp_window *w){if(w&&w->hwnd&&w->owner==GetCurrentThreadId())DestroyWindow(w->hwnd);}
void cp_window_show(cp_window *w,bool visible){if(w&&w->hwnd&&w->owner==GetCurrentThreadId())ShowWindow(w->hwnd,visible?SW_SHOW:SW_HIDE);}
void cp_window_minimize(cp_window *w){if(w&&w->hwnd&&w->owner==GetCurrentThreadId())ShowWindow(w->hwnd,SW_MINIMIZE);}
void cp_window_maximize(cp_window *w,bool maximized){if(w&&w->hwnd&&w->owner==GetCurrentThreadId())ShowWindow(w->hwnd,maximized?SW_MAXIMIZE:SW_RESTORE);}
bool cp_window_set_title(cp_window *w,const char *utf8){
    if(!w||!w->hwnd||w->owner!=GetCurrentThreadId()||!utf8)return false;wchar_t *title=wide(utf8);if(!title)return false;bool ok=SetWindowTextW(w->hwnd,title)!=FALSE;free(title);return ok;
}
bool cp_window_set_appearance(cp_window *w,cp_appearance appearance,cp_theme light,cp_theme dark,float scale){
    if(!w||!w->hwnd||w->owner!=GetCurrentThreadId()||appearance<CP_APPEARANCE_SYSTEM||appearance>CP_APPEARANCE_DARK||!isfinite(scale)||scale<0)return false;
    w->appearance_set=true;w->appearance=appearance;w->light_theme=light;w->dark_theme=dark;w->text_scale=scale;watch_settings();refresh_appearance(w);return true;
}
bool cp_window_set_icon(cp_window *w,const uint8_t *rgba,int width,int height,int stride){
    if(!w||!w->hwnd||w->owner!=GetCurrentThreadId())return false;HICON next=NULL;
    if(rgba){if(width<1||height<1||width>256||height>256||stride<width*4)return false;
        BITMAPINFO info={0};info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);info.bmiHeader.biWidth=width;info.bmiHeader.biHeight=-height;info.bmiHeader.biPlanes=1;info.bmiHeader.biBitCount=32;info.bmiHeader.biCompression=BI_RGB;
        uint32_t *pixels=NULL;HBITMAP image=CreateDIBSection(NULL,&info,DIB_RGB_COLORS,(void **)&pixels,NULL,0);if(!image)return false;
        for(int y=0;y<height;y++)for(int x=0;x<width;x++){const uint8_t *p=rgba+(size_t)y*stride+x*4;unsigned a=p[3];pixels[(size_t)y*width+x]=(a<<24)|(((p[0]*a+127)/255)<<16)|(((p[1]*a+127)/255)<<8)|((p[2]*a+127)/255);}
        size_t bytes=(size_t)((width+15)/16)*2*height;void *zero=calloc(1,bytes);HBITMAP mask=zero?CreateBitmap(width,height,1,1,zero):NULL;free(zero);
        if(mask){ICONINFO icon={0};icon.fIcon=TRUE;icon.hbmMask=mask;icon.hbmColor=image;next=CreateIconIndirect(&icon);DeleteObject(mask);}DeleteObject(image);if(!next)return false;
    }
    SendMessageW(w->hwnd,WM_SETICON,ICON_BIG,(LPARAM)next);SendMessageW(w->hwnd,WM_SETICON,ICON_SMALL,(LPARAM)next);HICON old=w->icon;w->icon=next;if(old)DestroyIcon(old);return true;
}
bool cp_app_set_badge(const char *text,uint32_t fill,uint32_t ink){
    if(!windows)return false;if(text&&strlen(text)>1024)return false;wchar_t *next=text?wide(text):NULL;if(text&&!next)return false;
    if((!next&&!app_badge)||(next&&app_badge&&!wcscmp(next,app_badge)&&fill==badge_fill&&ink==badge_ink)){free(next);return true;}
    free(app_badge);app_badge=next;badge_fill=fill;badge_ink=ink;for(cp_window *w=windows;w;w=w->next)if(w->hwnd)cp_taskbar_overlay(w->hwnd,app_badge,fill,ink);return true;
}
static bool owner(const cp_window *w){return w&&w->hwnd&&w->owner==GetCurrentThreadId();}
cp_window_options cp_window_default_options(void){return (cp_window_options){true,true,false,false,1,1,8192,8192};}
bool cp_window_get_state(const cp_window *w,cp_window_state *state){
    if(!owner(w)||!state)return false;RECT outer,client;if(!GetWindowRect(w->hwnd,&outer)||!GetClientRect(w->hwnd,&client))return false;
    float scale=(float)GetDpiForWindow(w->hwnd)/96;DWORD ex=(DWORD)GetWindowLongPtrW(w->hwnd,GWL_EXSTYLE);
    *state=(cp_window_state){outer.left/scale,outer.top/scale,(client.right-client.left)/scale,(client.bottom-client.top)/scale,GetForegroundWindow()==w->hwnd,IsIconic(w->hwnd)!=FALSE,IsZoomed(w->hwnd)!=FALSE,w->fullscreen,(ex&WS_EX_TOPMOST)!=0,w->options.click_through};return true;
}
bool cp_window_set_position(cp_window *w,float x,float y){
    if(!owner(w)||w->fullscreen||!isfinite(x)||!isfinite(y)||fabsf(x)>1000000||fabsf(y)>1000000)return false;
    float scale=(float)GetDpiForWindow(w->hwnd)/96;return SetWindowPos(w->hwnd,NULL,(int)roundf(x*scale),(int)roundf(y*scale),0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE)!=FALSE;
}
bool cp_window_set_size(cp_window *w,float width,float height){
    if(!owner(w)||w->fullscreen||!isfinite(width)||!isfinite(height)||width<=0||height<=0)return false;
    width=fmaxf((float)w->options.min_width,fminf(width,(float)w->options.max_width));height=fmaxf((float)w->options.min_height,fminf(height,(float)w->options.max_height));
    UINT dpi=GetDpiForWindow(w->hwnd);RECT r={0,0,(int)roundf(width*dpi/96),(int)roundf(height*dpi/96)};
    if(!AdjustWindowRectExForDpi(&r,(DWORD)GetWindowLongPtrW(w->hwnd,GWL_STYLE),FALSE,(DWORD)GetWindowLongPtrW(w->hwnd,GWL_EXSTYLE),dpi))return false;
    return SetWindowPos(w->hwnd,NULL,0,0,r.right-r.left,r.bottom-r.top,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE)!=FALSE;
}
bool cp_window_set_limits(cp_window *w,int minw,int minh,int maxw,int maxh){
    if(!owner(w)||minw<1||minh<1||minw>8192||minh>8192||maxw<0||maxh<0||maxw>8192||maxh>8192)return false;if(!maxw)maxw=8192;if(!maxh)maxh=8192;if(minw>maxw||minh>maxh)return false;
    w->options.min_width=minw;w->options.min_height=minh;w->options.max_width=maxw;w->options.max_height=maxh;
    cp_window_state state;if(!w->fullscreen&&cp_window_get_state(w,&state)&&!state.minimized&&!state.maximized)return cp_window_set_size(w,state.width,state.height);return true;
}
bool cp_window_set_topmost(cp_window *w,bool topmost){if(!owner(w))return false;bool ok=SetWindowPos(w->hwnd,topmost?HWND_TOPMOST:HWND_NOTOPMOST,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOACTIVATE)!=FALSE;if(ok)w->options.topmost=topmost;return ok;}
bool cp_window_set_click_through(cp_window *w,bool enabled){
    if(!owner(w))return false;LONG_PTR old=GetWindowLongPtrW(w->hwnd,GWL_EXSTYLE),next=enabled?old|WS_EX_LAYERED|WS_EX_TRANSPARENT:old&~WS_EX_TRANSPARENT;if(!enabled&&!w->options.transparent)next&=~WS_EX_LAYERED;
    SetLastError(0);if(!SetWindowLongPtrW(w->hwnd,GWL_EXSTYLE,next)&&GetLastError())return false;
    if(enabled&&!w->options.transparent&&!SetLayeredWindowAttributes(w->hwnd,0,255,LWA_ALPHA)){SetWindowLongPtrW(w->hwnd,GWL_EXSTYLE,old);return false;}w->options.click_through=enabled;return true;
}
bool cp_window_set_fullscreen(cp_window *w,bool enabled){
    if(!owner(w))return false;if(w->fullscreen==enabled)return true;
    if(enabled){MONITORINFO info={sizeof info};w->placement.length=sizeof w->placement;if(!GetWindowPlacement(w->hwnd,&w->placement)||!GetMonitorInfoW(MonitorFromWindow(w->hwnd,MONITOR_DEFAULTTONEAREST),&info))return false;
        w->restore_style=(DWORD)GetWindowLongPtrW(w->hwnd,GWL_STYLE);w->fullscreen=true;SetWindowLongPtrW(w->hwnd,GWL_STYLE,w->restore_style&~WS_OVERLAPPEDWINDOW);
        if(!SetWindowPos(w->hwnd,NULL,info.rcMonitor.left,info.rcMonitor.top,info.rcMonitor.right-info.rcMonitor.left,info.rcMonitor.bottom-info.rcMonitor.top,SWP_NOZORDER|SWP_NOACTIVATE|SWP_FRAMECHANGED)){
            SetWindowLongPtrW(w->hwnd,GWL_STYLE,w->restore_style);w->fullscreen=false;return false;}
    }else{w->fullscreen=false;SetWindowLongPtrW(w->hwnd,GWL_STYLE,w->restore_style);bool ok=SetWindowPlacement(w->hwnd,&w->placement)!=FALSE;
        ok=SetWindowPos(w->hwnd,NULL,0,0,0,0,SWP_NOMOVE|SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE|SWP_FRAMECHANGED)!=FALSE&&ok;return ok;}
    return true;
}
bool cp_window_focus(cp_window *w){if(!owner(w))return false;if(IsIconic(w->hwnd))ShowWindow(w->hwnd,SW_RESTORE);return SetForegroundWindow(w->hwnd)!=FALSE;}
bool cp_window_drag(cp_window *w){if(!owner(w)||w->fullscreen)return false;POINT p;if(!GetCursorPos(&p))return false;ReleaseCapture();w->input.down=false;w->input.cancel=true;return PostMessageW(w->hwnd,WM_NCLBUTTONDOWN,HTCAPTION,MAKELPARAM(p.x,p.y))!=FALSE;}
bool cp_window_request_attention(cp_window *w,cp_attention attention){
    if(!owner(w)||attention<CP_ATTENTION_NONE||attention>CP_ATTENTION_CRITICAL)return false;if(GetForegroundWindow()==w->hwnd)attention=CP_ATTENTION_NONE;if(w->attention==attention)return true;
    FLASHWINFO info={sizeof info,w->hwnd,attention==CP_ATTENTION_NONE?FLASHW_STOP:attention==CP_ATTENTION_CRITICAL?FLASHW_ALL|FLASHW_TIMERNOFG:FLASHW_TRAY,attention==CP_ATTENTION_INFORMATIONAL?3u:0u,0};
    FlashWindowEx(&info);w->attention=attention;return true;
}
cp_waker cp_window_waker(const cp_window *w){return w?(cp_waker){w->hwnd,w->generation,w->wake_message}:(cp_waker){0};}
bool cp_wake(cp_waker waker){
    if(!waker.window||!waker.message)return false;DWORD process=0;GetWindowThreadProcessId(waker.window,&process);
    return process==GetCurrentProcessId()&&PostMessageW(waker.window,waker.message,(WPARAM)waker.generation,0)!=FALSE;
}
void cp_window_destroy(cp_window *w){
    if(!w||w->owner!=GetCurrentThreadId())return;
    if(w->clock){
        EnterCriticalSection(&w->clock->lock);
        w->clock->running=false;w->clock->closed=true;
        LeaveCriticalSection(&w->clock->lock);
        WakeConditionVariable(&w->clock->changed);
        CloseHandle(w->clock->thread);
        frame_clock_release(w->clock);
        w->clock=NULL;
    }
    cp_touchpad_destroy(w->touchpad);w->touchpad=NULL;
    if(w->hwnd)DestroyWindow(w->hwnd);
    cp_drop_dispose(w->drops);cp_uia_detach(w->ui.native_access);cp_ui_dispose(&w->ui);cp_scene_dispose(w->scene);cp_layer_dispose(&w->alpha);cp_dw_text_destroy(w->color_text);if(w->icon)DestroyIcon(w->icon);
    for(size_t i=0;i<TEXT_CACHE_SLOTS;i++)run_free(w,w->runs+i);
    if(w->original_bitmap&&w->dc)SelectObject(w->dc,w->original_bitmap);
    if(w->bitmap)DeleteObject(w->bitmap);if(w->dc)DeleteDC(w->dc);
    cp_window **link=&windows;while(*link&&*link!=w)link=&(*link)->next;if(*link)*link=w->next;
    if(!windows){free(app_badge);app_badge=NULL;close_settings();}while(w->input_first){input_pending *e=w->input_first;w->input_first=e->next;free(e);}free(w);
}
typedef HRESULT (WINAPI *cp_dpi_for_mon_fn)(HMONITOR,int,UINT *,UINT *);
static INIT_ONCE shcore_once=INIT_ONCE_STATIC_INIT;
static cp_dpi_for_mon_fn shcore_dpi_fn=NULL;
static BOOL CALLBACK init_shcore_fn(PINIT_ONCE once,PVOID param,PVOID *ctx){
    (void)once;(void)param;(void)ctx;
    HMODULE sh=LoadLibraryExW(L"shcore.dll",NULL,LOAD_LIBRARY_SEARCH_SYSTEM32);
    if(sh){FARPROC p=GetProcAddress(sh,"GetDpiForMonitor");memcpy(&shcore_dpi_fn,&p,sizeof p);}
    return TRUE;
}
static cp_dpi_for_mon_fn dpi_for_monitor_fn(void){InitOnceExecuteOnce(&shcore_once,init_shcore_fn,NULL,NULL);return shcore_dpi_fn;}
static void fill_monitor_info(HMONITOR hm,cp_dpi_for_mon_fn fn,cp_monitor *m){
    MONITORINFO mi={sizeof mi};memset(m,0,sizeof *m);if(!GetMonitorInfoW(hm,&mi))return;
    UINT dx=96,dy=96;if(fn)fn(hm,0,&dx,&dy);
    float s=(float)(dx?dx:96)/96.0f;m->scale=s;m->primary=(mi.dwFlags&MONITORINFOF_PRIMARY)!=0;
    m->bounds=(cp_rect){mi.rcMonitor.left/s,mi.rcMonitor.top/s,(mi.rcMonitor.right-mi.rcMonitor.left)/s,(mi.rcMonitor.bottom-mi.rcMonitor.top)/s};
    m->work_area=(cp_rect){mi.rcWork.left/s,mi.rcWork.top/s,(mi.rcWork.right-mi.rcWork.left)/s,(mi.rcWork.bottom-mi.rcWork.top)/s};
}
typedef struct {cp_monitor *out;size_t cap,count;cp_dpi_for_mon_fn fn;} mon_enum_ctx;
static BOOL CALLBACK enum_monitor_proc(HMONITOR hm,HDC dc,LPRECT r,LPARAM lp){
    (void)dc;(void)r;mon_enum_ctx *ctx=(mon_enum_ctx *)lp;
    if(ctx->out&&ctx->count<ctx->cap)fill_monitor_info(hm,ctx->fn,ctx->out+ctx->count);
    ctx->count++;return TRUE;
}
size_t cp_monitors(cp_monitor *out,size_t capacity){
    mon_enum_ctx ctx={out,out?capacity:0,0,dpi_for_monitor_fn()};
    EnumDisplayMonitors(NULL,NULL,enum_monitor_proc,(LPARAM)&ctx);
    return ctx.count;
}
bool cp_window_monitor(const cp_window *w,cp_monitor *out){
    if(!owner(w)||!out)return false;
    HMONITOR hm=MonitorFromWindow(w->hwnd,MONITOR_DEFAULTTONEAREST);if(!hm)return false;
    fill_monitor_info(hm,dpi_for_monitor_fn(),out);
    return true;
}
bool cp_window_set_maximize_rect(cp_window *w,cp_rect r){
    if(!owner(w))return false;
    if(isfinite(r.x)&&isfinite(r.y)&&isfinite(r.w)&&isfinite(r.h)&&r.w>0&&r.h>0){w->max_rect=r;w->has_max_rect=true;}
    else w->has_max_rect=false;
    return true;
}
bool cp_window_show_menu(cp_window *w,float x,float y){
    if(!owner(w)||!isfinite(x)||!isfinite(y))return false;
    HMENU sys=GetSystemMenu(w->hwnd,FALSE);if(!sys)return false;
    float s=w->canvas.scale?w->canvas.scale:1.0f;
    POINT pt={(LONG)roundf(x*s),(LONG)roundf(y*s)};
    if(!ClientToScreen(w->hwnd,&pt))return false;
    UINT cmd=(UINT)TrackPopupMenu(sys,TPM_RETURNCMD|TPM_RIGHTBUTTON,pt.x,pt.y,0,w->hwnd,NULL);
    if(cmd)PostMessageW(w->hwnd,WM_SYSCOMMAND,(WPARAM)cmd,0);
    return true;
}
cp_window *cp_window_open(const cp_window_desc *desc){return cp_window_open_ex(desc,NULL);}
cp_window *cp_window_open_ex(const cp_window_desc *desc,const cp_window_options *options){
    if(!desc||!desc->frame||desc->width<1||desc->height<1||desc->width>8192||desc->height>8192)return NULL;
    SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);HINSTANCE instance=GetModuleHandleW(NULL);
    WNDCLASSEXW wc={0};wc.cbSize=sizeof wc;wc.hInstance=instance;wc.lpfnWndProc=procedure;wc.hCursor=LoadCursor(NULL,IDC_ARROW);wc.lpszClassName=L"ExperimentalPureCPort";
    if(!RegisterClassExW(&wc)&&GetLastError()!=ERROR_CLASS_ALREADY_EXISTS)return NULL;
    cp_window *w=calloc(1,sizeof *w);if(!w)return NULL;w->owner=GetCurrentThreadId();w->generation=(uint64_t)InterlockedIncrement64(&next_generation);
    w->options=options?*options:cp_window_default_options();if(!w->options.min_width)w->options.min_width=1;if(!w->options.min_height)w->options.min_height=1;
    if(!w->options.max_width)w->options.max_width=8192;if(!w->options.max_height)w->options.max_height=8192;
    if(w->options.min_width<1||w->options.min_height<1||w->options.min_width>w->options.max_width||w->options.min_height>w->options.max_height||w->options.max_width>8192||w->options.max_height>8192){free(w);return NULL;}
    w->wake_message=RegisterWindowMessageW(L"C Port Lab wake 532219ef-4bb7-4e31-bdb3-d464d4b8af88");
    if(!w->wake_message){cp_window_destroy(w);return NULL;}
    w->taskbar_created=RegisterWindowMessageW(L"TaskbarButtonCreated");
    wcscpy_s(w->font_family,128,L"Segoe UI");w->font_weight=FW_NORMAL;w->desc=*desc;w->running=true;w->dirty=true;w->full_present_needed=true;
    QueryPerformanceFrequency(&w->frequency);QueryPerformanceCounter(&w->start);w->last=w->start;
    wchar_t *title=wide(desc->title?desc->title:"C port");if(!title){cp_window_destroy(w);return NULL;}
    DWORD style=w->options.decorated&&!w->options.transparent?WS_OVERLAPPEDWINDOW:WS_POPUP;if(!w->options.resizable)style&=~(WS_THICKFRAME|WS_MAXIMIZEBOX);DWORD ex=w->options.topmost?WS_EX_TOPMOST:0;if(w->options.transparent)ex|=WS_EX_LAYERED;if(w->options.skip_taskbar)ex|=WS_EX_TOOLWINDOW;
    int width=desc->width,height=desc->height;if(width<w->options.min_width)width=w->options.min_width;if(width>w->options.max_width)width=w->options.max_width;if(height<w->options.min_height)height=w->options.min_height;if(height>w->options.max_height)height=w->options.max_height;
    if(w->options.parent&&!owner(w->options.parent)){cp_window_destroy(w);return NULL;}
    HWND owner_hwnd=w->options.parent?w->options.parent->hwnd:NULL;
    UINT dpi=GetDpiForSystem();RECT r={0,0,MulDiv(width,(int)dpi,96),MulDiv(height,(int)dpi,96)};AdjustWindowRectExForDpi(&r,style,FALSE,ex,dpi);
    HWND hwnd=CreateWindowExW(ex,wc.lpszClassName,title,style,CW_USEDEFAULT,CW_USEDEFAULT,r.right-r.left,r.bottom-r.top,owner_hwnd,NULL,instance,w);free(title);
    if(!hwnd){cp_window_destroy(w);return NULL;}
    if(!w->options.decorated&&!w->options.transparent){
        HMODULE dwm=LoadLibraryExW(L"dwmapi.dll",NULL,LOAD_LIBRARY_SEARCH_SYSTEM32);
        if(dwm){
            typedef HRESULT (WINAPI *dwm_attr_fn)(HWND,DWORD,LPCVOID,DWORD);
            dwm_attr_fn set_attr=NULL;FARPROC p=GetProcAddress(dwm,"DwmSetWindowAttribute");memcpy(&set_attr,&p,sizeof p);
            if(set_attr){DWORD pref=2;set_attr(hwnd,33,&pref,sizeof pref);}
            FreeLibrary(dwm);
        }
    }
    DragAcceptFiles(hwnd,TRUE);
    if(w->options.click_through&&!cp_window_set_click_through(w,true)){cp_window_destroy(w);return NULL;}
    w->dc=CreateCompatibleDC(NULL);if(!w->dc){cp_window_destroy(w);return NULL;}
    GetClientRect(hwnd,&r);if(!resize(w,r.right,r.bottom)){cp_window_destroy(w);return NULL;}
    w->scene=cp_scene_create();if(!w->scene){cp_window_destroy(w);return NULL;}
    cp_ui_init(&w->ui,text,w);w->ui.font_backend=set_font;w->ui.native_window=hwnd;w->ui.native_access=cp_uia_attach(hwnd,&w->ui);
    w->touchpad=cp_touchpad_attach(hwnd,touchpad_wake,w);
    w->color_text=cp_dw_text_create();w->ui.text_caret_side=text_caret_side;w->ui.text_hit_side=text_hit_side;w->ui.text_move_side=text_move_side;
    w->ui.text_caret=text_caret;w->ui.text_hit=text_hit;w->ui.text_selection=text_selection;w->ui.text_move=text_move;
    w->ui.transparent_background=w->options.transparent;if(w->options.transparent)w->ui.theme.background=0;
    w->next=windows;windows=w;
    if(w->options.has_position&&!cp_window_set_position(w,w->options.x,w->options.y)){cp_window_destroy(w);return NULL;}
    else if(!w->options.has_position&&w->options.centered){
        RECT wr,target={0};
        if(GetWindowRect(hwnd,&wr)){
            bool have=owner_hwnd&&GetWindowRect(owner_hwnd,&target);
            if(!have){MONITORINFO mi={sizeof mi};mi.cbSize=sizeof mi;POINT z={0,0};have=GetMonitorInfoW(MonitorFromPoint(z,MONITOR_DEFAULTTOPRIMARY),&mi)!=FALSE;target=mi.rcWork;}
            if(have){
                int wx=target.left+((target.right-target.left)-(wr.right-wr.left))/2;
                int wy=target.top+((target.bottom-target.top)-(wr.bottom-wr.top))/2;
                SetWindowPos(hwnd,NULL,wx,wy,0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE);
            }
        }
    }
    if(w->options.fullscreen&&!cp_window_set_fullscreen(w,true)){cp_window_destroy(w);return NULL;}
    if(w->taskbar_created)ChangeWindowMessageFilterEx(hwnd,w->taskbar_created,MSGFLT_ALLOW,NULL);
    w->input.mouse_x=w->input.mouse_y=-1e9f;render_frame(w);if(w->hwnd){if(!w->options.hidden)ShowWindow(w->hwnd,w->options.unfocused?SW_SHOWNOACTIVATE:SW_SHOWDEFAULT);if(app_badge)cp_taskbar_overlay(w->hwnd,app_badge,badge_fill,badge_ink);}return w;
}
int cp_windows_step(bool wait){
    MSG msg;
    for(;;){
        for(int i=0;i<2;i++)if(settings[i].event&&WaitForSingleObject(settings[i].event,0)==WAIT_OBJECT_0){
            if(RegNotifyChangeKeyValue(settings[i].key,FALSE,REG_NOTIFY_CHANGE_LAST_SET,settings[i].event,TRUE)!=ERROR_SUCCESS){RegCloseKey(settings[i].key);CloseHandle(settings[i].event);memset(settings+i,0,sizeof settings[i]);}settings_changed();
        }
        if(PeekMessageW(&msg,NULL,0,0,PM_REMOVE)){if(msg.message==WM_QUIT){quit_code=(int)msg.wParam;return 0;}TranslateMessage(&msg);DispatchMessageW(&msg);return 1;}
        if(!wait)return 1;HANDLE events[2];DWORD count=0;for(int i=0;i<2;i++)if(settings[i].event)events[count++]=settings[i].event;
        DWORD result=MsgWaitForMultipleObjectsEx(count,events,INFINITE,QS_ALLINPUT,MWMO_INPUTAVAILABLE);if(result==WAIT_FAILED)return -1;
        if(result<WAIT_OBJECT_0+count){for(int i=0;i<2;i++)if(settings[i].event==events[result-WAIT_OBJECT_0]){
            if(RegNotifyChangeKeyValue(settings[i].key,FALSE,REG_NOTIFY_CHANGE_LAST_SET,settings[i].event,TRUE)!=ERROR_SUCCESS){RegCloseKey(settings[i].key);CloseHandle(settings[i].event);memset(settings+i,0,sizeof settings[i]);}break;}settings_changed();}
    }
}

int cp_run(const cp_window_desc *desc){
    if(!desc||!desc->frame||desc->width<1||desc->height<1||desc->width>8192||desc->height>8192)return 1;
    cp_window *w=cp_window_open(desc);if(!w)return 3;quit_code=0;
    while(cp_window_alive(w)){int status=cp_windows_step(true);if(status<=0){if(status<0)w->error=4;else if(!w->error)w->error=quit_code;break;}}
    int error=w->error;cp_window_destroy(w);return error;
}
