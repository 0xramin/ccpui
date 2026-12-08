#include "c_port.h"
#include "c_port_draw.h"
#include "c_port_effects.h"
#include "c_port_scene.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
static int checks,failures;static unsigned calls;static cp_ui *native_ui;
#define CHECK(x) do{checks++;if(!(x)){if(failures<18)fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);failures++;}}while(0)
typedef struct {cp_canvas a,b;uint32_t *pa,*pb;cp_scene *scene;} fixture;
static void open_fixture(fixture *f,int w,int h,float scale){memset(f,0,sizeof *f);f->pa=malloc((size_t)(w+13)*h*4);f->pb=malloc((size_t)(w+13)*h*4);CHECK(f->pa&&f->pb);memset(f->pa,0x55,(size_t)(w+13)*h*4);memset(f->pb,0x55,(size_t)(w+13)*h*4);CHECK(cp_canvas_init(&f->a,f->pa,w,h,w+13,scale));CHECK(cp_canvas_init(&f->b,f->pb,w,h,w+13,scale));f->scene=cp_scene_create();CHECK(f->scene!=NULL);cp_scene_set_threads(f->scene,1);}
static void close_fixture(fixture *f){cp_scene_dispose(f->scene);free(f->pa);free(f->pb);}
static void equal_pixels(fixture *f){CHECK(!memcmp(f->pa,f->pb,(size_t)f->a.stride*f->a.height*4));}
static cp_rect viewport(cp_canvas *c){return(cp_rect){8,8,c->width/c->scale-16,c->height/c->scale-16};}
static void unknown(cp_canvas *c,void *user,const void *data,size_t bytes){(void)user;(void)data;(void)bytes;calls++;cp_fill_rect(c,(cp_rect){20,20,12,10},0x9fffffff);}
static void row(cp_canvas *c,cp_rect r,float x,float y,unsigned i,unsigned mode,unsigned mutation){uint32_t color=0x9f214567u+i*0x10311u;if(i==7)color^=mutation*0x03010fu;float px=r.x+2-x,py=r.y+i*12-y;switch(mode){
 case 0:cp_rounded(c,(cp_rect){px,py,74,8},3,color);break;
 case 1:cp_line(c,(cp_point){px,py+1},(cp_point){px+60,py+7},1.5f,color);break;
 case 2:{cp_point p[]={{px,py+1},{px+65,py+2},{px+31,py+9}};cp_polygon(c,p,3,color);break;}
 case 3:{cp_stroke s[]={{CP_STROKE_LINE,px,py+2,px+25,py+7,0},{CP_STROKE_CIRCLE,px+36,py+5,3,0,0},{CP_STROKE_ARC,px+50,py+5,3,.2f,2.1f}};cp_stroke_draw(c,s,3,1.5f,color);break;}
 case 4:{uint8_t image[8*4*4];for(unsigned j=0;j<sizeof image;j++)image[j]=(uint8_t)(j*31);cp_image(c,(cp_rect){px,py,70,8},image,8,4,32,.8f);break;}
 case 5:{uint8_t mask[32];for(unsigned j=0;j<32;j++)mask[j]=(uint8_t)(j*7);cp_mask(c,(int)roundf(px*c->scale),(int)roundf(py*c->scale),8,4,mask,8,color);break;}
 case 6:{uint32_t image[32];for(unsigned j=0;j<32;j++)image[j]=0x80112233u+j*0x10101u;cp_layer layer={0};layer.pixels=image;layer.capacity=32;layer.width=8;layer.height=4;layer.scale=c->scale;cp_layer_draw(c,(cp_rect){px,py,70,8},&layer,.7f);break;}
 case 7:cp_checker(c,(cp_rect){px,py,70,8},2.5f,color,0xff121211);break;
 case 8:cp_shadow(c,(cp_rect){px+4,py+3,60,3},2,2,0x88111111);break;
 case 9:if(native_ui)native_ui->text_backend(native_ui->text_user,c,(cp_rect){px,py,110,12},"Hello abc 123",10,0xffd0e0f0,true);else cp_fill_rect(c,(cp_rect){px,py,70,8},color);break;
 }}
