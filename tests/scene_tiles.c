#include "c_port_scene.h"
#include "c_port_draw.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif
static int checks,failures;
#define CHECK(x) do{checks++;if(!(x)){if(failures<20)fprintf(stderr,"FAIL line=%d: %s\n",__LINE__,#x);failures++;}}while(0)
typedef struct {cp_canvas canvas;uint32_t *pixels;size_t bytes;} surface;
static surface make(int width,int height,int padding,float scale){surface s={0};s.bytes=(size_t)(width+padding)*height*4;s.pixels=malloc(s.bytes);if(s.pixels){memset(s.pixels,0x5a,s.bytes);cp_canvas_init(&s.canvas,s.pixels,width,height,width+padding,scale);}return s;}
static void paint(cp_canvas *c,unsigned frame){float inv=1/c->scale;cp_clear(c,0xff172332);cp_rounded(c,(cp_rect){250*inv,190*inv,480*inv,350*inv},18*inv,0x8877aaff);
    cp_fill_rect(c,(cp_rect){(12+(frame%3))*inv,12*inv,24*inv,24*inv},0xffeeeeee);
    cp_fill_rect(c,(cp_rect){(c->width-42-(frame%3))*inv,(c->height-42)*inv,24*inv,24*inv},0xff88bb22);
}
static void disjoint(void){for(int scale=1;scale<=2;scale++){surface direct=make(1024,768,11,(float)scale),cached=make(1024,768,11,(float)scale),other=make(1024,768,11,(float)scale);CHECK(direct.pixels&&cached.pixels&&other.pixels);if(!direct.pixels||!cached.pixels||!other.pixels)exit(2);
    cp_scene *s=cp_scene_create();CHECK(s!=NULL);CHECK(cp_scene_set_tile_size(s,64));CHECK(!cp_scene_set_tile_size(s,15));cp_scene_set_threads(s,4);cp_scene_stats st={0};
    CHECK(cp_scene_begin(s,&cached.canvas));CHECK(!cp_scene_set_tile_size(s,32));paint(&cached.canvas,0);CHECK(cp_scene_end(s,&st));paint(&direct.canvas,0);CHECK(!memcmp(direct.pixels,cached.pixels,direct.bytes));
    for(unsigned frame=1;frame<100;frame++){paint(&direct.canvas,frame);CHECK(cp_scene_begin(s,&cached.canvas));paint(&cached.canvas,frame);CHECK(cp_scene_end(s,&st));CHECK(!memcmp(direct.pixels,cached.pixels,direct.bytes));CHECK(st.regions>=2&&!st.tile_fallback);uint64_t union_pixels=(uint64_t)(st.damage.x1-st.damage.x0)*(uint64_t)(st.damage.y1-st.damage.y0);CHECK(st.raster_pixels<union_pixels/10);CHECK(st.dirty_tiles<=8);
#ifdef _WIN32
        CHECK(st.workers==4);
#else
        CHECK(st.workers==1);
#endif
    }
    uint64_t allocations=st.allocations;cp_scene_worker_stats pool=cp_scene_workers_stats();
    for(int i=0;i<200;i++){CHECK(cp_scene_begin(s,&cached.canvas));paint(&cached.canvas,99);CHECK(cp_scene_end(s,&st));CHECK(!st.executed&&!st.regions&&!st.raster_pixels);CHECK(st.allocations==allocations);}CHECK(cp_scene_workers_stats().creations==pool.creations);
    CHECK(cp_scene_replay(s,&other.canvas));CHECK(!memcmp(direct.pixels,other.pixels,direct.bytes));CHECK(cp_scene_set_tile_size(s,0));CHECK(cp_scene_begin(s,&cached.canvas));paint(&cached.canvas,100);CHECK(cp_scene_end(s,&st));CHECK(st.regions==1&&st.raster_pixels==(uint64_t)(st.damage.x1-st.damage.x0)*(uint64_t)(st.damage.y1-st.damage.y0));paint(&direct.canvas,100);CHECK(!memcmp(direct.pixels,cached.pixels,direct.bytes));
    cp_scene_dispose(s);free(direct.pixels);free(cached.pixels);free(other.pixels);
}}
static void custom_draw(cp_canvas *c,void *user,const void *payload,size_t bytes){(void)payload;(void)bytes;(*(unsigned *)user)++;cp_fill_rect(c,(cp_rect){350,250,120,100},0x88773322);}
static void serial_callbacks(void){surface a=make(1024,768,0,1);cp_scene *s=cp_scene_create();cp_scene_set_threads(s,8);unsigned calls=0;cp_scene_stats st={0};for(unsigned frame=0;frame<3;frame++){CHECK(cp_scene_begin(s,&a.canvas));paint(&a.canvas,frame);CHECK(cp_scene_record(&a.canvas,custom_draw,&calls,(cp_irect){350,250,470,350},false,NULL,0,NULL,0));CHECK(cp_scene_end(s,&st));CHECK(calls==frame+1&&st.workers==1);if(frame)CHECK(st.tile_fallback&&st.regions==1);}cp_scene_dispose(s);free(a.pixels);}
static void checker(cp_canvas *c,unsigned frame){cp_clear(c,0xff102030);for(unsigned i=0;i<200;i++)cp_fill_rect(c,(cp_rect){(float)(i%32*32),(float)(i/32*32),2,2},frame?0xffaabbcc:0xff112233);}
static void fragmentation(void){surface a=make(1024,1024,0,1),b=make(1024,1024,0,1);cp_scene *s=cp_scene_create();CHECK(cp_scene_set_tile_size(s,16));cp_scene_stats st;CHECK(cp_scene_begin(s,&b.canvas));checker(&b.canvas,0);CHECK(cp_scene_end(s,&st));CHECK(cp_scene_begin(s,&b.canvas));checker(&b.canvas,1);CHECK(cp_scene_end(s,&st));checker(&a.canvas,1);CHECK(st.tile_fallback&&st.regions==1);CHECK(!memcmp(a.pixels,b.pixels,a.bytes));cp_scene_dispose(s);free(a.pixels);free(b.pixels);}
#ifdef _WIN32
typedef struct {unsigned failures;} concurrent;
static DWORD WINAPI concurrent_run(void *data){concurrent *result=data;surface a=make(640,384,0,1),b=make(640,384,0,1);cp_scene *s=cp_scene_create();if(!a.pixels||!b.pixels||!s){result->failures++;free(a.pixels);free(b.pixels);cp_scene_dispose(s);return 0;}cp_scene_set_threads(s,4);for(unsigned frame=0;frame<100;frame++){cp_clear(&a.canvas,0xff102030+frame);cp_rounded(&a.canvas,(cp_rect){10,10,500,300},20,0x9988aaff);cp_scene_begin(s,&b.canvas);cp_clear(&b.canvas,0xff102030+frame);cp_rounded(&b.canvas,(cp_rect){10,10,500,300},20,0x9988aaff);if(!cp_scene_end(s,NULL)||memcmp(a.pixels,b.pixels,a.bytes))result->failures++;}cp_scene_dispose(s);free(a.pixels);free(b.pixels);return 0;}
static void concurrency(void){concurrent results[2]={{0}};HANDLE handles[2]={0};for(int i=0;i<2;i++){handles[i]=CreateThread(NULL,0,concurrent_run,results+i,0,NULL);CHECK(handles[i]!=NULL);}for(int i=0;i<2;i++)if(handles[i]){CHECK(WaitForSingleObject(handles[i],30000)==WAIT_OBJECT_0);CloseHandle(handles[i]);CHECK(!results[i].failures);}}
#else
static void concurrency(void){}
#endif
static void mostly_dirty_paint(cp_canvas *c,unsigned frame){cp_clear(c,0xff172332);cp_fill_rect(c,(cp_rect){8,8,1000,880},0xff202030+frame);cp_fill_rect(c,(cp_rect){8,1004,12,12},0xff89abcd+frame);}
static void marginal_tiles(void){
    surface a=make(1024,1024,0,1),b=make(1024,1024,0,1);cp_scene *plain=cp_scene_create(),*tiled=cp_scene_create();CHECK(plain&&tiled);if(!plain||!tiled){cp_scene_dispose(plain);cp_scene_dispose(tiled);free(a.pixels);free(b.pixels);return;}
    CHECK(cp_scene_set_tile_size(plain,0));cp_scene_set_threads(plain,8);cp_scene_set_threads(tiled,8);
    for(unsigned frame=0;frame<4;frame++){cp_scene_stats x={0},y={0};CHECK(cp_scene_begin(plain,&a.canvas));mostly_dirty_paint(&a.canvas,frame);CHECK(cp_scene_end(plain,&x));CHECK(cp_scene_begin(tiled,&b.canvas));mostly_dirty_paint(&b.canvas,frame);CHECK(cp_scene_end(tiled,&y));CHECK(!memcmp(a.pixels,b.pixels,a.bytes));if(frame){CHECK(y.regions==1);CHECK(y.raster_pixels==x.raster_pixels);CHECK(y.executed==x.executed);}}
    cp_scene_dispose(plain);cp_scene_dispose(tiled);free(a.pixels);free(b.pixels);
}
static void pool_bound(void){surface a=make(512,512,0,1);cp_scene *s=cp_scene_create();cp_scene_set_threads(s,999);cp_scene_stats st={0};CHECK(cp_scene_begin(s,&a.canvas));cp_clear(&a.canvas,0xff172332);CHECK(cp_scene_end(s,&st));CHECK(st.workers>=1&&st.workers<=16);
#ifdef _WIN32
    CHECK(cp_scene_workers_stats().objects<=15);
#endif
    cp_scene_dispose(s);free(a.pixels);
}
int main(void){cp_scene_workers_trim();CHECK(cp_scene_workers_stats().objects==0);disjoint();serial_callbacks();fragmentation();concurrency();marginal_tiles();pool_bound();cp_scene_worker_stats st=cp_scene_workers_stats();CHECK(st.objects<=15);cp_scene_workers_trim();CHECK(cp_scene_workers_stats().objects==0);printf("scene tile/worker checks=%d failures=%d helper_creations=%llu\n",checks,failures,(unsigned long long)st.creations);return failures?1:0;}
