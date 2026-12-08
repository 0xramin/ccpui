#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "text_color_win32.h"
#include "c_port_effects.h"
#include "c_port_edit.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
static int checks,failures;static uint32_t pixels[400*200];static cp_canvas canvas;static cp_font_desc font={"Segoe UI",400,false};
#define CHECK(x) do{checks++;if(!(x)){if(failures<20)fprintf(stderr,"FAIL line=%d: %s\n",__LINE__,#x);failures++;}}while(0)
static void draw_layer(cp_canvas *c,void *user){float width=0;CHECK(cp_dw_text_draw(user,&font,c,(cp_rect){0,0,100,80},"😀",48,0xffffffff,true,&width));}
static cp_ui *native_ui;
static void native_frame(cp_ui *u,void *user){(void)user;native_ui=u;}
static size_t count_colors(void){size_t n=0;for(size_t i=0;i<400*200;i++){uint32_t p=pixels[i];if((p>>16&255)!=(p>>8&255)||(p>>8&255)!=(p&255))n++;}return n;}
static void native(void){cp_window_desc desc={"C color text integration",240,100,false,native_frame,NULL};cp_window_options options=cp_window_default_options();options.hidden=true;cp_window *w=cp_window_open_ex(&desc,&options);CHECK(w&&native_ui);if(!w)return;cp_ui *u=native_ui;CHECK(u->text_caret_side&&u->text_hit_side&&u->text_move_side);cp_clear(&canvas,0xff000000);u->text_backend(u->text_user,&canvas,(cp_rect){0,0,200,100},"😀",48,0xffffffff,true);CHECK(count_colors()>100);
    const char *s="abc אבג xyz";cp_text_position p={0,true};float x=u->text_caret_side(u->text_user,&canvas,s,p,24);unsigned steps=0;for(;steps<64;steps++){cp_text_position next=u->text_move_side(u->text_user,&canvas,s,p,1,false,24);if(next.byte==SIZE_MAX)break;float nx=u->text_caret_side(u->text_user,&canvas,s,next,24);CHECK(nx>x);p=next;x=nx;}CHECK(steps>5&&steps<64);
    CHECK(cp_native_font(u,"Long family name exceeding the legacy thirty one character GDI limit",400,false));CHECK(cp_native_font(u,"Segoe UI",400,false));CHECK(cp_native_color_text(u,false));cp_clear(&canvas,0xff000000);u->text_backend(u->text_user,&canvas,(cp_rect){0,0,200,100},"😀",48,0xffffffff,true);CHECK(count_colors()==0);CHECK(cp_native_color_text(u,true));cp_clear(&canvas,0xff000000);u->text_backend(u->text_user,&canvas,(cp_rect){0,0,200,100},"😀",48,0xffffffff,true);CHECK(count_colors()>100);cp_window_destroy(w);
}
typedef struct {cp_dw_text *engine;cp_font_desc font;uint32_t color;} bitmap_layer_args;
static void bitmap_layer(cp_canvas *c,void *user){bitmap_layer_args *a=user;float width=0;CHECK(cp_dw_text_draw(a->engine,&a->font,c,(cp_rect){0,0,96,96},"😀",64,a->color,true,&width));}
static void bitmap_fixture(cp_dw_text *w,const char *reference){
    char path[2048];size_t prefix=0;for(size_t i=0;reference[i];i++)if(reference[i]=='/'||reference[i]=='\\')prefix=i+1;CHECK(prefix+strlen("CPUI-Bitmap-Fixture.ttf")+1<sizeof path);if(prefix+strlen("CPUI-Bitmap-Fixture.ttf")+1>=sizeof path)return;memcpy(path,reference,prefix);strcpy(path+prefix,"CPUI-Bitmap-Fixture.ttf");
    FILE *file=fopen(path,"rb");CHECK(file!=NULL);if(!file)return;fseek(file,0,SEEK_END);long length=ftell(file);rewind(file);void *data=length>0?malloc((size_t)length):NULL;CHECK(data!=NULL);if(!data){fclose(file);return;}CHECK(fread(data,1,(size_t)length,file)==(size_t)length);fclose(file);cp_font_resource *resource=cp_font_resource_create(data,(size_t)length);free(data);CHECK(resource!=NULL);if(!resource)return;
    cp_font_desc bitmap={"CPUI Bitmap Fixture",400,false};const char *glyphs[]={"😀","\xee\x80\x81","\xee\x80\x82"};const char *formats[]={"PNG","JPEG","TIFF"};float width=0;
    for(unsigned format=0;format<3;format++){
        cp_clear(&canvas,0xff000000);CHECK(cp_dw_text_draw(w,&bitmap,&canvas,(cp_rect){20,20,180,120},glyphs[format],64,0xffffffff,true,&width));CHECK(cp_dw_text_private_family(w,bitmap.family));size_t red=0,green=0,blue=0;
        for(size_t i=0;i<400*200;i++){uint32_t p=pixels[i];unsigned r=p>>16&255,g=p>>8&255,b=p&255;if(r>100&&r>g*2&&r>b*2)red++;if(g>100&&g>r*2&&g>b*2)green++;if(b>100&&b>r*2&&b>g*2)blue++;}
        printf("Bitmap %s colors: red=%zu green=%zu blue=%zu width=%.2f\n",formats[format],red,green,blue,width);CHECK(red>100&&green>100&&blue>100);
    }
    /* Bitmap colors are not tinted by the foreground RGB. */
    uint32_t previous[400*200];cp_clear(&canvas,0xff000000);CHECK(cp_dw_text_draw(w,&bitmap,&canvas,(cp_rect){20,20,180,120},glyphs[0],48,0xffffffff,true,&width));memcpy(previous,pixels,sizeof previous);cp_clear(&canvas,0xff000000);CHECK(cp_dw_text_draw(w,&bitmap,&canvas,(cp_rect){20,20,180,120},glyphs[0],48,0xffff0000,true,&width));CHECK(!memcmp(previous,pixels,sizeof previous));
    /* A right-to-left bitmap run uses its right baseline origin and advances. */
    const char *rtl="א😀😀ב";cp_clear(&canvas,0xff000000);CHECK(cp_dw_text_draw(w,&bitmap,&canvas,(cp_rect){20,20,350,120},rtl,64,0xffffffff,true,&width));float x0=cp_dw_text_caret(w,&bitmap,&canvas,rtl,2,64,false),x1=cp_dw_text_caret(w,&bitmap,&canvas,rtl,10,64,true);int minx=400,maxx=-1;for(int y=0;y<200;y++)for(int x=0;x<400;x++){uint32_t p=pixels[y*400+x];if((p>>16&255)!=(p>>8&255)||(p>>8&255)!=(p&255)){if(x<minx)minx=x;if(x>maxx)maxx=x;}}CHECK(maxx>=minx);CHECK(minx>=20+(int)floorf(fminf(x0,x1))-1&&maxx<=20+(int)ceilf(fmaxf(x0,x1))+1);
    /* Best-fit strike scaling remains colored at non-strike ppem and DPI. */
    cp_canvas scaled=canvas;scaled.scale=1.5f;cp_clear(&canvas,0xff000000);CHECK(cp_dw_text_draw(w,&bitmap,&scaled,(cp_rect){10,10,180,100},glyphs[0],35,0xffffffff,true,&width));CHECK(count_colors()>100);
    cp_clear(&canvas,0xff112233);cp_irect old=cp_clip_push(&canvas,(cp_rect){35,55,18,24});CHECK(cp_dw_text_draw(w,&bitmap,&canvas,(cp_rect){20,20,180,120},glyphs[0],64,0x80ffffff,true,&width));cp_clip_pop(&canvas,old);bool painted=false;for(int y=0;y<200;y++)for(int x=0;x<400;x++)if(x<35||x>=53||y<55||y>=79)CHECK(pixels[y*400+x]==0xff112233);else if(pixels[y*400+x]!=0xff112233)painted=true;CHECK(painted);
    cp_layer layer={0};bitmap_layer_args args={w,bitmap,0x80ffffff};CHECK(cp_layer_render(&layer,96,96,1,bitmap_layer,&args));size_t translucent=0;for(size_t i=0;i<96*96;i++){uint32_t p=layer.pixels[i];unsigned a=p>>24;CHECK((p>>16&255)<=a&&(p>>8&255)<=a&&(p&255)<=a);if(a&&a<255)translucent++;}CHECK(translucent>100);cp_layer_dispose(&layer);
    cp_font_resource_destroy(resource);CHECK(cp_dw_text_draw(w,&font,&canvas,(cp_rect){0,0,400,40},"after bitmap unload",16,0xffffffff,true,&width));CHECK(!cp_dw_text_private_family(w,bitmap.family));
}
static void clipping_history(cp_dw_text *w){
    cp_dw_text *fresh=cp_dw_text_create();CHECK(fresh!=NULL);uint32_t *expected=malloc(sizeof pixels);CHECK(expected!=NULL);if(!fresh||!expected){cp_dw_text_destroy(fresh);free(expected);return;}
    for(int dpi=1;dpi<=2;dpi++){canvas.scale=(float)dpi;for(int y=-18;y<=18;y+=3){float advance=0;cp_clear(&canvas,0xff121923);CHECK(cp_dw_text_draw(w,&font,&canvas,(cp_rect){0,0,180,90},"MMMMM",96,0xffffffff,true,&advance));cp_clear(&canvas,0xff121923);cp_irect old=cp_clip_push(&canvas,(cp_rect){4,7,170,54});cp_rect r={8,(float)y,160,32};cp_dw_text_clear(fresh);CHECK(cp_dw_text_draw(fresh,&font,&canvas,r,"Raster crop history abc",17,0xffd0e0f0,true,&advance));memcpy(expected,pixels,sizeof pixels);cp_clear(&canvas,0xff121923);CHECK(cp_dw_text_draw(w,&font,&canvas,r,"Raster crop history abc",17,0xffd0e0f0,true,&advance));CHECK(!memcmp(expected,pixels,sizeof pixels));cp_clip_pop(&canvas,old);}}
    canvas.scale=1;free(expected);cp_dw_text_destroy(fresh);
}
/* Shape asymmetry is an independent orientation oracle: F has a wide upper
 * bar and L a wide lower foot. Pixel-equality history tests alone would let
 * the same vertically mirrored glyph pass on both sides. */