static void content(cp_canvas *c,float x,float y,unsigned mode,unsigned mutation,unsigned flags){cp_clear(c,0xff19232d);cp_rect r=viewport(c);if(flags&1)cp_fill_rect(c,(cp_rect){r.x+10,r.y+10,7,9},0xffabcdef);if(flags&2)cp_fill_rect(c,r,0xff19232d);cp_irect old=cp_clip_push(c,r);void *token=cp_scene_scroll_begin(c,7,r,x,y);
 for(unsigned i=0;i<100;i++){float py=r.y+i*12-y;if(py+15<r.y||py>r.y+r.h)continue;unsigned j=(flags&64)&&i==4?5:(flags&64)&&i==5?4:i;row(c,r,x,y,j,mode,mutation);if((flags&32)&&i==7)cp_fill_rect(c,(cp_rect){r.x+12-x,r.y+86-y,20,5},0x804411ee);}
 if(flags&4){cp_irect b={20,20,32,30};if(!cp_scene_record(c,unknown,NULL,b,false,NULL,0,NULL,0))unknown(c,NULL,NULL,0);}
 if(flags&8)cp_scene_direct(c);cp_scene_scroll_end(c,token);cp_clip_pop(c,old);if(flags&16)cp_fill_rect(c,(cp_rect){r.x+3,r.y+20,r.w-10,15},0x7044dd66);
}
static cp_scene_stats frame(fixture *f,float x,float y,unsigned mode,unsigned mutation,unsigned flags){content(&f->b,x,y,mode,mutation,flags);CHECK(cp_scene_begin(f->scene,&f->a));content(&f->a,x,y,mode,mutation,flags);cp_scene_stats stats={0};CHECK(cp_scene_end(f->scene,&stats));equal_pixels(f);return stats;}
static void basics(void){fixture f;open_fixture(&f,160,120,1);cp_scene_stats s=frame(&f,0,0,0,0,16);CHECK(s.scroll_groups==1&&s.scroll_cache_bytes>0&&s.scroll_raster_pixels>0);s=frame(&f,0,2,0,0,16);CHECK(s.scroll_reused==1&&s.scroll_copied_pixels>0);CHECK(s.scroll_raster_pixels<160*4);s=frame(&f,0,2,0,0,16);CHECK(s.scroll_reused==1&&s.scroll_raster_pixels==0&&s.executed==0);s=frame(&f,0,4,0,1,16);CHECK(s.scroll_reused==1&&s.scroll_patch_pixels>0);s=frame(&f,0,4,0,2,16);CHECK(s.scroll_reused==1&&s.scroll_patch_pixels>0&&s.scroll_raster_pixels<160*104);s=frame(&f,0,4,0,2,16|32);s=frame(&f,0,4,0,2,16|64);s=frame(&f,0,4.25f,0,1,16);CHECK(s.scroll_reused==0);s=frame(&f,0,200,0,1,16);CHECK(s.scroll_reused==0);s=frame(&f,0,200,0,1,1);CHECK(s.scroll_reused==0);s=frame(&f,0,202,0,1,3);CHECK(s.scroll_raster_pixels>0);s=frame(&f,0,204,0,1,3);CHECK(s.scroll_reused==1);
 uint64_t allocations=0;for(unsigned i=0;i<30;i++)s=frame(&f,0,(float)(i%12),0,1,16);allocations=s.allocations;for(unsigned i=0;i<60;i++){s=frame(&f,0,(float)(i%12),0,1,16);CHECK(s.allocations==allocations);}CHECK(cp_scene_set_scroll_cache_budget(f.scene,144u*104u*4u));s=frame(&f,0,0,0,0,0);CHECK(s.scroll_cache_bytes==0);CHECK(cp_scene_set_scroll_cache_budget(f.scene,1));s=frame(&f,0,0,0,0,0);CHECK(s.scroll_cache_bytes<=1&&s.scroll_reused==0);CHECK(cp_scene_set_scroll_cache_budget(f.scene,0));s=frame(&f,0,2,0,0,0);CHECK(s.scroll_groups==0&&s.scroll_cache_bytes==0);close_fixture(&f);}
