#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "c_port_scene.h"
#include "c_port_draw.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static double seconds(void){LARGE_INTEGER n,f;QueryPerformanceCounter(&n);QueryPerformanceFrequency(&f);return (double)n.QuadPart/f.QuadPart;}
static void paint(cp_canvas *c,unsigned frame,int mode){
    cp_clear(c,0xff10151e);
    for(int i=0;i<300;i++){
        float x=8+(float)(i%20)*79,y=8+(float)(i/20)*77;
        if(mode==2)x+=(float)(frame%3);
        cp_rounded(c,(cp_rect){x,y,70,65},7,0xff253142);
        cp_fill_rect(c,(cp_rect){x+8,y+12,50,5},0xff69b8ff);
        cp_fill_rect(c,(cp_rect){x+8,y+27,35,3},0xff9aaec3);
    }
    float x=mode==0?10:10+(float)(frame%500);
    cp_circle(c,(cp_point){x,1185},5,0xff69b8ff);
}
int main(void){
    const char *thread_env=getenv("CP_BENCH_THREADS");unsigned threads=thread_env?(unsigned)strtoul(thread_env,NULL,10):0;
#ifndef CP_SCENE_BASELINE
    const char *tile_env=getenv("CP_BENCH_TILES");
#endif
    enum {W=1600,H=1200,N=300};size_t bytes=(size_t)W*H*4;uint32_t *a=malloc(bytes),*b=malloc(bytes);if(!a||!b)return 2;
    cp_canvas direct,cached;cp_canvas_init(&direct,a,W,H,W,1);cp_canvas_init(&cached,b,W,H,W,1);
    puts("{\"scope\":\"C port only; CPU offscreen throughput; not presentation FPS or a CPUI comparison\",\"width\":1600,\"height\":1200,\"frames\":300,\"cases\":[");
    for(int mode=0;mode<3;mode++){
        cp_scene *s=cp_scene_create();if(!s)return 2;cp_scene_stats stats={0};cp_scene_set_threads(s,threads);
#ifndef CP_SCENE_BASELINE
        if(tile_env&&!cp_scene_set_tile_size(s,(unsigned)strtoul(tile_env,NULL,10)))return 5;
#endif
        /* Equal warmup and identical final pixels, including cache overhead. */
        for(unsigned i=0;i<5;i++){paint(&direct,i,mode);cp_scene_begin(s,&cached);paint(&cached,i,mode);if(!cp_scene_end(s,&stats))return 3;}
        double start=seconds();for(unsigned i=0;i<N;i++)paint(&direct,i,mode);double full=seconds()-start;
        size_t executed=0;
#ifndef CP_SCENE_BASELINE
        size_t regions=0;uint64_t raster_pixels=0;
#endif
        start=seconds();for(unsigned i=0;i<N;i++){cp_scene_begin(s,&cached);paint(&cached,i,mode);if(!cp_scene_end(s,&stats))return 3;executed+=stats.executed;
#ifndef CP_SCENE_BASELINE
            regions+=stats.regions;raster_pixels+=stats.raster_pixels;
#endif
        }double retained=seconds()-start;
        bool equal=!memcmp(a,b,bytes);printf("%s{\"mode\":\"%s\",\"full_ms_per_frame\":%.6f,\"cached_ms_per_frame\":%.6f,\"speedup\":%.3f,\"mean_executed_commands\":%.3f,\"pixels_equal\":%s",mode?",\n":"",mode==0?"unchanged":mode==1?"small_animation":"all_cards_move",full*1000/N,retained*1000/N,full/retained,(double)executed/N,equal?"true":"false");
#ifndef CP_SCENE_BASELINE
        printf(",\"mean_regions\":%.3f,\"mean_raster_pixels\":%.3f",(double)regions/N,(double)raster_pixels/N);
#endif
        putchar('}');
        cp_scene_dispose(s);if(!equal)return 4;
    }
    puts("\n]}");free(a);free(b);return 0;
}