static void check_upright(const char *name,bool top_heavy){
    int top=200,bottom=-1,left=400,right=-1;
    for(int y=0;y<200;y++)for(int x=0;x<400;x++)if((pixels[y*400+x]&255)>16){if(y<top)top=y;if(y>bottom)bottom=y;if(x<left)left=x;if(x>right)right=x;}
    CHECK(bottom-top>12&&right-left>8);if(bottom<=top)return;
    unsigned long long upper=0,lower=0;int third=(bottom-top+1)/3;
    for(int y=top;y<top+third;y++)for(int x=left;x<=right;x++)upper+=pixels[y*400+x]&255;
    for(int y=bottom-third+1;y<=bottom;y++)for(int x=left;x<=right;x++)lower+=pixels[y*400+x]&255;
    printf("Upright %s dpi=%.1f: upper=%llu lower=%llu\n",name,canvas.scale,upper,lower);
    CHECK(top_heavy?upper>lower*3/2:lower>upper*3/2);
}
static void upright_outlines(cp_dw_text *w){
    float scales[]={1,1.5f,2};for(size_t i=0;i<sizeof scales/sizeof scales[0];i++){
        canvas.scale=scales[i];cp_dw_text_clear(w);float width=0;
        cp_clear(&canvas,0xff000000);CHECK(cp_dw_text_draw(w,&font,&canvas,(cp_rect){20,10,140,80},"F",48,0xffffffff,true,&width));check_upright("F",true);
        cp_clear(&canvas,0xff000000);CHECK(cp_dw_text_draw(w,&font,&canvas,(cp_rect){20,10,140,80},"L",48,0xffffffff,true,&width));check_upright("L",false);
    }canvas.scale=1;
}
int main(int argc,char **argv){cp_dw_text *w=cp_dw_text_create();CHECK(w!=NULL);if(!w)return 1;cp_canvas_init(&canvas,pixels,400,200,400,1);cp_clear(&canvas,0xff000000);
    float width=0;CHECK(cp_dw_text_draw(w,&font,&canvas,(cp_rect){10,10,360,80},"Hello",24,0xffffffff,false,&width)&&width>30);float measured=width;
    CHECK(cp_dw_text_draw(w,&font,&canvas,(cp_rect){10,10,360,80},"Hello",24,0xffffffff,true,&width)&&width==measured);size_t ink=0;for(size_t i=0;i<400*200;i++)if(pixels[i]!=0xff000000)ink++;CHECK(ink>100);
    cp_clear(&canvas,0xff000000);CHECK(cp_dw_text_draw(w,&font,&canvas,(cp_rect){10,10,240,40},"Color cache reuse",18,0xffffffff,true,&width));
    uint32_t *snap_white=malloc(sizeof pixels);CHECK(snap_white!=NULL);
    if(snap_white){
        memcpy(snap_white,pixels,sizeof pixels);
        cp_text_cache_stats before_color=cp_dw_text_stats(w);
        cp_clear(&canvas,0xff000000);CHECK(cp_dw_text_draw(w,&font,&canvas,(cp_rect){10,10,240,40},"Color cache reuse",18,0xff3b82f6,true,&width));
        CHECK(memcmp(snap_white,pixels,sizeof pixels)!=0&&count_colors()>20);
        cp_clear(&canvas,0xff000000);CHECK(cp_dw_text_draw(w,&font,&canvas,(cp_rect){10,10,240,40},"Color cache reuse",18,0x80ff5500,true,&width));
        cp_text_cache_stats after_color=cp_dw_text_stats(w);
        CHECK(after_color.misses==before_color.misses&&after_color.hits>=before_color.hits+2);
        CHECK(after_color.glyph_bytes<4*1024*1024);
        free(snap_white);
    }
    cp_clear(&canvas,0xff000000);CHECK(cp_dw_text_draw(w,&font,&canvas,(cp_rect){10,10,200,100},"😀 ❤️ 🦊",48,0xffffffff,true,&width));size_t colored=0;for(size_t i=0;i<400*200;i++){unsigned r=pixels[i]>>16&255,g=pixels[i]>>8&255,b=pixels[i]&255;if(r!=g||g!=b)colored++;}CHECK(colored>100);printf("DirectWrite colored pixels=%zu\n",colored);
    const char *latin="hello world";for(size_t i=0;i<=strlen(latin);i++){float x=cp_dw_text_caret(w,&font,&canvas,latin,i,24,true);bool before=false;size_t at=cp_dw_text_hit(w,&font,&canvas,latin,x,24,&before);CHECK(at==i);}
    const char *bidi="abc אבג xyz";float before=cp_dw_text_caret(w,&font,&canvas,bidi,4,24,true),after=cp_dw_text_caret(w,&font,&canvas,bidi,4,24,false);CHECK(fabsf(before-after)>5);cp_clear(&canvas,0xff000000);CHECK(cp_dw_text_selection(w,&font,&canvas,(cp_rect){0,0,400,40},bidi,4,10,24,0xff123456));
    cp_layer layer={0};CHECK(cp_layer_render(&layer,100,80,1,draw_layer,w));size_t alpha=0;for(int i=0;i<100*80;i++){uint32_t p=layer.pixels[i];unsigned a=p>>24;CHECK((p>>16&255)<=a&&(p>>8&255)<=a&&(p&255)<=a);if(a)alpha++;}CHECK(alpha>100&&alpha<8000);cp_layer_dispose(&layer);
    cp_text_cache_stats stats=cp_dw_text_stats(w);CHECK(stats.entries>0&&stats.hits>0&&stats.glyph_bytes>0&&stats.glyph_bytes<=8*1024*1024);
    for(int i=0;i<200;i++){char text[128];snprintf(text,sizeof text,"Native color text %d",i);CHECK(cp_dw_text_draw(w,&font,&canvas,(cp_rect){0,0,400,40},text,16,0xffffffff,true,&width));}stats=cp_dw_text_stats(w);CHECK(stats.entries<=128&&stats.units<=524288&&stats.glyph_bytes<=8*1024*1024);
    if(argc==2){FILE *f=fopen(argv[1],"rb");CHECK(f!=NULL);if(f){fseek(f,0,SEEK_END);long n=ftell(f);rewind(f);void *data=malloc((size_t)n);CHECK(data!=NULL);if(data){CHECK(fread(data,1,(size_t)n,f)==(size_t)n);cp_font_resource *resource=cp_font_resource_create(data,(size_t)n);CHECK(resource!=NULL);free(data);cp_font_desc arabic={"Noto Sans Arabic",400,false};CHECK(cp_dw_text_draw(w,&arabic,&canvas,(cp_rect){0,0,400,80},"سلام دنیا",32,0xffffffff,true,&width));CHECK(cp_dw_text_private_family(w,"Noto Sans Arabic"));cp_font_resource_destroy(resource);CHECK(cp_dw_text_draw(w,&font,&canvas,(cp_rect){0,0,400,40},"after private unload",16,0xffffffff,true,&width));CHECK(!cp_dw_text_private_family(w,"Noto Sans Arabic"));}fclose(f);}}
    if(argc>=2)bitmap_fixture(w,argv[1]);
    upright_outlines(w);clipping_history(w);cp_dw_text_clear(w);CHECK(cp_dw_text_stats(w).entries==0&&cp_dw_text_stats(w).glyph_bytes==0);cp_dw_text_destroy(w);native();printf("C DirectWrite color/geometry checks=%d failures=%d\n",checks,failures);return failures?1:0;
}