static void primitives(void){fixture f;open_fixture(&f,160,120,1);for(unsigned mode=0;mode<10;mode++){frame(&f,0,0,mode,0,16);unsigned hits=0;for(unsigned i=1;i<35;i++){cp_scene_stats s=frame(&f,mode==9?0:(float)(i%3),(float)i,mode,0,16);hits+=(unsigned)s.scroll_reused;}if(hits<=15)fprintf(stderr,"mode=%u cache_hits=%u\n",mode,hits);CHECK(hits>15);}close_fixture(&f);}
static void random_walk(void){fixture f;open_fixture(&f,240,180,1.5f);unsigned seed=1234567;float x=0,y=0;for(unsigned i=0;i<240;i++){seed=seed*1664525u+1013904223u;int step=(int)((seed>>16)%7)-3;y=fmaxf(0,y+step*2.0f/3);x=(float)((seed>>24)%4)*2/3;frame(&f,x,y,i/40%6,i/30,16);}close_fixture(&f);}
static void fallback(void){fixture f;open_fixture(&f,160,120,1);frame(&f,0,0,0,0,0);calls=0;cp_scene_stats s=frame(&f,0,2,0,0,4);CHECK(calls==2&&s.scroll_reused==0);s=frame(&f,0,3,0,0,8);CHECK(s.fallback&&s.scroll_reused==0);s=frame(&f,0,4,0,0,0);CHECK(s.scroll_reused==0);CHECK(cp_scene_begin(f.scene,&f.a));CHECK(!cp_scene_set_scroll_cache_budget(f.scene,1));cp_clear(&f.a,0xff19232d);CHECK(cp_scene_end(f.scene,NULL));close_fixture(&f);}
static void nested_draw(cp_canvas *c,unsigned frame){cp_clear(c,0xff182838);cp_rect r=viewport(c);cp_irect old=cp_clip_push(c,r);void *outer=cp_scene_scroll_begin(c,1,r,0,0);cp_rect child={r.x+4,r.y+4,r.w-10,r.h-10};cp_irect inner=cp_clip_push(c,child);void *token=cp_scene_scroll_begin(c,2,child,0,(float)frame);for(unsigned i=0;i<20;i++)row(c,child,0,(float)frame,i,0,0);cp_scene_scroll_end(c,token);cp_clip_pop(c,inner);cp_fill_rect(c,(cp_rect){r.x,r.y+30,r.w,10},0x80ffffff);cp_scene_scroll_end(c,outer);cp_clip_pop(c,old);}
static void nesting(void){fixture f;open_fixture(&f,160,120,1);for(unsigned i=0;i<15;i++){nested_draw(&f.b,i);CHECK(cp_scene_begin(f.scene,&f.a));nested_draw(&f.a,i);cp_scene_stats s;CHECK(cp_scene_end(f.scene,&s));equal_pixels(&f);CHECK(s.scroll_groups==2&&s.scroll_fallbacks>=1);}close_fixture(&f);}
static void duplicates_draw(cp_canvas *c,unsigned frame){cp_clear(c,0xff19232d);cp_rect rs[2]={{8,8,66,100},{84,8,66,100}};for(unsigned g=0;g<2;g++){cp_irect old=cp_clip_push(c,rs[g]);void *token=cp_scene_scroll_begin(c,7,rs[g],0,(float)frame);for(unsigned i=0;i<20;i++)row(c,rs[g],0,(float)frame,i,0,g);cp_scene_scroll_end(c,token);cp_clip_pop(c,old);}}
static void safety(void){fixture f;open_fixture(&f,160,120,1);for(unsigned i=0;i<12;i++){duplicates_draw(&f.b,i);CHECK(cp_scene_begin(f.scene,&f.a));duplicates_draw(&f.a,i);cp_scene_stats s;CHECK(cp_scene_end(f.scene,&s));equal_pixels(&f);CHECK(s.scroll_fallbacks>=1);}CHECK(cp_scene_set_scroll_cache_budget(f.scene,100000));for(unsigned i=0;i<10;i++){cp_scene_stats s=frame(&f,0,(float)i,0,0,16);CHECK(s.scroll_cache_bytes<=100000);}CHECK(cp_scene_set_scroll_cache_budget(f.scene,32u*1024u*1024u));cp_clear(&f.b,0xff123456);CHECK(cp_scene_begin(f.scene,&f.a));cp_clear(&f.a,0xff123456);void *tokens[20];for(unsigned i=0;i<20;i++)tokens[i]=cp_scene_scroll_begin(&f.a,100+i,viewport(&f.a),0,0);for(unsigned i=20;i>0;i--)cp_scene_scroll_end(&f.a,tokens[i-1]);cp_scene_stats stats;CHECK(cp_scene_end(f.scene,&stats));equal_pixels(&f);CHECK(stats.scroll_cache_bytes==0);close_fixture(&f);
 open_fixture(&f,320,240,1);f.a.width=f.b.width=160;f.a.height=f.b.height=120;frame(&f,0,0,0,0,0);cp_scene_stats s=frame(&f,0,1,0,0,0);CHECK(s.scroll_reused==1);f.a.width=f.b.width=320;f.a.height=f.b.height=240;s=frame(&f,0,2,0,0,0);CHECK(s.scroll_reused==0);f.a.scale=f.b.scale=2;s=frame(&f,0,2,0,0,0);CHECK(s.scroll_reused==0);s=frame(&f,0,2.5f,0,0,0);CHECK(s.scroll_reused==1);close_fixture(&f);}
