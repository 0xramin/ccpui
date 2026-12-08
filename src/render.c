/* C adaptation of CPUI canvas integer blending/rounded rectangles.
 * Original: Copyright 2026 Chenyme and DEEIX AI. Apache-2.0.
 * Changes: standalone C11 API, validation and image/line/circle primitives.
 */
#include "c_port.h"
#include "c_port_draw.h"
#include "c_port_scene.h"
#include <math.h>
#include <limits.h>
#include <string.h>
#include <stdlib.h>
static float minf(float a,float b){return a<b?a:b;}
static float maxf(float a,float b){return a>b?a:b;}
static float clamp(float x,float a,float b){return minf(maxf(x,a),b);}
static int mini(int a,int b){return a<b?a:b;}
static int maxi(int a,int b){return a>b?a:b;}
static uint32_t div255(uint32_t x){return (x+128+((x+128)>>8))>>8;}
static uint32_t mix(uint32_t d,uint32_t s,uint32_t a){
    uint32_t da=255-a,rb=(s&0x00ff00ff)*a+(d&0x00ff00ff)*da+0x00800080;
    rb=((rb+((rb>>8)&0x00ff00ff))>>8)&0x00ff00ff;
    uint32_t g=div255(((s>>8)&255)*a+((d>>8)&255)*da);
    return 0xff000000|rb|(g<<8);
}
static uint32_t blend(uint32_t d,uint32_t s,uint32_t coverage){
    uint32_t a=div255((s>>24)*coverage);
    if(!a)return d;
    return a>=255?s|0xff000000:mix(d,s,a);
}
static bool rect_valid(cp_rect r){
    return isfinite(r.x)&&isfinite(r.y)&&isfinite(r.w)&&isfinite(r.h)&&isfinite(r.x+r.w)&&isfinite(r.y+r.h)&&r.w>0&&r.h>0;
}
/* Keep integer differences and float-to-int conversions in a defined range. */
static int pixel(float p){return (int)clamp(roundf(p),-16777216.0f,16777216.0f);}
static cp_irect area(cp_canvas *c,cp_rect r){
    cp_irect a={pixel(r.x*c->scale),pixel(r.y*c->scale),pixel((r.x+r.w)*c->scale),pixel((r.y+r.h)*c->scale)};return a;
}
static cp_irect intersect(cp_irect a,cp_irect b){
    cp_irect v={maxi(a.x0,b.x0),maxi(a.y0,b.y0),mini(a.x1,b.x1),mini(a.y1,b.y1)};return v;
}
bool cp_canvas_init(cp_canvas *c,uint32_t *p,int w,int h,int stride,float scale){
    if(!c||!p||w<1||h<1||stride<w||!isfinite(scale)||scale<=0||
       (size_t)h>SIZE_MAX/sizeof(uint32_t)/(size_t)stride)return false;
    *c=(cp_canvas){p,w,h,stride,scale,{0,0,w,h},NULL,0,0};return true;
}
typedef enum {DRAW_CLEAR,DRAW_RECT,DRAW_ROUND,DRAW_LINE,DRAW_IMAGE,DRAW_STROKE,DRAW_POLYGON,DRAW_SHADOW,DRAW_CORNERS,DRAW_CHECKER,DRAW_GRADIENT,DRAW_BORDER_STYLED} draw_kind;
typedef struct {draw_kind kind;cp_rect rect;cp_point a,b;float params[4];uint32_t color,second;int width,height,stride;size_t count;} draw_command;

static bool scroll_rect_equal(cp_rect a,cp_rect b,int dx,int dy,float scale){cp_canvas c={0};c.scale=scale;cp_irect x=area(&c,a),y=area(&c,b);return abs(x.x0)<=1048576&&abs(x.y0)<=1048576&&abs(x.x1)<=1048576&&abs(x.y1)<=1048576&&y.x0==x.x0+dx&&y.y0==x.y0+dy&&y.x1==x.x1+dx&&y.y1==x.y1+dy;}
static bool scroll_point_equal(cp_point a,cp_point b,int dx,int dy,float scale){
    float ax=a.x*scale,ay=a.y*scale,bx=b.x*scale,by=b.y*scale;
    return isfinite(ax)&&isfinite(ay)&&fabsf(ax)<=1048576&&fabsf(ay)<=1048576&&(double)bx-(double)ax==dx&&(double)by-(double)ay==dy;
}
static bool draw_shift_equal(const void *old,size_t old_bytes,const void *now,size_t bytes,int dx,int dy,float scale,cp_irect overlap){(void)overlap;if(old_bytes!=bytes||bytes<sizeof(draw_command))return false;draw_command a=*(const draw_command *)old,b=*(const draw_command *)now;if(a.kind!=b.kind)return false;
 const unsigned char *ae=(const unsigned char *)old+sizeof a,*be=(const unsigned char *)now+sizeof b;size_t extra=bytes-sizeof a;bool geometry=false;
 switch(a.kind){case DRAW_CLEAR:break;case DRAW_RECT:case DRAW_ROUND:case DRAW_IMAGE:case DRAW_SHADOW:case DRAW_CORNERS:case DRAW_CHECKER:if(!scroll_rect_equal(a.rect,b.rect,dx,dy,scale))return false;a.rect=b.rect=(cp_rect){0};break;
 case DRAW_LINE:if(!scroll_point_equal(a.a,b.a,dx,dy,scale)||!scroll_point_equal(a.b,b.b,dx,dy,scale))return false;a.a=a.b=b.a=b.b=(cp_point){0};break;
 case DRAW_GRADIENT:if(!scroll_rect_equal(a.rect,b.rect,dx,dy,scale)||!scroll_point_equal(a.a,b.a,dx,dy,scale)||!scroll_point_equal(a.b,b.b,dx,dy,scale))return false;a.rect=b.rect=(cp_rect){0};a.a=a.b=b.a=b.b=(cp_point){0};break;
 case DRAW_BORDER_STYLED:if(!scroll_rect_equal(a.rect,b.rect,dx,dy,scale))return false;a.rect=b.rect=(cp_rect){0};break;
 case DRAW_POLYGON:if(a.count>extra/sizeof(cp_point)||b.count!=a.count)return false;for(size_t i=0;i<a.count;i++){cp_point x,y;memcpy(&x,ae+i*sizeof x,sizeof x);memcpy(&y,be+i*sizeof y,sizeof y);if(!scroll_point_equal(x,y,dx,dy,scale))return false;}geometry=true;break;
 case DRAW_STROKE:if(a.count>extra/sizeof(cp_stroke)||b.count!=a.count)return false;for(size_t i=0;i<a.count;i++){cp_stroke x,y;memcpy(&x,ae+i*sizeof x,sizeof x);memcpy(&y,be+i*sizeof y,sizeof y);if(x.kind!=y.kind||!scroll_point_equal((cp_point){x.x,x.y},(cp_point){y.x,y.y},dx,dy,scale))return false;x.x=y.x=x.y=y.y=0;if(x.kind==CP_STROKE_LINE){if(!scroll_point_equal((cp_point){x.a,x.b},(cp_point){y.a,y.b},dx,dy,scale))return false;x.a=y.a=x.b=y.b=0;}if(memcmp(&x,&y,sizeof x))return false;}geometry=true;break;
 default:return false;}
 return !memcmp(&a,&b,sizeof a)&&(geometry||!memcmp(ae,be,extra));}
