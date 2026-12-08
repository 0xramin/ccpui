/* Alpha recovery follows CPUI canvas::unblend. Blur and C ownership API are new. */
#include "c_port_effects.h"
#include "c_port_scene.h"
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <limits.h>
static int imin(int a,int b){return a<b?a:b;}static int imax(int a,int b){return a>b?a:b;}
static unsigned div255(unsigned value){return (value+128+((value+128)>>8))>>8;}
static bool ensure(uint32_t **p,size_t *capacity,size_t need){
    if(need<=*capacity)return true;if(need>SIZE_MAX/4)return false;uint32_t *next=realloc(*p,need*4);if(!next)return false;*p=next;*capacity=need;return true;
}
typedef struct {uint32_t *black;size_t capacity;cp_scene *scene;} layer_workspace;
void cp_layer_dispose(cp_layer *layer){if(layer){layer_workspace *w=layer->render_state;if(w){free(w->black);cp_scene_dispose(w->scene);free(w);}free(layer->pixels);free(layer->scratch);memset(layer,0,sizeof *layer);}}
bool cp_layer_render(cp_layer *layer,int width,int height,float scale,cp_layer_paint paint,void *user){
    if(!layer||!paint||width<1||height<1||!isfinite(scale)||scale<=0||(size_t)width>SIZE_MAX/4/(size_t)height)return false;
    size_t count=(size_t)width*height;layer_workspace *w=layer->render_state;
    if(!w){w=calloc(1,sizeof *w);if(!w)return false;w->scene=cp_scene_create();if(!w->scene){free(w);return false;}layer->render_state=w;}
    if(!ensure(&w->black,&w->capacity,count)||!ensure(&layer->scratch,&layer->scratch_capacity,count)||!ensure(&layer->pixels,&layer->capacity,count))return false;
    cp_canvas a,b;bool ok=cp_canvas_init(&a,w->black,width,height,width,scale)&&cp_canvas_init(&b,layer->scratch,width,height,width,scale);
    if(ok){cp_clear(&a,0xff000000);cp_clear(&b,0xffffffff);cp_scene_invalidate(w->scene);ok=cp_scene_begin(w->scene,&a);}
    if(ok){paint(&a,user);ok=cp_scene_end(w->scene,NULL)&&cp_scene_replay(w->scene,&b);}
    if(ok){for(size_t i=0;i<count;i++){
            unsigned bg=(w->black[i]>>8)&255,wg=(layer->scratch[i]>>8)&255,alpha=255-(wg>bg?wg-bg:0);uint32_t pixel=alpha<<24;
            for(unsigned shift=0;shift<=16;shift+=8){unsigned color=(w->black[i]>>shift)&255;pixel|=(color<alpha?color:alpha)<<shift;}layer->pixels[i]=pixel;
        }layer->width=width;layer->height=height;layer->scale=scale;
    }return ok;
}