typedef struct {float offset;bool group,opaque;} layer_case;
static void paint_alpha(cp_canvas *c,void *user){layer_case *p=user;cp_rect r=viewport(c);if(p->opaque)cp_fill_rect(c,r,0xff19232d);cp_irect old=cp_clip_push(c,r);void *token=p->group?cp_scene_scroll_begin(c,7,r,0,p->offset):NULL;for(unsigned i=0;i<20;i++)row(c,r,0,p->offset,i,0,0);if(p->group)cp_scene_scroll_end(c,token);cp_clip_pop(c,old);}
static void alpha_layers(void){cp_layer a={0},b={0};for(unsigned opaque=0;opaque<2;opaque++)for(unsigned i=0;i<12;i++){layer_case plain={(float)i,false,opaque!=0},group={(float)i,true,opaque!=0};CHECK(cp_layer_render(&a,160,120,1,paint_alpha,&plain));CHECK(cp_layer_render(&b,160,120,1,paint_alpha,&group));CHECK(!memcmp(a.pixels,b.pixels,160*120*4));CHECK(b.pixels[0]==0);if(opaque)CHECK((b.pixels[20*160+20]>>24)==255);}cp_layer_dispose(&a);cp_layer_dispose(&b);}
#ifdef _WIN32
static void native_frame(cp_ui *u,void *user){(void)user;native_ui=u;}
#endif
int main(void){
#ifdef _WIN32
 cp_window_desc d={"Own-window scroll text cache",160,100,false,native_frame,NULL};cp_window_options o=cp_window_default_options();o.hidden=true;cp_window *w=cp_window_open_ex(&d,&o);CHECK(w&&native_ui);
#endif
 basics();primitives();random_walk();fallback();nesting();safety();alpha_layers();
#ifdef _WIN32
 cp_window_destroy(w);
#endif
 printf("Scroll cache checks=%d failures=%d\n",checks,failures);return failures?1:0;}