static bool draw_uniform(const void *data,size_t bytes,float scale,cp_irect tested,uint32_t *color){if(bytes<sizeof(draw_command))return false;const draw_command *d=data;if(d->kind==DRAW_CLEAR){*color=d->color|0xff000000;return true;}if((d->kind!=DRAW_RECT&&d->kind!=DRAW_ROUND)||(d->color>>24)!=255)return false;cp_canvas c={0};c.scale=scale;cp_irect a=area(&c,d->rect);if(d->kind==DRAW_ROUND){float radius=0;for(unsigned i=0;i<4;i++)if(d->params[i]>radius)radius=d->params[i];int margin=(int)ceilf(fmaxf(radius*scale,0))+1;a.x0+=margin;a.y0+=margin;a.x1-=margin;a.y1-=margin;}if(a.x0>tested.x0||a.y0>tested.y0||a.x1<tested.x1||a.y1<tested.y1)return false;*color=d->color;return true;}
static void replay_draw(cp_canvas *c,void *user,const void *payload,size_t bytes){
    (void)user;(void)bytes;const draw_command *d=payload;const void *extra=(const unsigned char *)payload+sizeof *d;
    switch(d->kind){
    case DRAW_CLEAR:for(int y=c->clip.y0;y<c->clip.y1;y++)for(int x=c->clip.x0;x<c->clip.x1;x++)c->pixels[(size_t)(y-c->origin_y)*c->stride+(size_t)(x-c->origin_x)]=d->color|0xff000000;break;
    case DRAW_RECT:cp_fill_rect(c,d->rect,d->color);break;
    case DRAW_ROUND:cp_round_rect(c,d->rect,d->params,d->color);break;
    case DRAW_LINE:cp_line(c,d->a,d->b,d->params[0],d->color);break;
    case DRAW_IMAGE:cp_image(c,d->rect,extra,d->width,d->height,d->stride,d->params[0]);break;
    case DRAW_STROKE:cp_stroke_draw(c,extra,d->count,d->params[0],d->color);break;
    case DRAW_POLYGON:cp_polygon(c,extra,d->count,d->color);break;
    case DRAW_SHADOW:cp_shadow(c,d->rect,d->params[0],d->params[1],d->color);break;
    case DRAW_CORNERS:cp_round_corners(c,d->rect,d->params[0],d->color);break;
    case DRAW_CHECKER:cp_checker(c,d->rect,d->params[0],d->color,d->second);break;
    case DRAW_GRADIENT:{cp_gradient g={(cp_gradient_kind)d->width,d->a,d->b,extra,d->count};cp_fill_gradient(c,d->rect,d->params,&g);break;}
    case DRAW_BORDER_STYLED:cp_border_styled(c,d->rect,d->params,d->a.x,d->color,(cp_border_style)d->width,d->a.y,d->b.x);break;
    }
}
static bool record_draw(cp_canvas *c,const draw_command *d,cp_irect bounds,bool opaque,const void *extra,size_t bytes){return cp_scene_record_builtin(c,replay_draw,NULL,bounds,opaque,d,sizeof *d,extra,bytes,draw_shift_equal,draw_uniform);}
typedef struct {int x,y,width,height,stride;uint32_t color;} mask_command;

