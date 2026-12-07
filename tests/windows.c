#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <string.h>
#include "c_port.h"
#include "c_port_platform.h"
#include "c_port_edit.h"
#include "c_port_scene.h"
#include "c_port_access.h"
#include "c_port_rich.h"
#include "c_port_effects.h"
#include <stdlib.h>
static int frames,failures;
static void alpha_paint(cp_canvas *c,void *user){cp_ui *u=user;u->text_backend(u->text_user,c,(cp_rect){0,0,160,40},"Alpha",16,0x8069b8ff,true);}
static void alpha_text(cp_ui *u){
    uint32_t a[160*50],b[160*50];cp_canvas first,second;cp_canvas_init(&first,a,160,50,160,1);cp_canvas_init(&second,b,160,50,160,1);cp_clear(&first,0xff000000);cp_clear(&second,0xff000000);
    u->text_backend(u->text_user,&first,(cp_rect){0,0,160,40},"Alpha",16,0xffff0000,true);
    u->text_backend(u->text_user,&second,(cp_rect){0,0,160,40},"Alpha",16,0x80ff0000,true);
    bool ink=false;for(size_t i=0;i<160*50;i++){unsigned full=(a[i]>>16)&255,expected=(full*128+128+((full*128+128)>>8))>>8;ink|=full>0;if(((b[i]>>16)&255)!=expected||b[i]&0x00ffff)failures++;}if(!ink)failures++;
    cp_layer layer={0};if(!cp_layer_render(&layer,160,50,1,alpha_paint,u)){failures++;return;}ink=false;
    for(size_t i=0;i<160*50;i++){unsigned alpha=layer.pixels[i]>>24;ink|=alpha>0;if(alpha>129)failures++;}if(!ink)failures++;cp_layer_dispose(&layer);
}
static void frame(cp_ui *u,void *user){
    (void)user;frames++;
    float width=u->text_backend(u->text_user,u->canvas,(cp_rect){10,10,200,30},"C port",16,0xffffffff,true);
    if(width<=0)failures++;
    /* UTF-8 Persian shaping and emoji must produce a nonempty native text run. */
    width=u->text_backend(u->text_user,u->canvas,(cp_rect){10,50,240,30},"\xd8\xb3\xd9\x84\xd8\xa7\xd9\x85 \xf0\x9f\x98\x80",16,0xffffffff,true);
    if(width<=0)failures++;
    /* Windows font input rejects malformed UTF-8 without drawing/crashing. */
    width=u->text_backend(u->text_user,u->canvas,(cp_rect){10,90,200,30},"\xff",16,0xffffffff,true);
    if(width!=0)failures++;
    if(!u->text_caret||!u->text_hit||!u->text_move)failures++;
    else{
        const char *rtl="\xd8\xb3\xd9\x84\xd8\xa7\xd9\x85";size_t length=strlen(rtl);
        float first=u->text_caret(u->text_user,u->canvas,rtl,0,16),last=u->text_caret(u->text_user,u->canvas,rtl,length,16);
        if(first<=last)failures++;
        size_t next=u->text_move(u->text_user,u->canvas,rtl,0,-1,false,16);if(next==SIZE_MAX||next==0)failures++;
        if(u->text_caret(u->text_user,u->canvas,rtl,next,16)>=first)failures++;
    }
    char field[64]="Persian \xd8\xb3\xd9\x84\xd8\xa7\xd9\x85";u->focus=456;
    cp_textarea(u,456,(cp_rect){140,10,120,100},field,sizeof field);
    cp_rounded(u->canvas,(cp_rect){10,100,120,40},8,0x8069b8ff);
    cp_text_cache_stats before,after;
    if(!cp_native_text_cache_stats(u,&before))failures++;
    const char *repeated="Cached Persian: \xd8\xb3\xd9\x84\xd8\xa7\xd9\x85";
    float expected=u->text_backend(u->text_user,u->canvas,(cp_rect){0},repeated,17,0,false);
    cp_native_text_cache_stats(u,&before);
    for(int i=0;i<1000;i++)if(u->text_backend(u->text_user,u->canvas,(cp_rect){0},repeated,17,0,false)!=expected)failures++;
    cp_native_text_cache_stats(u,&after);if(after.hits-before.hits!=1000||after.misses!=before.misses)failures++;
    for(int i=0;i<300;i++){char label[64];snprintf(label,sizeof label,"Unique shaping cache run %d",i);u->text_backend(u->text_user,u->canvas,(cp_rect){0},label,11+(i%9),0,false);}
    cp_native_text_cache_stats(u,&after);if(after.entries>128||after.units>524288)failures++;
    /* Geometry must remain valid after LRU eviction and re-shaping. */
    if(u->text_backend(u->text_user,u->canvas,(cp_rect){0},repeated,17,0,false)!=expected)failures++;
    if(!cp_native_font(u,"Consolas",400,false))failures++;
    float a=u->text_backend(u->text_user,u->canvas,(cp_rect){0},"iiii",16,0,false);
    float b=u->text_backend(u->text_user,u->canvas,(cp_rect){0},"WWWW",16,0,false);if(a!=b)failures++;
    if(cp_native_font(u,"\xff",400,false)||cp_native_font(u,"Segoe UI",0,false))failures++;
    cp_native_text_cache_clear(u);cp_native_text_cache_stats(u,&after);if(after.entries||after.units)failures++;
    cp_native_font(u,NULL,400,false);
    alpha_text(u);PostQuitMessage(0);
}
typedef struct {int step;uint32_t *saved;size_t bytes;} text_parity;
static void native_text_scene(cp_ui *u,int mode){
    cp_rich_run runs[]={{"Rich ",CP_RICH_TEXT,CP_RICH_BOLD,0,0},{"Persian \xd9\x81\xd8\xa7\xd8\xb1\xd8\xb3\xdb\x8c",CP_RICH_LINK,CP_RICH_ITALIC,0,1},{" code",CP_RICH_CODE,0,0,0}};
    cp_rich_text(u,789,(cp_rect){10,135,260,40},runs,3,(cp_rich_options){true,false,13,20,0,CP_TEXT_START});
    cp_native_font(u,"Segoe UI",400,false);
    cp_label(u,(cp_rect){10,10,250,30},"Cached UTF-8 / English",0xffddeeff);
    cp_native_font(u,"Segoe UI",700,true);
    cp_label(u,(cp_rect){mode?45.0f:20.0f,55,230,30},mode?"Moved short text":"Long text with overhang",0xff69b8ff);
    cp_native_font(u,"Segoe UI",400,false);
    cp_irect clip=cp_clip_push(u->canvas,(cp_rect){5.5f,90.5f,200.5f,45.5f});
    cp_label(u,(cp_rect){15,90,240,40},"\xd8\xb3\xd9\x84\xd8\xa7\xd9\x85 \xd9\x81\xd8\xa7\xd8\xb1\xd8\xb3\xdb\x8c",0xffaaccbb);cp_clip_pop(u->canvas,clip);
}
static void parity_frame(cp_ui *u,void *user){
    text_parity *p=user;cp_canvas *c=u->canvas;size_t bytes=(size_t)c->stride*c->height*4;
    /* Begin only records the clear. These deliberate reads inspect the previous
     * completed framebuffer before drawing this frame; no flush is wanted. */
    if(p->step==1||p->step==3){if(!p->saved){p->saved=malloc(bytes);p->bytes=bytes;}if(p->saved)memcpy(p->saved,c->pixels,bytes);else failures++;}
    if(p->step==2||p->step==4){if(!p->saved||p->bytes!=bytes||memcmp(p->saved,c->pixels,bytes)){failures++;if(p->saved&&p->bytes==bytes){for(size_t i=0;i<bytes/4;i++)if(p->saved[i]!=c->pixels[i]){fprintf(stderr,"native text parity step=%d first pixel=(%zu,%zu) expected=%08x actual=%08x\n",p->step,i%c->stride,i/c->stride,p->saved[i],c->pixels[i]);break;}}}}
    if(p->step==0||p->step==3)cp_scene_direct(c);
    native_text_scene(u,p->step>=2?1:0);
    if(p->step++>=4)PostQuitMessage(0);else u->repaint=true;
}
static int image_tests(void){
    cp_bitmap bitmap;
    if(!cp_bitmap_load(CP_FIXTURE_DIR "/test-image.png",&bitmap))return 3;
    if(bitmap.width!=2||bitmap.height!=2||bitmap.stride!=8||bitmap.rgba[0]!=255||bitmap.rgba[1]!=0||bitmap.rgba[3]!=255||bitmap.rgba[7]!=128)failures++;
    cp_bitmap_free(&bitmap);
    if(!cp_bitmap_load(CP_FIXTURE_DIR "/test-image.jpg",&bitmap))return 3;
    if(bitmap.width!=8||bitmap.height!=8||bitmap.rgba[3]!=255)failures++;cp_bitmap_free(&bitmap);
    if(cp_bitmap_load(CP_FIXTURE_DIR "/does-not-exist.png",&bitmap))return 3;
    cp_dialog_desc invalid={(cp_dialog_kind)-1};cp_paths paths={0};
    if(cp_file_dialog(&invalid,&paths)!=CP_DIALOG_ERROR)failures++;
    return 0;
}
int main(void){
    cp_window_desc d={"C port native regression",280,180,false,frame,NULL};
    /* Keep GDI initialized while measuring. Windows/Uniscribe initialize shared
     * process resources lazily, so establish the baseline after ten cycles. */
    HDC anchor=CreateCompatibleDC(NULL);if(!anchor)return 1;
    for(int i=0;i<10;i++)if(cp_run(&d)){DeleteDC(anchor);return 1;}
    GdiFlush();
    DWORD gdi_before=GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS),handles_before=0;
    GetProcessHandleCount(GetCurrentProcess(),&handles_before);
    int cycles=20;const char *requested=getenv("CP_NATIVE_CYCLES");if(requested){int n=atoi(requested);if(n>=20&&n<=200)cycles=n;}
    bool trace=getenv("CP_NATIVE_TRACE")!=NULL;
    for(int i=0;i<cycles;i++){if(cp_run(&d))return 2;if(cp_uia_attached_windows()!=0)failures++;if(trace){DWORD handles=0;GetProcessHandleCount(GetCurrentProcess(),&handles);printf("cycle=%d handles=%lu GDI=%lu\n",i,handles,GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS));}}
    DWORD gdi_after=GetGuiResources(GetCurrentProcess(),GR_GDIOBJECTS),handles_after=0;
    GetProcessHandleCount(GetCurrentProcess(),&handles_after);
    /* GDI ownership and our UIA attachment references must return to baseline.
     * Total process handles also include asynchronous OS/client COM/UIA workers:
     * 100-cycle traces showed plateaus/oscillation rather than per-window growth.
     * Record that count as an observation, not a deterministic leak assertion. */
    if(gdi_after>gdi_before||cp_uia_attached_windows()!=0)failures++;
    DeleteDC(anchor);
    /* WIC/COM may lazily create OS worker handles. Test it after the isolated
     * window resource measurement, so those workers are not counted as leaks. */
    if(image_tests())return 3;
    text_parity parity={0};cp_window_desc pd={"C text cache differential",280,180,false,parity_frame,&parity};
    if(cp_run(&pd))return 4;free(parity.saved);
    printf("native frames=%d failures=%d GDI=%lu->%lu handles(observed)=%lu->%lu UIA attachments=%zu; WIC PNG/JPEG passed\n",frames,failures,gdi_before,gdi_after,handles_before,handles_after,cp_uia_attached_windows());
    return failures?1:0;
}