typedef struct {cp_rect rect;int width,height;float opacity;} layer_command;
static void draw_pixels(cp_canvas *canvas,cp_rect rect,const uint32_t *pixels,int width,int height,float opacity){
    float scale=canvas->scale;int x0=(int)roundf(rect.x*scale),y0=(int)roundf(rect.y*scale),x1=(int)roundf((rect.x+rect.w)*scale),y1=(int)roundf((rect.y+rect.h)*scale);
    if(x1<=x0||y1<=y0)return;unsigned alpha=(unsigned)roundf(fminf(fmaxf(opacity,0),1)*255);
    if(!alpha)return;
    int vx0=imax(x0,canvas->clip.x0),vy0=imax(y0,canvas->clip.y0),vx1=imin(x1,canvas->clip.x1),vy1=imin(y1,canvas->clip.y1);
    if(vx0>=vx1||vy0>=vy1)return;
    if(x1-x0==width&&y1-y0==height){
        if(alpha==255){
            for(int y=vy0;y<vy1;y++){
                const uint32_t *srow=pixels+(size_t)(y-y0)*width;
                uint32_t *drow=canvas->pixels+(size_t)(y-canvas->origin_y)*canvas->stride;
                for(int x=vx0;x<vx1;x++){
                    uint32_t src=srow[x-x0];if(!src)continue;
                    unsigned a=src>>24;uint32_t *dst=drow+(x-canvas->origin_x);
                    if(a==255){*dst=src|0xff000000u;continue;}
                    uint32_t dv=*dst;unsigned da=255u-a;
                    unsigned r=div255(((src>>16)&255u)*255u+((dv>>16)&255u)*da);
                    unsigned g=div255(((src>>8)&255u)*255u+((dv>>8)&255u)*da);
                    unsigned b=div255((src&255u)*255u+(dv&255u)*da);
                    *dst=0xff000000u|((r>255u?255u:r)<<16)|((g>255u?255u:g)<<8)|(b>255u?255u:b);
                }
            }
        }else{
            for(int y=vy0;y<vy1;y++){
                const uint32_t *srow=pixels+(size_t)(y-y0)*width;
                uint32_t *drow=canvas->pixels+(size_t)(y-canvas->origin_y)*canvas->stride;
                for(int x=vx0;x<vx1;x++){
                    uint32_t src=srow[x-x0];if(!src)continue;
                    unsigned a=div255((src>>24)*alpha),da=255u-a;
                    uint32_t dv=drow[x-canvas->origin_x];
                    unsigned r=div255(((src>>16)&255u)*alpha+((dv>>16)&255u)*da);
                    unsigned g=div255(((src>>8)&255u)*alpha+((dv>>8)&255u)*da);
                    unsigned b=div255((src&255u)*alpha+(dv&255u)*da);
                    drow[x-canvas->origin_x]=0xff000000u|((r>255u?255u:r)<<16)|((g>255u?255u:g)<<8)|(b>255u?255u:b);
                }
            }
        }
        return;
    }
    for(int y=vy0;y<vy1;y++)for(int x=vx0;x<vx1;x++){
        size_t sx=(size_t)((int64_t)(x-x0)*width/(x1-x0)),sy=(size_t)((int64_t)(y-y0)*height/(y1-y0));uint32_t src=pixels[sy*width+sx],*dst=canvas->pixels+(size_t)(y-canvas->origin_y)*canvas->stride+(size_t)(x-canvas->origin_x);
        unsigned a=div255((src>>24)*alpha);uint32_t out=0xff000000;
        for(unsigned shift=0;shift<=16;shift+=8){unsigned s=(src>>shift)&255,d=(*dst>>shift)&255;unsigned value=div255(s*alpha+d*(255-a));out|=(value>255?255:value)<<shift;}*dst=out;
    }
}

