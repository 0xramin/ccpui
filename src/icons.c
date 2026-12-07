#include "c_port_draw.h"
#include <string.h>
#include <math.h>
#include <stdio.h>
#include <stdarg.h>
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