static bool mask_shift_equal(const void *old,size_t old_bytes,const void *now,size_t bytes,int dx,int dy,float scale,cp_irect overlap){(void)scale;if(old_bytes<sizeof(mask_command)||bytes<sizeof(mask_command))return false;const mask_command *a=old,*b=now;if(a->color!=b->color)return false;const uint8_t *ap=(const uint8_t *)old+sizeof *a,*bp=(const uint8_t *)now+sizeof *b;for(int y=overlap.y0;y<overlap.y1;y++)for(int x=overlap.x0;x<overlap.x1;x++){int ax=x-dx-a->x,ay=y-dy-a->y,bx=x-b->x,by=y-b->y;if(ax<0||ax>=a->width||ay<0||ay>=a->height||bx<0||bx>=b->width||by<0||by>=b->height)return false;size_t ai=(size_t)ay*a->stride+ax,bi=(size_t)by*b->stride+bx;if(ai>=old_bytes-sizeof *a||bi>=bytes-sizeof *b||ap[ai]!=bp[bi])return false;}return true;}
static void replay_mask(cp_canvas *c,void *user,const void *payload,size_t bytes){(void)user;(void)bytes;const mask_command *d=payload;cp_mask(c,d->x,d->y,d->width,d->height,(const uint8_t *)payload+sizeof *d,d->stride,d->color);}
bool cp_mask(cp_canvas *c,int x,int y,int width,int height,const uint8_t *mask,int stride,uint32_t color){
    if(!c||!mask||width<1||height<1||stride<width||(int64_t)x+width>INT_MAX||(int64_t)y+height>INT_MAX||(size_t)height>SIZE_MAX/(size_t)stride)return false;
    cp_irect v=intersect((cp_irect){x,y,x+width,y+height},c->clip);
    if(c->recorder){mask_command d;memset(&d,0,sizeof d);d.x=x;d.y=y;d.width=width;d.height=height;d.stride=stride;d.color=color;cp_scene_record_builtin(c,replay_mask,NULL,v,false,&d,sizeof d,mask,(size_t)(height-1)*stride+width,mask_shift_equal,NULL);return true;}
    for(int row=v.y0;row<v.y1;row++)for(int col=v.x0;col<v.x1;col++){uint32_t *p=c->pixels+(size_t)(row-c->origin_y)*c->stride+(size_t)(col-c->origin_x);*p=blend(*p,color,mask[(size_t)(row-y)*stride+(col-x)]);}return true;
}
void cp_clear(cp_canvas *c,uint32_t color){
    if(c->recorder){draw_command d;memset(&d,0,sizeof d);d.kind=DRAW_CLEAR;d.color=color;cp_irect clip=c->clip;c->clip=(cp_irect){0,0,c->width,c->height};record_draw(c,&d,c->clip,true,NULL,0);c->clip=clip;return;}
    for(int y=0;y<c->height;y++)for(int x=0;x<c->width;x++)c->pixels[(size_t)y*c->stride+x]=color|0xff000000;
}
cp_irect cp_clip_push(cp_canvas *c,cp_rect r){
    cp_irect old=c->clip;
    cp_irect outer={pixel(floorf(r.x*c->scale)),pixel(floorf(r.y*c->scale)),pixel(ceilf((r.x+r.w)*c->scale)),pixel(ceilf((r.y+r.h)*c->scale))};
    c->clip=rect_valid(r)?intersect(old,outer):(cp_irect){0,0,0,0};return old;
}
void cp_clip_pop(cp_canvas *c,cp_irect old){
    c->clip=intersect(old,(cp_irect){c->origin_x,c->origin_y,c->width,c->height});
}
void cp_fill_rect(cp_canvas *c,cp_rect r,uint32_t color){
    if(!rect_valid(r)||!(color>>24))return;
    cp_irect v=intersect(area(c,r),c->clip);
    if(c->recorder){draw_command d;memset(&d,0,sizeof d);d.kind=DRAW_RECT;d.rect=r;d.color=color;record_draw(c,&d,v,color>>24==255,NULL,0);return;}
    for(int y=v.y0;y<v.y1;y++){
        uint32_t *row=c->pixels+(size_t)(y-c->origin_y)*c->stride;
        if(color>>24==255)for(int x=v.x0;x<v.x1;x++)row[x-c->origin_x]=color;
        else for(int x=v.x0;x<v.x1;x++)row[x-c->origin_x]=mix(row[x-c->origin_x],color,color>>24);
    }
}
void cp_round_rect(cp_canvas *c,cp_rect rect,const float rr[4],uint32_t color){
    if(!rect_valid(rect)||!rr||!(color>>24))return;
    cp_irect a=area(c,rect),v=intersect(a,c->clip);
    if(c->recorder){draw_command d;memset(&d,0,sizeof d);d.kind=DRAW_ROUND;d.rect=rect;d.color=color;memcpy(d.params,rr,sizeof d.params);record_draw(c,&d,v,false,NULL,0);return;}
    float hw=(a.x1-a.x0)*0.5f,hh=(a.y1-a.y0)*0.5f,limit=minf(hw,hh),rs[4];
    float largest=0;
    for(int i=0;i<4;i++){rs[i]=isfinite(rr[i])?clamp(rr[i]*c->scale,0,limit):0;largest=maxf(largest,rs[i]);}
    if(largest<=0.5f){cp_fill_rect(c,rect,color);return;}
    float cx=a.x0+hw,cy=a.y0+hh;int rmax=(int)ceilf(largest);
    for(int y=v.y0;y<v.y1;y++){
        int solid0=(y>=a.y0+rmax&&y<a.y1-rmax)?INT_MIN:a.x0+rmax;
        int solid1=(y>=a.y0+rmax&&y<a.y1-rmax)?INT_MAX:a.x1-rmax;
        int mid0=maxi(v.x0,mini(solid0,v.x1)),mid1=maxi(mid0,mini(solid1,v.x1));
        uint32_t *row=c->pixels+(size_t)(y-c->origin_y)*c->stride;
        for(int x=mid0;x<mid1;x++)row[x-c->origin_x]=color>>24==255?color:mix(row[x-c->origin_x],color,color>>24);
        for(int side=0;side<2;side++){
            int begin=side?mid1:v.x0,end=side?v.x1:mid0;
            for(int x=begin;x<end;x++){
                float px=x+0.5f,py=y+0.5f;
                int ri=py<cy?(px<cx?0:1):(px<cx?3:2);float r=rs[ri];
                float qx=fabsf(px-cx)-(hw-r),qy=fabsf(py-cy)-(hh-r);
                float ox=maxf(qx,0),oy=maxf(qy,0);
                float d=sqrtf(ox*ox+oy*oy)+minf(maxf(qx,qy),0)-r;
                uint32_t cov=(uint32_t)(clamp(0.5f-d,0,1)*255.0f);
                if(cov)row[x-c->origin_x]=blend(row[x-c->origin_x],color,cov);
            }
        }
    }
}
void cp_rounded(cp_canvas *c,cp_rect r,float radius,uint32_t color){
    float rr[4]={radius,radius,radius,radius};cp_round_rect(c,r,rr,color);
}
void cp_line(cp_canvas *c,cp_point p,cp_point q,float width,uint32_t color){
    if(!isfinite(p.x)||!isfinite(p.y)||!isfinite(q.x)||!isfinite(q.y)||!isfinite(width)||width<=0)return;
    float s=c->scale,ax=p.x*s,ay=p.y*s,bx=q.x*s,by=q.y*s,half=width*s*0.5f;
    if(!isfinite(ax)||!isfinite(ay)||!isfinite(bx)||!isfinite(by)||!isfinite(half))return;
    cp_rect bounds={(minf(ax,bx)-half-1)/s,(minf(ay,by)-half-1)/s,(fabsf(bx-ax)+2*half+2)/s,(fabsf(by-ay)+2*half+2)/s};
    cp_irect v=intersect(area(c,bounds),c->clip);
    if(c->recorder){draw_command d;memset(&d,0,sizeof d);d.kind=DRAW_LINE;d.a=p;d.b=q;d.params[0]=width;d.color=color;record_draw(c,&d,v,false,NULL,0);return;}
    float dx=bx-ax,dy=by-ay,l2=dx*dx+dy*dy;
    for(int y=v.y0;y<v.y1;y++)for(int x=v.x0;x<v.x1;x++){
        float px=x+0.5f-ax,py=y+0.5f-ay,t=l2>0?clamp((px*dx+py*dy)/l2,0,1):0;
        float ex=px-t*dx,ey=py-t*dy,d=sqrtf(ex*ex+ey*ey);
        uint32_t cov=(uint32_t)(clamp(half+0.5f-d,0,1)*255);
        size_t i=(size_t)(y-c->origin_y)*c->stride+(size_t)(x-c->origin_x);c->pixels[i]=blend(c->pixels[i],color,cov);
    }
}
void cp_circle(cp_canvas *c,cp_point p,float radius,uint32_t color){
    cp_line(c,p,p,2*radius,color);
}
void cp_image(cp_canvas *c,cp_rect r,const uint8_t *rgba,int w,int h,int stride,float opacity){
    if(!rect_valid(r)||!rgba||w<1||h<1||w>INT_MAX/4||stride<w*4||!isfinite(opacity)||opacity<=0||
       (size_t)h>SIZE_MAX/(size_t)stride)return;
    cp_irect a=area(c,r),v=intersect(a,c->clip);if(a.x1<=a.x0||a.y1<=a.y0)return;
    if(c->recorder){draw_command d;memset(&d,0,sizeof d);d.kind=DRAW_IMAGE;d.rect=r;d.width=w;d.height=h;d.stride=stride;d.params[0]=opacity;record_draw(c,&d,v,false,rgba,(size_t)(h-1)*stride+(size_t)w*4);return;}
    uint32_t alpha=(uint32_t)(clamp(opacity,0,1)*255);
    uint64_t span=(uint64_t)(a.x1-a.x0);
    uint64_t step=(((uint64_t)w<<32)+span-1)/span;
    for(int y=v.y0;y<v.y1;y++)for(int x=v.x0;x<v.x1;x++){
        uint64_t source=((uint64_t)(x-a.x0)*step)>>32;
        int sx=(int)(source>=(uint64_t)w?w-1:source),sy=(int)((int64_t)(y-a.y0)*h/(a.y1-a.y0));
        const uint8_t *p=rgba+(size_t)sy*stride+(size_t)sx*4;
        uint32_t color=((uint32_t)p[3]<<24)|((uint32_t)p[0]<<16)|((uint32_t)p[1]<<8)|p[2];
        size_t i=(size_t)(y-c->origin_y)*c->stride+(size_t)(x-c->origin_x);c->pixels[i]=blend(c->pixels[i],color,alpha);
    }
}
typedef struct {cp_stroke s;cp_irect bounds;float ends[4];} prepared;
static float stroke_distance(const prepared *p,float x,float y){
    cp_stroke s=p->s;float dx=x-s.x,dy=y-s.y;
    if(s.kind==CP_STROKE_LINE){
        float vx=s.a-s.x,vy=s.b-s.y,len2=vx*vx+vy*vy;
        float t=len2>0?clamp((dx*vx+dy*vy)/len2,0,1):0;return hypotf(dx-t*vx,dy-t*vy);
    }
    if(s.kind==CP_STROKE_CIRCLE)return fabsf(hypotf(dx,dy)-s.a);
    float angle=atan2f(dy,dx),tau=6.283185307179586f,span=s.c-s.b;
    bool on=span>=tau;
    if(!on){
        if(fabsf(s.b)<=10.0f&&fabsf(s.c)<=10.0f)on=(angle>=s.b&&angle<=s.c)||(angle-tau>=s.b&&angle-tau<=s.c)||(angle+tau>=s.b&&angle+tau<=s.c);
        else{float rel=fmodf(angle-s.b,tau);if(rel<0)rel+=tau;on=rel<=span;}
    }
    if(on)return fabsf(hypotf(dx,dy)-s.a);
    return minf(hypotf(dx-p->ends[0],dy-p->ends[1]),hypotf(dx-p->ends[2],dy-p->ends[3]));
}
bool cp_stroke_draw(cp_canvas *c,const cp_stroke *shapes,size_t n,float width,uint32_t color){
    if(!n)return true;
    if(!c||!shapes||!isfinite(width)||width<=0||n>SIZE_MAX/sizeof(prepared))return false;
    prepared local[64],*p=n<=64?local:malloc(n*sizeof *p);if(!p)return false;
    cp_irect all={INT_MAX,INT_MAX,INT_MIN,INT_MIN};bool valid=true;
    float half=width*c->scale*0.5f;
    if(!isfinite(half)){if(p!=local)free(p);return false;}
    for(size_t i=0;i<n;i++){
        cp_stroke s=shapes[i];
        if(s.kind<CP_STROKE_LINE||s.kind>CP_STROKE_ARC||!isfinite(s.x)||!isfinite(s.y)||!isfinite(s.a)||!isfinite(s.b)||!isfinite(s.c)||
           fabsf(s.x)>1e10f||fabsf(s.y)>1e10f||fabsf(s.a)>1e10f||fabsf(s.b)>1e10f||fabsf(s.c)>1e10f||
           (s.kind!=CP_STROKE_LINE&&s.a<0)||(s.kind==CP_STROKE_ARC&&s.c<s.b)){valid=false;break;}
        float left,right,top,bottom;
        if(s.kind==CP_STROKE_LINE){left=minf(s.x,s.a);right=maxf(s.x,s.a);top=minf(s.y,s.b);bottom=maxf(s.y,s.b);}
        else{left=s.x-s.a;right=s.x+s.a;top=s.y-s.a;bottom=s.y+s.a;}
        p[i].s=s;
        p[i].bounds=(cp_irect){pixel(floorf(left*c->scale-half-1)),pixel(floorf(top*c->scale-half-1)),pixel(ceilf(right*c->scale+half+1)),pixel(ceilf(bottom*c->scale+half+1))};
        p[i].ends[0]=s.a*cosf(s.b);p[i].ends[1]=s.a*sinf(s.b);p[i].ends[2]=s.a*cosf(s.c);p[i].ends[3]=s.a*sinf(s.c);
        all.x0=mini(all.x0,p[i].bounds.x0);all.y0=mini(all.y0,p[i].bounds.y0);all.x1=maxi(all.x1,p[i].bounds.x1);all.y1=maxi(all.y1,p[i].bounds.y1);
    }
    if(valid&&c->recorder){draw_command d;memset(&d,0,sizeof d);d.kind=DRAW_STROKE;d.count=n;d.params[0]=width;d.color=color;record_draw(c,&d,all,false,shapes,n*sizeof *shapes);if(p!=local)free(p);return true;}
    if(valid){
        cp_irect v=intersect(all,c->clip);
        for(int y=v.y0;y<v.y1;y++)for(int x=v.x0;x<v.x1;x++){
            float d=INFINITY,px=(x+0.5f)/c->scale,py=(y+0.5f)/c->scale;
            for(size_t i=0;i<n;i++)if(x>=p[i].bounds.x0&&x<p[i].bounds.x1&&y>=p[i].bounds.y0&&y<p[i].bounds.y1)d=minf(d,stroke_distance(&p[i],px,py));
            uint32_t cov=(uint32_t)(clamp(half+0.5f-d*c->scale,0,1)*255);
            if(cov){size_t at=(size_t)(y-c->origin_y)*c->stride+(size_t)(x-c->origin_x);c->pixels[at]=blend(c->pixels[at],color,cov);}
        }
    }
    if(p!=local)free(p);return valid;
}
void cp_stroke_rounded(cp_rect rect,float radius,cp_stroke out[8]){
    if(!out)return;
    float x=rect.x,y=rect.y,r=clamp(radius,0,minf(rect.w,rect.h)*0.5f),right=x+rect.w,bottom=y+rect.h,pi=3.141592653589793f;
    out[0]=(cp_stroke){CP_STROKE_LINE,x+r,y,right-r,y,0};out[1]=(cp_stroke){CP_STROKE_ARC,right-r,y+r,r,-pi*0.5f,0};
    out[2]=(cp_stroke){CP_STROKE_LINE,right,y+r,right,bottom-r,0};out[3]=(cp_stroke){CP_STROKE_ARC,right-r,bottom-r,r,0,pi*0.5f};
    out[4]=(cp_stroke){CP_STROKE_LINE,right-r,bottom,x+r,bottom,0};out[5]=(cp_stroke){CP_STROKE_ARC,x+r,bottom-r,r,pi*0.5f,pi};
    out[6]=(cp_stroke){CP_STROKE_LINE,x,bottom-r,x,y+r,0};out[7]=(cp_stroke){CP_STROKE_ARC,x+r,y+r,r,-pi,-pi*0.5f};
}
bool cp_polygon(cp_canvas *c,const cp_point *points,size_t n,uint32_t color){
    if(!c||!points||n<3||n>SIZE_MAX/sizeof *points)return false;
    float x0=INFINITY,y0=INFINITY,x1=-INFINITY,y1=-INFINITY;
    for(size_t i=0;i<n;i++){
        if(!isfinite(points[i].x)||!isfinite(points[i].y))return false;
        x0=minf(x0,points[i].x*c->scale);y0=minf(y0,points[i].y*c->scale);x1=maxf(x1,points[i].x*c->scale);y1=maxf(y1,points[i].y*c->scale);
    }
    cp_irect v=intersect((cp_irect){pixel(floorf(x0)),pixel(floorf(y0)),pixel(ceilf(x1)),pixel(ceilf(y1))},c->clip);
    if(v.x0>=v.x1||v.y0>=v.y1)return true;
    if(c->recorder){draw_command d;memset(&d,0,sizeof d);d.kind=DRAW_POLYGON;d.count=n;d.color=color;record_draw(c,&d,v,false,points,n*sizeof *points);return true;}
    size_t width=(size_t)(v.x1-v.x0);float *cover=malloc(width*sizeof *cover);if(!cover)return false;
    for(int y=v.y0;y<v.y1;y++){
        memset(cover,0,width*sizeof *cover);
        for(int k=0;k<4;k++){
            float sy=y+0.125f+k*0.25f,left=INFINITY,right=-INFINITY;
            for(size_t i=0;i<n;i++){
                cp_point a=points[i],b=points[(i+1)%n];a.x*=c->scale;a.y*=c->scale;b.x*=c->scale;b.y*=c->scale;
                if((a.y<=sy)==(b.y<=sy))continue;
                float x=a.x+(sy-a.y)/(b.y-a.y)*(b.x-a.x);left=minf(left,x);right=maxf(right,x);
            }
            if(left>=right)continue;
            int begin=maxi(pixel(floorf(left)),v.x0),end=mini(pixel(ceilf(right)),v.x1);
            for(int x=begin;x<end;x++)cover[x-v.x0]+=clamp(minf(right,x+1.0f)-maxf(left,(float)x),0,1)*0.25f;
        }
        for(int x=v.x0;x<v.x1;x++){
            uint32_t cov=(uint32_t)roundf(minf(cover[x-v.x0],1)*255);size_t i=(size_t)(y-c->origin_y)*c->stride+(size_t)(x-c->origin_x);
            if(cov)c->pixels[i]=blend(c->pixels[i],color,cov);
        }
    }
    free(cover);return true;
}
static float rounded_distance(cp_irect a,float r,float px,float py){
    float hw=(a.x1-a.x0)*0.5f,hh=(a.y1-a.y0)*0.5f;
    float qx=fabsf(px-(a.x0+hw))-(hw-r),qy=fabsf(py-(a.y0+hh))-(hh-r);
    float ox=maxf(qx,0),oy=maxf(qy,0);return sqrtf(ox*ox+oy*oy)+minf(maxf(qx,qy),0)-r;
}
void cp_shadow(cp_canvas *c,cp_rect r,float radius,float blur,uint32_t color){
    if(!rect_valid(r)||!isfinite(radius)||!isfinite(blur)||blur<=0||!(color>>24))return;
    cp_irect a=area(c,r);float b=blur*c->scale,rad=clamp(radius*c->scale,0,minf((a.x1-a.x0)*0.5f,(a.y1-a.y0)*0.5f));
    int spread=pixel(ceilf(b));cp_irect v=intersect((cp_irect){a.x0-spread,a.y0-spread,a.x1+spread,a.y1+spread},c->clip);
    if(v.x0>=v.x1||v.y0>=v.y1)return;
    if(c->recorder){draw_command d;memset(&d,0,sizeof d);d.kind=DRAW_SHADOW;d.rect=r;d.params[0]=radius;d.params[1]=blur;d.color=color;record_draw(c,&d,v,false,NULL,0);return;}
    uint32_t base_a=color>>24;
    int in_margin=(int)ceilf(b+rad)+1;
    int in_x0=a.x0+in_margin,in_x1=a.x1-in_margin,in_y0=a.y0+in_margin,in_y1=a.y1-in_margin;
    for(int y=v.y0;y<v.y1;y++){
        uint32_t *row=c->pixels+(size_t)(y-c->origin_y)*c->stride;
        int m0=(y>=in_y0&&y<in_y1&&in_x0<in_x1)?maxi(v.x0,in_x0):v.x0;
        int m1=(y>=in_y0&&y<in_y1&&in_x0<in_x1)?mini(v.x1,in_x1):m0;
        if(m1<m0)m1=m0;
        for(int x=v.x0;x<m0;x++){
            float d=rounded_distance(a,rad,x+0.5f,y+0.5f),u=clamp((d/b+1)*0.5f,0,1);
            uint32_t alpha=(uint32_t)(base_a*(1-u*u*(3-2*u)));row[x-c->origin_x]=mix(row[x-c->origin_x],color,alpha);
        }
        for(int x=m0;x<m1;x++)row[x-c->origin_x]=mix(row[x-c->origin_x],color,base_a);
        for(int x=m1;x<v.x1;x++){
            float d=rounded_distance(a,rad,x+0.5f,y+0.5f),u=clamp((d/b+1)*0.5f,0,1);
            uint32_t alpha=(uint32_t)(base_a*(1-u*u*(3-2*u)));row[x-c->origin_x]=mix(row[x-c->origin_x],color,alpha);
        }
    }
}
void cp_round_corners(cp_canvas *c,cp_rect r,float radius,uint32_t color){
    if(!rect_valid(r)||!isfinite(radius))return;cp_irect a=area(c,r),v=intersect(a,c->clip);
    if(v.x0>=v.x1||v.y0>=v.y1)return;
    if(c->recorder){draw_command d;memset(&d,0,sizeof d);d.kind=DRAW_CORNERS;d.rect=r;d.params[0]=radius;d.color=color;record_draw(c,&d,v,false,NULL,0);return;}
    float rad=clamp(radius*c->scale,0,minf((a.x1-a.x0)*0.5f,(a.y1-a.y0)*0.5f));
    int cr=(int)ceilf(rad+1.0f),top_end=a.y0+cr,bot_start=a.y1-cr,left_end=a.x0+cr,right_start=a.x1-cr;
    for(int y=v.y0;y<v.y1;y++){
        if(y>=top_end&&y<bot_start){y=bot_start-1;continue;}
        for(int x=v.x0;x<v.x1;x++){
            if(x>=left_end&&x<right_start){x=right_start-1;continue;}
            uint32_t cov=(uint32_t)(clamp(0.5f+rounded_distance(a,rad,x+0.5f,y+0.5f),0,1)*255);size_t i=(size_t)(y-c->origin_y)*c->stride+(size_t)(x-c->origin_x);
            if(cov)c->pixels[i]=blend(c->pixels[i],color,cov);
        }
    }
}
bool cp_move_rect(cp_canvas *c,cp_rect rect,int dx,int dy){
    if(!c||!rect_valid(rect))return false;cp_scene_direct(c);cp_irect r=intersect(area(c,rect),c->clip);
    int64_t xx0=(int64_t)r.x0+dx,xx1=(int64_t)r.x1+dx,yy0=(int64_t)r.y0+dy,yy1=(int64_t)r.y1+dy;
    int64_t ax0=xx0>r.x0?xx0:r.x0,ax1=xx1<r.x1?xx1:r.x1;
    int64_t ay0=yy0>r.y0?yy0:r.y0,ay1=yy1<r.y1?yy1:r.y1;
    if(ax0>=ax1||ay0>=ay1)return true;
    int x0=(int)ax0,x1=(int)ax1,y0=(int)ay0,y1=(int)ay1;
    int y=dy>0?y1-1:y0,end=dy>0?y0-1:y1,step=dy>0?-1:1;
    for(;y!=end;y+=step)memmove(c->pixels+(size_t)y*c->stride+x0,c->pixels+(size_t)(y-dy)*c->stride+(x0-dx),(size_t)(x1-x0)*4);
    return true;
}

