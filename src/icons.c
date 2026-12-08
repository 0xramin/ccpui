#include "c_port_draw.h"
#include <string.h>
#include <math.h>
#include <stdio.h>
#include <stdarg.h>
#include <float.h>
extern const cp_icon cp_all_icons[];
extern const size_t cp_all_icons_count;
size_t cp_icon_count(void){return cp_all_icons_count;}
const cp_icon *cp_icon_at(size_t i){return i<cp_all_icons_count?&cp_all_icons[i]:NULL;}
const cp_icon *cp_icon_find(const char *name){
    if(!name)return NULL;for(size_t i=0;i<cp_all_icons_count;i++)if(strcmp(name,cp_all_icons[i].name)==0)return cp_all_icons+i;return NULL;
}
bool cp_icon_draw(cp_canvas *c,const cp_icon *icon,cp_rect r,uint32_t color){
    if(!icon||icon->count>40||!isfinite(r.x)||!isfinite(r.y)||!isfinite(r.w)||!isfinite(r.h)||r.w<=0||r.h<=0)return false;
    float side=r.w<r.h?r.w:r.h,scale=side/24,x=r.x+(r.w-side)*0.5f,y=r.y+(r.h-side)*0.5f;
    cp_stroke shapes[40];
    for(size_t i=0;i<icon->count;i++){
        cp_stroke s=icon->shapes[i];s.x=x+s.x*scale;s.y=y+s.y*scale;
        if(s.kind==CP_STROKE_LINE){s.a=x+s.a*scale;s.b=y+s.b*scale;}else s.a*=scale;
        shapes[i]=s;
    }
    return cp_stroke_draw(c,shapes,icon->count,2*scale,color);
}
typedef struct {float at,len;} icon_stem;
static float icon_stem_blur(const icon_stem *stems,size_t n,float unit,float width,float by){
    float sum=0.0f,half=width*0.5f;
    for(size_t i=0;i<n;i++){
        float c=stems[i].at*unit+by;
        float e0=c-half,e1=c+half;
        float p0=(e0-floorf(e0))*(ceilf(e0)-e0);
        float p1=(e1-floorf(e1))*(ceilf(e1)-e1);
        sum+=stems[i].len*(p0+p1);
    }
    return sum;
}
static void icon_stem_place(const icon_stem *stems,size_t n,float unit,float width,float room_low,float room_high,float *out_by,float *out_blur){
    float best_by=0.0f,best_blur=icon_stem_blur(stems,n,unit,width,0.0f),half=width*0.5f;
    for(size_t i=0;i<n;i++){
        float center=stems[i].at*unit;
        for(int e=0;e<2;e++){
            float edge=e?(center+half):(center-half);
            float by=roundf(edge)-edge;
            if(by<room_low||by>room_high)continue;
            float blurred=icon_stem_blur(stems,n,unit,width,by);
            bool nearer=(blurred<best_blur+1e-3f)&&(fabsf(by)<fabsf(best_by));
            if(blurred<best_blur-1e-3f||nearer){best_by=by;best_blur=blurred;}
        }
    }
    *out_by=best_by;*out_blur=best_blur;
}
static void icon_fit(const cp_icon *icon,float side,float *out_size,float *out_x,float *out_y){
    icon_stem across[40],down[40],dots_x[40],dots_y[40];
    size_t across_n=0,down_n=0,dots_x_n=0,dots_y_n=0;
    float min_x=FLT_MAX,max_x=-FLT_MAX,min_y=FLT_MAX,max_y=-FLT_MAX;
    for(size_t i=0;i<icon->count;i++){
        cp_stroke s=icon->shapes[i];
        if(s.kind==CP_STROKE_LINE){
            if(s.x<min_x)min_x=s.x;if(s.x>max_x)max_x=s.x;
            if(s.a<min_x)min_x=s.a;if(s.a>max_x)max_x=s.a;
            if(s.y<min_y)min_y=s.y;if(s.y>max_y)max_y=s.y;
            if(s.b<min_y)min_y=s.b;if(s.b>max_y)max_y=s.b;
            if(s.x==s.a&&across_n<40)across[across_n++]=(icon_stem){s.x,fabsf(s.b-s.y)};
            if(s.y==s.b&&down_n<40)down[down_n++]=(icon_stem){s.y,fabsf(s.a-s.x)};
        }else if(s.kind==CP_STROKE_CIRCLE&&(2.0f+2.0f*s.a)*side<=1.5f*24.0f){
            if(s.x<min_x)min_x=s.x;if(s.x>max_x)max_x=s.x;
            if(s.y<min_y)min_y=s.y;if(s.y>max_y)max_y=s.y;
            if(dots_x_n<40)dots_x[dots_x_n++]=(icon_stem){s.x,1.0f};
            if(dots_y_n<40)dots_y[dots_y_n++]=(icon_stem){s.y,1.0f};
        }else{
            float x0=s.x-s.a,x1=s.x+s.a,y0=s.y-s.a,y1=s.y+s.a;
            if(x0<min_x)min_x=x0;if(x1>max_x)max_x=x1;
            if(y0<min_y)min_y=y0;if(y1>max_y)max_y=y1;
        }
    }
    if(min_x>max_x||min_y>max_y){*out_size=1.0f;*out_x=0.0f;*out_y=0.0f;return;}
    const icon_stem *stems_x=across,*stems_y=down;
    size_t len_x=across_n,len_y=down_n;
    float base_w=2.0f*side/24.0f,wx=base_w,wy=base_w;
    if(!len_x&&dots_x_n>0){stems_x=dots_x;len_x=dots_x_n;wx=1.0f;}
    if(!len_y&&dots_y_n>0){stems_y=dots_y;len_y=dots_y_n;wy=1.0f;}
    static const float sizes[5]={1.0f,0.99f,1.01f,0.98f,1.02f};
    float best_size=1.0f,best_x=0.0f,best_y=0.0f,best_blur=FLT_MAX;
    for(size_t si=0;si<5;si++){
        float sz=sizes[si];
        if(fabsf(sz-1.0f)*side>1.0f)continue;
        float unit=sz*side/24.0f,inset=(1.0f-sz)*side*0.5f;
        icon_stem moved_x[40],moved_y[40];
        for(size_t i=0;i<len_x;i++)moved_x[i]=(icon_stem){stems_x[i].at+inset/unit,stems_x[i].len};
        for(size_t i=0;i<len_y;i++)moved_y[i]=(icon_stem){stems_y[i].at+inset/unit,stems_y[i].len};
        float low_x=-((min_x-1.0f)*unit+inset),high_x=side-((max_x+1.0f)*unit+inset);
        float low_y=-((min_y-1.0f)*unit+inset),high_y=side-((max_y+1.0f)*unit+inset);
        float dx=0.0f,dy=0.0f,bx=0.0f,by=0.0f;
        icon_stem_place(moved_x,len_x,unit,wx,low_x<0.0f?low_x:0.0f,high_x>0.0f?high_x:0.0f,&dx,&bx);
        icon_stem_place(moved_y,len_y,unit,wy,low_y<0.0f?low_y:0.0f,high_y>0.0f?high_y:0.0f,&dy,&by);
        float total_blur=bx+by;
        if(total_blur<best_blur*0.9f){best_size=sz;best_x=dx+inset;best_y=dy+inset;best_blur=total_blur;}
    }
    *out_size=best_size;*out_x=best_x;*out_y=best_y;
}
bool cp_icon_draw_snapped(cp_canvas *c,const cp_icon *icon,cp_rect r,uint32_t color){
    if(!c||!icon||icon->count>40||!isfinite(r.x)||!isfinite(r.y)||!isfinite(r.w)||!isfinite(r.h)||r.w<=0||r.h<=0||!(c->scale>0.0f))return false;
    float side=r.w<r.h?r.w:r.h,scale=c->scale;
    float rx=r.x+(r.w-side)*0.5f,ry=r.y+(r.h-side)*0.5f;
    float sx=floorf(rx*scale+0.5f)/scale,sy=floorf(ry*scale+0.5f)/scale;
    float size=1.0f,ox=0.0f,oy=0.0f;
    icon_fit(icon,side*scale,&size,&ox,&oy);
    float unit=size*side/24.0f,x=sx+ox/scale,y=sy+oy/scale;
    cp_stroke shapes[40];
    for(size_t i=0;i<icon->count;i++){
        cp_stroke s=icon->shapes[i];s.x=x+s.x*unit;s.y=y+s.y*unit;
        if(s.kind==CP_STROKE_LINE){s.a=x+s.a*unit;s.b=y+s.b*unit;}else s.a*=unit;
        shapes[i]=s;
    }
    return cp_stroke_draw(c,shapes,icon->count,2.0f*side/24.0f,color);
}
static bool append(char *buf,size_t cap,size_t *at,const char *format,...){
    if(*at>=cap)return false;va_list args;va_start(args,format);
    int n=vsnprintf(buf+*at,cap-*at,format,args);va_end(args);
    if(n<0||(size_t)n>=cap-*at)return false;*at+=(size_t)n;return true;
}
size_t cp_icon_svg(const cp_icon *icon,char *destination,size_t capacity){
    if(!icon||icon->count>40)return 0;char buf[16384];size_t at=0;
    if(!append(buf,sizeof buf,&at,"<svg xmlns=\"http://www.w3.org/2000/svg\" width=\"24\" height=\"24\" viewBox=\"0 0 24 24\" fill=\"none\" stroke=\"currentColor\" stroke-width=\"2\" stroke-linecap=\"round\" stroke-linejoin=\"round\">"))return 0;
    for(size_t i=0;i<icon->count;i++){
        cp_stroke s=icon->shapes[i];bool ok;
        if(s.kind==CP_STROKE_LINE)ok=append(buf,sizeof buf,&at,"<line x1=\"%.7g\" y1=\"%.7g\" x2=\"%.7g\" y2=\"%.7g\"/>",s.x,s.y,s.a,s.b);
        else if(s.kind==CP_STROKE_CIRCLE)ok=append(buf,sizeof buf,&at,"<circle cx=\"%.7g\" cy=\"%.7g\" r=\"%.7g\"/>",s.x,s.y,s.a);
        else ok=append(buf,sizeof buf,&at,"<path d=\"M%.7g %.7gA%.7g %.7g 0 %d 1 %.7g %.7g\"/>",s.x+s.a*cosf(s.b),s.y+s.a*sinf(s.b),s.a,s.a,s.c-s.b>3.141592653589793f,s.x+s.a*cosf(s.c),s.y+s.a*sinf(s.c));
        if(!ok)return 0;
    }
    if(!append(buf,sizeof buf,&at,"</svg>"))return 0;
    if(destination&&capacity>at)memcpy(destination,buf,at+1);return at+1;
}