static bool layer_shift_equal(const void *old,size_t old_bytes,const void *now,size_t bytes,int dx,int dy,float scale,cp_irect overlap){if(old_bytes<sizeof(layer_command)||bytes<sizeof(layer_command))return false;const layer_command *a=old,*b=now;if(a->opacity!=b->opacity||a->width<1||a->height<1||b->width<1||b->height<1)return false;int ax0=(int)roundf(a->rect.x*scale)+dx,ay0=(int)roundf(a->rect.y*scale)+dy,ax1=(int)roundf((a->rect.x+a->rect.w)*scale)+dx,ay1=(int)roundf((a->rect.y+a->rect.h)*scale)+dy,bx0=(int)roundf(b->rect.x*scale),by0=(int)roundf(b->rect.y*scale),bx1=(int)roundf((b->rect.x+b->rect.w)*scale),by1=(int)roundf((b->rect.y+b->rect.h)*scale);if(ax1<=ax0||ay1<=ay0||bx1<=bx0||by1<=by0)return false;const uint32_t *ap=(const uint32_t *)((const unsigned char *)old+sizeof *a),*bp=(const uint32_t *)((const unsigned char *)now+sizeof *b);
 /* Native text layers already have one source pixel per destination pixel.
  * Compare contiguous overlap rows rather than dividing twice for each pixel. */
 if(ax1-ax0==a->width&&ay1-ay0==a->height&&bx1-bx0==b->width&&by1-by0==b->height){if(overlap.x0<ax0||overlap.x1>ax1||overlap.y0<ay0||overlap.y1>ay1||overlap.x0<bx0||overlap.x1>bx1||overlap.y0<by0||overlap.y1>by1)return false;size_t words=(size_t)(overlap.x1-overlap.x0);for(int y=overlap.y0;y<overlap.y1;y++){size_t ai=(size_t)(y-ay0)*a->width+(size_t)(overlap.x0-ax0),bi=(size_t)(y-by0)*b->width+(size_t)(overlap.x0-bx0);if(ai>(old_bytes-sizeof *a)/4||words>(old_bytes-sizeof *a)/4-ai||bi>(bytes-sizeof *b)/4||words>(bytes-sizeof *b)/4-bi||memcmp(ap+ai,bp+bi,words*4))return false;}return true;}
 for(int y=overlap.y0;y<overlap.y1;y++)for(int x=overlap.x0;x<overlap.x1;x++){if(x<ax0||x>=ax1||y<ay0||y>=ay1||x<bx0||x>=bx1||y<by0||y>=by1)return false;size_t ai=(size_t)((int64_t)(y-ay0)*a->height/(ay1-ay0))*a->width+(size_t)((int64_t)(x-ax0)*a->width/(ax1-ax0)),bi=(size_t)((int64_t)(y-by0)*b->height/(by1-by0))*b->width+(size_t)((int64_t)(x-bx0)*b->width/(bx1-bx0));if(ai>=(old_bytes-sizeof *a)/4||bi>=(bytes-sizeof *b)/4||ap[ai]!=bp[bi])return false;}return true;}