/* Captured opaque transition layers; adapted from CPUI canvas/layer.rs. */
static uint32_t lerp256(uint32_t d,uint32_t s,uint32_t a){
    uint32_t da=256-a,rb=((d&0x00ff00ff)*da+(s&0x00ff00ff)*a)>>8;
    uint32_t g=((d&0x0000ff00)*da+(s&0x0000ff00)*a)>>8;return 0xff000000|(rb&0x00ff00ff)|(g&0x0000ff00);
}
void cp_capture_dispose(cp_capture *saved){if(saved){free(saved->pixels);memset(saved,0,sizeof *saved);}}
bool cp_capture_into(cp_canvas *c,cp_rect rect,cp_capture *saved){
    if(!c||!saved)return false;cp_scene_direct(c);cp_irect a=rect_valid(rect)?intersect(area(c,rect),intersect(c->clip,(cp_irect){0,0,c->width,c->height})):(cp_irect){0};
    if(a.x1<a.x0)a.x1=a.x0;if(a.y1<a.y0)a.y1=a.y0;
    size_t width=(size_t)(a.x1-a.x0),height=(size_t)(a.y1-a.y0);
    if(height&&width>SIZE_MAX/sizeof(uint32_t)/height)return false;size_t count=width*height;
    if(count>saved->capacity){uint32_t *p=realloc(saved->pixels,count*sizeof *p);if(!p)return false;saved->pixels=p;saved->capacity=count;}
    for(size_t y=0;count&&y<height;y++)memcpy(saved->pixels+y*width,c->pixels+((size_t)a.y0+y)*c->stride+a.x0,width*sizeof(uint32_t));
    saved->area=a;saved->scale=c->scale;return true;
}
bool cp_capture_covers(const cp_capture *saved,cp_rect rect,float scale){
    if(!saved||!isfinite(scale)||scale<=0||!rect_valid(rect)||saved->scale!=scale)return false;
    cp_canvas c={0};c.scale=scale;cp_irect a=area(&c,rect);return a.x0==saved->area.x0&&a.y0==saved->area.y0&&a.x1==saved->area.x1&&a.y1==saved->area.y1;
}
static bool capture_valid(cp_canvas *c,const cp_capture *saved){
    return c&&saved&&saved->scale==c->scale&&saved->pixels&&saved->area.x1>saved->area.x0&&saved->area.y1>saved->area.y0&&
        (size_t)(saved->area.x1-saved->area.x0)<=saved->capacity/(size_t)(saved->area.y1-saved->area.y0);
}
void cp_capture_restore(cp_canvas *c,const cp_capture *saved,uint32_t tint){
    if(!capture_valid(c,saved))return;cp_scene_direct(c);cp_irect a=saved->area,v=intersect(a,intersect(c->clip,(cp_irect){0,0,c->width,c->height}));
    size_t width=(size_t)(a.x1-a.x0);uint32_t alpha=(tint>>24)*256/255;
    for(int y=v.y0;y<v.y1;y++)for(int x=v.x0;x<v.x1;x++){
        uint32_t source=saved->pixels[(size_t)(y-a.y0)*width+(size_t)(x-a.x0)];c->pixels[(size_t)y*c->stride+x]=alpha?lerp256(source,tint,alpha):source;
    }
}
bool cp_capture_blend(cp_canvas *c,const cp_capture *saved,float radius,float opacity,float scale){
    if(!capture_valid(c,saved)||!isfinite(radius)||!isfinite(opacity)||!isfinite(scale))return false;
    cp_scene_direct(c);cp_irect a=saved->area;if(a.x0<0||a.y0<0||a.x1>c->width||a.y1>c->height)return false;
    cp_irect v=intersect(a,c->clip);int width=a.x1-a.x0,height=a.y1-a.y0;opacity=clamp(opacity,0,1);scale=maxf(scale,0.01f);
    float cx=width/2.0f,cy=height/2.0f,hw=cx*scale,hh=cy*scale,r=maxf(radius,0)*c->scale*scale;
    if(!isfinite(hw)||!isfinite(hh)||!isfinite(r))return false;
    bool scaled=fabsf(scale-1)>=1e-4f;uint32_t full=(uint32_t)roundf(opacity*256);
    for(int y=v.y0;y<v.y1;y++){
        int row=y-a.y0;float py=fabsf(row+0.5f-cy);if(py>hh+1)continue;
        float half=py>=hh-1?0:py<hh-r-1?hw-1:hw-r-1;
        int middle0=width,middle1=width;if(half>0){middle0=maxi(0,mini(width,(int)floorf(cx-half-0.5f)+1));middle1=maxi(middle0,mini(width,(int)ceilf(cx+half-0.5f)));}
        float sy=clamp(cy+(row+0.5f-cy)/scale-0.5f,0,(float)height-1);int y0=(int)floorf(sy),y1=mini(y0+1,height-1);uint32_t fy=(uint32_t)((sy-y0)*256);
        for(int x=v.x0;x<v.x1;x++){
            int col=x-a.x0;uint32_t coverage=full;
            if(col<middle0||col>=middle1){float px=fabsf(col+0.5f-cx);if(px>hw+1)continue;float qx=px-(hw-r),qy=py-(hh-r);float d=hypotf(maxf(qx,0),maxf(qy,0))+minf(maxf(qx,qy),0)-r;coverage=(uint32_t)roundf(opacity*clamp(0.5f-d,0,1)*256);}
            if(!coverage)continue;uint32_t source;
            if(scaled){float sx=clamp(cx+(col+0.5f-cx)/scale-0.5f,0,(float)width-1);int x0=(int)floorf(sx),x1=mini(x0+1,width-1);uint32_t fx=(uint32_t)((sx-x0)*256);
                uint32_t before=lerp256(saved->pixels[(size_t)y0*width+x0],saved->pixels[(size_t)y1*width+x0],fy);
                uint32_t after=lerp256(saved->pixels[(size_t)y0*width+x1],saved->pixels[(size_t)y1*width+x1],fy);source=lerp256(before,after,fx);
            }else source=saved->pixels[(size_t)row*width+col];
            uint32_t *destination=c->pixels+(size_t)y*c->stride+x;*destination=lerp256(*destination,source,coverage);
        }
    }return true;
}
void cp_checker(cp_canvas *c,cp_rect rect,float cell,uint32_t first,uint32_t second){
    if(!c||!rect_valid(rect)||!isfinite(cell)||cell<=0)return;cp_irect a=area(c,rect),v=intersect(a,c->clip);int step=maxi(1,pixel(cell*c->scale));
    if(c->recorder){draw_command d;memset(&d,0,sizeof d);d.kind=DRAW_CHECKER;d.rect=rect;d.params[0]=cell;d.color=first;d.second=second;record_draw(c,&d,v,false,NULL,0);return;}
    for(int y=v.y0;y<v.y1;y++)for(int x=v.x0;x<v.x1;x++){uint32_t color=(((x-a.x0)/step+(y-a.y0)/step)&1)?second:first;uint32_t *p=c->pixels+(size_t)(y-c->origin_y)*c->stride+(size_t)(x-c->origin_x);*p=blend(*p,color,255);}
}
static uint32_t sample_gradient(const cp_color_stop *stops,size_t n,float t){
    t=clamp(t,0.0f,1.0f);
    if(t<=stops[0].offset)return stops[0].color;
    if(t>=stops[n-1].offset)return stops[n-1].color;
    size_t i=0;while(i+1<n&&stops[i+1].offset<t)i++;
    if(i+1>=n)return stops[n-1].color;
    float o0=stops[i].offset,o1=stops[i+1].offset,span=o1-o0;
    float f=span>1e-6f?clamp((t-o0)/span,0.0f,1.0f):1.0f;
    uint32_t c0=stops[i].color,c1=stops[i+1].color;
    float a0=((c0>>24)&255)/255.0f,a1=((c1>>24)&255)/255.0f,a=a0+(a1-a0)*f;
    if(a<=1e-5f)return 0;
    float r=((((c0>>16)&255)*a0)*(1.0f-f)+(((c1>>16)&255)*a1)*f)/a;
    float g=((((c0>>8)&255)*a0)*(1.0f-f)+(((c1>>8)&255)*a1)*f)/a;
    float b=(((c0&255)*a0)*(1.0f-f)+((c1&255)*a1)*f)/a;
    return ((uint32_t)clamp(roundf(a*255.0f),0,255)<<24)|((uint32_t)clamp(roundf(r),0,255)<<16)|((uint32_t)clamp(roundf(g),0,255)<<8)|(uint32_t)clamp(roundf(b),0,255);
}
static float rounded_sdf4(float px,float py,float cx,float cy,float hw,float hh,const float rs[4]){
    int ri=py<cy?(px<cx?0:1):(px<cx?3:2);float r=rs[ri];
    float qx=fabsf(px-cx)-(hw-r),qy=fabsf(py-cy)-(hh-r);
    float ox=maxf(qx,0),oy=maxf(qy,0);return sqrtf(ox*ox+oy*oy)+minf(maxf(qx,qy),0)-r;
}
void cp_fill_gradient(cp_canvas *c,cp_rect r,const float radii[4],const cp_gradient *grad){
    if(!c||!rect_valid(r)||!grad||!grad->stops||grad->stop_count<2||grad->stop_count>32)return;
    if(grad->kind!=CP_GRADIENT_LINEAR&&grad->kind!=CP_GRADIENT_RADIAL)return;
    if(!isfinite(grad->start.x)||!isfinite(grad->start.y)||!isfinite(grad->end.x)||!isfinite(grad->end.y))return;
    for(size_t i=0;i<grad->stop_count;i++)if(!isfinite(grad->stops[i].offset))return;
    float rr[4]={0};if(radii)memcpy(rr,radii,sizeof rr);
    cp_irect a=area(c,r),v=intersect(a,c->clip);if(v.x0>=v.x1||v.y0>=v.y1)return;
    if(c->recorder){
        draw_command d;memset(&d,0,sizeof d);d.kind=DRAW_GRADIENT;d.rect=r;d.a=grad->start;d.b=grad->end;
        memcpy(d.params,rr,sizeof d.params);d.width=(int)grad->kind;d.count=grad->stop_count;
        record_draw(c,&d,v,false,grad->stops,grad->stop_count*sizeof(cp_color_stop));return;
    }
    float hw=(a.x1-a.x0)*0.5f,hh=(a.y1-a.y0)*0.5f,limit=minf(hw,hh),rs[4];
    for(int i=0;i<4;i++)rs[i]=isfinite(rr[i])?clamp(rr[i]*c->scale,0,limit):0;
    float cx=a.x0+hw,cy=a.y0+hh,dx=grad->end.x-grad->start.x,dy=grad->end.y-grad->start.y,l2=dx*dx+dy*dy,rad=hypotf(dx,dy);
    for(int y=v.y0;y<v.y1;y++){
        float py=y+0.5f,ly=py/c->scale;
        for(int x=v.x0;x<v.x1;x++){
            float px=x+0.5f,d=rounded_sdf4(px,py,cx,cy,hw,hh,rs);
            uint32_t cov=(uint32_t)(clamp(0.5f-d,0,1)*255.0f);if(!cov)continue;
            float lx=px/c->scale,t=0;
            if(grad->kind==CP_GRADIENT_LINEAR)t=l2>0?clamp(((lx-grad->start.x)*dx+(ly-grad->start.y)*dy)/l2,0,1):0;
            else if(fabsf(dx)>1e-4f&&fabsf(dy)>1e-4f){float ex=(lx-grad->start.x)/fabsf(dx),ey=(ly-grad->start.y)/fabsf(dy);t=clamp(hypotf(ex,ey),0.0f,1.0f);}
            else t=rad>0?clamp(hypotf(lx-grad->start.x,ly-grad->start.y)/rad,0,1):1;
            uint32_t color=sample_gradient(grad->stops,grad->stop_count,t);
            size_t idx=(size_t)(y-c->origin_y)*c->stride+(size_t)(x-c->origin_x);
            c->pixels[idx]=blend(c->pixels[idx],color,cov);
        }
    }
}
void cp_border_styled(cp_canvas *c,cp_rect r,const float radii[4],float width,uint32_t color,cp_border_style style,float dash,float gap){
    if(!c||!rect_valid(r)||!isfinite(width)||width<=0||!(color>>24)||style<CP_BORDER_SOLID||style>CP_BORDER_DOTTED)return;
    if(!isfinite(dash)||!isfinite(gap))return;
    float rr[4]={0};if(radii)memcpy(rr,radii,sizeof rr);
    dash=dash>0?dash:width*3.0f;gap=gap>0?gap:width*2.0f;
    cp_irect a=area(c,r),v=intersect(a,c->clip);if(v.x0>=v.x1||v.y0>=v.y1)return;
    if(c->recorder){
        draw_command d;memset(&d,0,sizeof d);d.kind=DRAW_BORDER_STYLED;d.rect=r;memcpy(d.params,rr,sizeof d.params);
        d.a=(cp_point){width,dash};d.b=(cp_point){gap,0};d.color=color;d.width=(int)style;
        record_draw(c,&d,v,false,NULL,0);return;
    }
    float hw=(a.x1-a.x0)*0.5f,hh=(a.y1-a.y0)*0.5f,limit=minf(hw,hh),rs[4];
    for(int i=0;i<4;i++)rs[i]=isfinite(rr[i])?clamp(rr[i]*c->scale,0,limit):0;
    float bw=width*c->scale,half_w=bw*0.5f,cx=a.x0+hw,cy=a.y0+hh;
    float chw=hw-half_w,chh=hh-half_w;
    if(style==CP_BORDER_SOLID||chw<=0.5f||chh<=0.5f){
        float ihw=hw-bw,ihh=hh-bw,irs[4],max_r=0;
        for(int i=0;i<4;i++){irs[i]=maxf(rs[i]-bw,0);if(rs[i]>max_r)max_r=rs[i];}
        int margin=(int)ceilf(maxf(bw,max_r)+1.0f),ix0=a.x0+margin,ix1=a.x1-margin,iy0=a.y0+margin,iy1=a.y1-margin;
        for(int y=v.y0;y<v.y1;y++){
            float py=y+0.5f;bool mid_y=y>=iy0&&y<iy1;
            for(int x=v.x0;x<v.x1;x++){
                if(mid_y&&x>=ix0&&x<ix1){x=ix1-1;continue;}
                float px=x+0.5f,d_out=rounded_sdf4(px,py,cx,cy,hw,hh,rs);
                float d=d_out;if(ihw>0&&ihh>0){float d_in=rounded_sdf4(px,py,cx,cy,ihw,ihh,irs);d=maxf(d_out,-d_in);}
                uint32_t cov=(uint32_t)(clamp(0.5f-d,0,1)*255.0f);
                if(cov){size_t idx=(size_t)(y-c->origin_y)*c->stride+(size_t)(x-c->origin_x);c->pixels[idx]=blend(c->pixels[idx],color,cov);}
            }
        }
        return;
    }
    float rc[4],climit=minf(chw,chh);
    for(int i=0;i<4;i++)rc[i]=clamp(rs[i]-half_w,0,climit);
    const float pi=3.141592653589793f,hpi=1.5707963267948966f;
    float l_top=maxf(2*chw-rc[0]-rc[1],0),a1=hpi*rc[1],l_right=maxf(2*chh-rc[1]-rc[2],0),a2=hpi*rc[2];
    float l_bot=maxf(2*chw-rc[2]-rc[3],0),a3=hpi*rc[3],l_left=maxf(2*chh-rc[3]-rc[0],0),a0=hpi*rc[0];
    float perim=l_top+a1+l_right+a2+l_bot+a3+l_left+a0;
    if(perim<=1e-3f)return;
    float raw_period=(dash+gap)*c->scale;
    int seg_count=raw_period>0?maxi(1,(int)roundf(perim/raw_period)):1;
    float period=perim/(float)seg_count,dlen=period*(dash/(dash+gap));
    for(int y=v.y0;y<v.y1;y++){
        float py=y+0.5f,ly=py-cy;
        for(int x=v.x0;x<v.x1;x++){
            float px=x+0.5f,lx=px-cx,s=0,dc=0;
            if(lx<-(chw-rc[0])&&ly<-(chh-rc[0])&&rc[0]>0){
                float dx=lx+(chw-rc[0]),dy=ly+(chh-rc[0]),th=atan2f(dy,dx);
                s=perim-a0+((th+pi)/hpi)*a0;dc=hypotf(dx,dy)-rc[0];
            }else if(lx>(chw-rc[1])&&ly<-(chh-rc[1])&&rc[1]>0){
                float dx=lx-(chw-rc[1]),dy=ly+(chh-rc[1]),th=atan2f(dy,dx);
                s=l_top+((th+hpi)/hpi)*a1;dc=hypotf(dx,dy)-rc[1];
            }else if(lx>(chw-rc[2])&&ly>(chh-rc[2])&&rc[2]>0){
                float dx=lx-(chw-rc[2]),dy=ly-(chh-rc[2]),th=atan2f(dy,dx);
                s=l_top+a1+l_right+(th/hpi)*a2;dc=hypotf(dx,dy)-rc[2];
            }else if(lx<-(chw-rc[3])&&ly>(chh-rc[3])&&rc[3]>0){
                float dx=lx+(chw-rc[3]),dy=ly-(chh-rc[3]),th=atan2f(dy,dx);
                s=l_top+a1+l_right+a2+l_bot+((th-hpi)/hpi)*a3;dc=hypotf(dx,dy)-rc[3];
            }else{
                float dt=fabsf(ly+chh),dr=fabsf(lx-chw),db=fabsf(ly-chh),dl=fabsf(lx+chw),m=minf(minf(dt,dr),minf(db,dl));
                if(m==dt){dc=-ly-chh;s=clamp(lx+(chw-rc[0]),0,l_top);}
                else if(m==dr){dc=lx-chw;s=l_top+a1+clamp(ly+(chh-rc[1]),0,l_right);}
                else if(m==db){dc=ly-chh;s=l_top+a1+l_right+a2+clamp((chw-rc[2])-lx,0,l_bot);}
                else{dc=-lx-chw;s=l_top+a1+l_right+a2+l_bot+a3+clamp((chh-rc[3])-ly,0,l_left);}
            }
            if(fabsf(dc)>half_w+1.0f)continue;
            float phase=fmodf(s,period);if(phase<0)phase+=period;
            float alpha=0;
            if(style==CP_BORDER_DASHED){
                float ds=phase<=dlen?-minf(phase,dlen-phase):minf(phase-dlen,period-phase);
                alpha=clamp(half_w+0.5f-fabsf(dc),0,1)*clamp(0.5f-ds,0,1);
            }else{
                float dist=hypotf(phase-0.5f*period,dc);
                alpha=clamp(half_w+0.5f-dist,0,1);
            }
            uint32_t cov=(uint32_t)(alpha*255.0f);
            if(cov){size_t idx=(size_t)(y-c->origin_y)*c->stride+(size_t)(x-c->origin_x);c->pixels[idx]=blend(c->pixels[idx],color,cov);}
        }
    }
}
