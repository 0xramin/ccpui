/* Wallpaper fit/mapping and integer tinting adapted from CPUI wallpaper.rs/wall.rs. */
#include "c_port_wallpaper.h"
#include "c_port_scene.h"
#include <stdlib.h>
#include <string.h>
#include <math.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
static volatile LONG64 generation;
static uint64_t next_id(void){return (uint64_t)InterlockedIncrement64(&generation);}
#else
#include <stdatomic.h>
static atomic_uint_fast64_t generation;
static uint64_t next_id(void){return atomic_fetch_add(&generation,1)+1;}
#endif
struct cp_wallpaper {uint32_t *pixels,*xs,*ys;int width,height,canvas_width,canvas_height;float opacity,scale;cp_wall_fit fit;cp_irect span;uint64_t generation;};
static float low(float a,float b){return a<b?a:b;}static float high(float a,float b){return a>b?a:b;}
static float clamp(float x,float a,float b){return low(high(x,a),b);}
static unsigned div255(unsigned value){return (value+128+((value+128)>>8))>>8;}
cp_wallpaper *cp_wallpaper_create(int width,int height,const uint8_t *rgba,size_t bytes,float opacity,cp_wall_fit fit){
    if(width<1||height<1||!rgba||!isfinite(opacity)||fit<CP_WALL_FILL||fit>CP_WALL_TILE||(size_t)width>SIZE_MAX/4/(size_t)height)return NULL;
    size_t count=(size_t)width*height;if(bytes<count*4)return NULL;cp_wallpaper *w=calloc(1,sizeof *w);if(!w)return NULL;
    w->pixels=malloc(count*4);if(!w->pixels){free(w);return NULL;}w->width=width;w->height=height;w->opacity=clamp(opacity,0,1);w->fit=fit;w->generation=next_id();unsigned weight=(unsigned)(w->opacity*256);
    for(size_t i=0;i<count;i++){const uint8_t *p=rgba+i*4;unsigned a=weight*p[3]/255;w->pixels[i]=((p[0]*a>>8)<<16)|((p[1]*a>>8)<<8)|(p[2]*a>>8);}return w;
}
void cp_wallpaper_destroy(cp_wallpaper *w){if(w){free(w->pixels);free(w->xs);free(w->ys);free(w);}}
static void axis(uint32_t *map,int n,int size,double step,bool tile,int *start,int *end){
    double first=tile?0:((double)size-n*step)*0.5;
    for(int i=0;i<n;i++){double at=floor(first+(i+0.5)*step);if(tile){at=fmod(at,size);if(at<0)at+=size;}if(at<0)at=0;if(at>size-1)at=size-1;map[i]=(uint32_t)at;}
    if(tile){*start=0;*end=n;}else{double a=ceil((0-first)/step-0.5),b=ceil((size-first)/step-0.5);*start=(int)fmin(fmax(a,0),n);*end=(int)fmin(fmax(b,0),n);}
}
static bool map(cp_wallpaper *w,const cp_canvas *c){
    if(w->canvas_width==c->width&&w->canvas_height==c->height&&w->scale==c->scale)return true;
    uint32_t *xs=malloc((size_t)c->width*4),*ys=malloc((size_t)c->height*4);if(!xs||!ys){free(xs);free(ys);return false;}
    double fx=(double)w->width/c->width,fy=(double)w->height/c->height,sx=fx,sy=fy;
    if(w->fit==CP_WALL_FILL)sx=sy=fmin(fx,fy);else if(w->fit==CP_WALL_FIT)sx=sy=fmax(fx,fy);else if(w->fit==CP_WALL_TILE)sx=sy=1/fmax(c->scale,0.1);
    cp_irect span;axis(xs,c->width,w->width,sx,w->fit==CP_WALL_TILE,&span.x0,&span.x1);axis(ys,c->height,w->height,sy,w->fit==CP_WALL_TILE,&span.y0,&span.y1);
    free(w->xs);free(w->ys);w->xs=xs;w->ys=ys;w->span=span;w->scale=c->scale;w->canvas_width=c->width;w->canvas_height=c->height;return true;
}
typedef struct {cp_rect rect;float radius;uint32_t surface;uint64_t generation;} wall_command;
static void replay(cp_canvas *c,void *user,const void *payload,size_t bytes){(void)bytes;const wall_command *d=payload;cp_wallpaper_surface(c,user,d->rect,d->radius,d->surface);}
bool cp_wallpaper_surface(cp_canvas *c,cp_wallpaper *w,cp_rect rect,float radius,uint32_t color){
    if(!c||!c->pixels||c->width<1||c->height<1||c->stride<c->width||!isfinite(c->scale)||c->scale<=0||!w||!isfinite(rect.x)||!isfinite(rect.y)||!isfinite(rect.w)||!isfinite(rect.h)||rect.w<=0||rect.h<=0||!isfinite(radius))return false;
    float coords[]={rect.x*c->scale,rect.y*c->scale,(rect.x+rect.w)*c->scale,(rect.y+rect.h)*c->scale};for(int i=0;i<4;i++)if(!isfinite(coords[i])||fabs(coords[i])>16777216)return false;
    if(!map(w,c))return false;cp_irect a={(int)roundf(coords[0]),(int)roundf(coords[1]),(int)roundf(coords[2]),(int)roundf(coords[3])};
    wall_command d;memset(&d,0,sizeof d);d.rect=rect;d.radius=radius;d.surface=color;d.generation=w->generation;
    if(cp_scene_record(c,replay,w,a,radius<=0,&d,sizeof d,NULL,0))return true;
    float hw=(a.x1-a.x0)*0.5f,hh=(a.y1-a.y0)*0.5f,r=clamp(radius*c->scale,0,low(hw,hh)),cx=a.x0+hw,cy=a.y0+hh;uint32_t tint=0xff000000;
    for(unsigned shift=0;shift<=16;shift+=8)tint|=(uint32_t)roundf((((color>>shift)&255)/255.0f)*(1-w->opacity)*255)<<shift;
    int x0=a.x0>c->clip.x0?a.x0:c->clip.x0,y0=a.y0>c->clip.y0?a.y0:c->clip.y0,x1=a.x1<c->clip.x1?a.x1:c->clip.x1,y1=a.y1<c->clip.y1?a.y1:c->clip.y1;
    for(int y=y0;y<y1;y++)for(int x=x0;x<x1;x++){
        uint32_t pixel=(x>=w->span.x0&&x<w->span.x1&&y>=w->span.y0&&y<w->span.y1)?w->pixels[(size_t)w->ys[y]*w->width+w->xs[x]]+tint:color|0xff000000;
        unsigned coverage=255;if(r>0.5f){float qx=fabsf(x+0.5f-cx)-(hw-r),qy=fabsf(y+0.5f-cy)-(hh-r);float dist=sqrtf(high(qx,0)*high(qx,0)+high(qy,0)*high(qy,0))+low(high(qx,qy),0)-r;coverage=(unsigned)(clamp(0.5f-dist,0,1)*255);}
        uint32_t *target=c->pixels+(size_t)y*c->stride+x,out=0xff000000;for(unsigned shift=0;shift<=16;shift+=8)out|=div255(((*target>>shift)&255)*(255-coverage)+((pixel>>shift)&255)*coverage)<<shift;*target=out;
    }return true;
}