static void replay_layer(cp_canvas *canvas,void *user,const void *payload,size_t bytes){
    (void)user;(void)bytes;const layer_command *d=payload;draw_pixels(canvas,d->rect,(const uint32_t *)((const unsigned char *)payload+sizeof *d),d->width,d->height,d->opacity);
}
static bool valid(const cp_layer *layer){return layer&&layer->pixels&&layer->width>0&&layer->height>0&&(size_t)layer->width<=layer->capacity/(size_t)layer->height;}
bool cp_layer_draw(cp_canvas *canvas,cp_rect rect,const cp_layer *layer,float opacity){
    if(!canvas||!valid(layer)||!isfinite(opacity)||!isfinite(rect.x)||!isfinite(rect.y)||!isfinite(rect.w)||!isfinite(rect.h)||rect.w<=0||rect.h<=0)return false;
    double coords[]={rect.x*(double)canvas->scale,rect.y*(double)canvas->scale,(rect.x+(double)rect.w)*canvas->scale,(rect.y+(double)rect.h)*canvas->scale};
    for(int i=0;i<4;i++)if(!isfinite(coords[i])||fabs(coords[i])>16777216)return false;
    layer_command d;memset(&d,0,sizeof d);d.rect=rect;d.width=layer->width;d.height=layer->height;d.opacity=opacity;
    cp_irect bounds={(int)round(coords[0]),(int)round(coords[1]),(int)round(coords[2]),(int)round(coords[3])};
    if(cp_scene_record_builtin(canvas,replay_layer,NULL,bounds,false,&d,sizeof d,layer->pixels,(size_t)layer->width*layer->height*4,layer_shift_equal,NULL))return true;
    draw_pixels(canvas,rect,layer->pixels,layer->width,layer->height,opacity);return true;
}
static uint32_t average(const uint64_t sums[4],unsigned divisor){uint32_t value=0;for(unsigned c=0;c<4;c++)value|=(uint32_t)((sums[c]+divisor/2)/divisor)<<(c*8);return value;}
static void add(uint64_t sums[4],uint32_t pixel,bool plus){for(unsigned c=0;c<4;c++){unsigned value=(pixel>>(c*8))&255;if(plus)sums[c]+=value;else sums[c]-=value;}}
static void box(const uint32_t *src,uint32_t *dst,int width,int height,int radius,bool vertical){
    int rows=vertical?width:height,columns=vertical?height:width;size_t step=vertical?(size_t)width:1;unsigned divisor=(unsigned)radius*2+1;
    for(int row=0;row<rows;row++){
        size_t base=vertical?(size_t)row:(size_t)row*width;uint64_t sums[4]={0};
        for(int i=-radius;i<=radius;i++)add(sums,src[base+(size_t)imin(imax(i,0),columns-1)*step],true);
        for(int col=0;col<columns;col++){
            dst[base+(size_t)col*step]=average(sums,divisor);
            add(sums,src[base+(size_t)imax(col-radius,0)*step],false);add(sums,src[base+(size_t)imin(col+radius+1,columns-1)*step],true);
        }
    }
}
bool cp_layer_blur(cp_layer *layer,float radius,unsigned passes){
    if(!valid(layer)||!isfinite(radius)||radius<0||passes>6||!isfinite(layer->scale)||layer->scale<=0)return false;if(!passes||radius==0)return true;
    double requested=ceil((double)radius*layer->scale);if(requested>4096)return false;int r=(int)requested;
    if(!ensure(&layer->scratch,&layer->scratch_capacity,(size_t)layer->width*layer->height))return false;
    for(unsigned i=0;i<passes;i++){box(layer->pixels,layer->scratch,layer->width,layer->height,r,false);box(layer->scratch,layer->pixels,layer->width,layer->height,r,true);}return true;
}
bool cp_backdrop_blur(cp_canvas *canvas,cp_rect rect,float radius,unsigned passes,uint32_t tint,cp_layer *workspace){
    if(!canvas||!workspace||!isfinite(radius)||radius<0||passes>6||!isfinite(rect.x)||!isfinite(rect.y)||!isfinite(rect.w)||!isfinite(rect.h)||rect.w<=0||rect.h<=0)return false;
    double r=ceil((double)radius*canvas->scale);if(r>4096)return false;
    double ax=floor((double)rect.x*canvas->scale),ay=floor((double)rect.y*canvas->scale),bx=ceil(((double)rect.x+rect.w)*canvas->scale),by=ceil(((double)rect.y+rect.h)*canvas->scale);
    if(!isfinite(ax)||!isfinite(ay)||!isfinite(bx)||!isfinite(by)||ax<INT_MIN/2.0||ay<INT_MIN/2.0||bx>INT_MAX/2.0||by>INT_MAX/2.0)return false;
    cp_scene_direct(canvas);int pad=(int)r*(int)passes,x0=imax(0,(int)ax-pad),y0=imax(0,(int)ay-pad),x1=imin(canvas->width,(int)bx+pad),y1=imin(canvas->height,(int)by+pad);
    if(x1<=x0||y1<=y0)return true;int width=x1-x0,height=y1-y0;
    if(!ensure(&workspace->pixels,&workspace->capacity,(size_t)width*height))return false;
    for(int y=0;y<height;y++)memcpy(workspace->pixels+(size_t)y*width,canvas->pixels+(size_t)(y0+y)*canvas->stride+x0,(size_t)width*4);
    workspace->width=width;workspace->height=height;workspace->scale=canvas->scale;if(!cp_layer_blur(workspace,radius,passes))return false;
    unsigned alpha=tint>>24;
    for(int y=imax((int)ay,canvas->clip.y0);y<imin((int)by,canvas->clip.y1);y++)for(int x=imax((int)ax,canvas->clip.x0);x<imin((int)bx,canvas->clip.x1);x++){
        uint32_t src=workspace->pixels[(size_t)(y-y0)*width+(x-x0)],out=0xff000000;
        for(unsigned shift=0;shift<=16;shift+=8)out|=div255(((src>>shift)&255)*(255-alpha)+((tint>>shift)&255)*alpha)<<shift;
        canvas->pixels[(size_t)y*canvas->stride+x]=out;
    }return true;
}
