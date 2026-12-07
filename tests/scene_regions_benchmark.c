/* Optional CPU-only throughput experiment. This is not a displayed FPS or a
 * comparison against original CPUI/CUI. --serial isolates damage handling. */
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "c_port_scene.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static double now(void){LARGE_INTEGER n,f;QueryPerformanceCounter(&n);QueryPerformanceFrequency(&f);return (double)n.QuadPart/f.QuadPart;}
static void paint(cp_canvas *c,unsigned frame){cp_clear(c,0xff10151e);for(int i=0;i<300;i++){float x=8+(float)(i%20)*79,y=8+(float)(i/20)*77;cp_rounded(c,(cp_rect){x,y,70,65},7,0xff253142);cp_fill_rect(c,(cp_rect){x+8,y+12,50,5},0xff69b8ff);cp_fill_rect(c,(cp_rect){x+8,y+27,35,3},0xff9aaec3);}
    cp_fill_rect(c,(cp_rect){15+(float)(frame%3),15,12,12},0xffeeeeee);cp_fill_rect(c,(cp_rect){1575-(float)(frame%3),1175,12,12},0xffffaa22);
}
int main(int argc,char **argv){enum{W=1600,H=1200,N=300};size_t bytes=(size_t)W*H*4;uint32_t *a=malloc(bytes),*b=malloc(bytes);if(!a||!b){free(a);free(b);return 2;}cp_canvas direct,cached;cp_canvas_init(&direct,a,W,H,W,1);cp_canvas_init(&cached,b,W,H,W,1);cp_scene *scene=cp_scene_create();if(!scene){free(a);free(b);return 2;}if(argc>1&&!strcmp(argv[1],"--serial"))cp_scene_set_threads(scene,1);cp_scene_stats st={0};
    for(unsigned i=0;i<5;i++){paint(&direct,i);cp_scene_begin(scene,&cached);paint(&cached,i);if(!cp_scene_end(scene,&st))return 3;}
    double start=now();for(unsigned i=0;i<N;i++)paint(&direct,i);double full=now()-start;uint64_t area=0;size_t executed=0;start=now();for(unsigned i=0;i<N;i++){cp_scene_begin(scene,&cached);paint(&cached,i);if(!cp_scene_end(scene,&st))return 3;area+=st.raster_pixels;executed+=st.executed;}double retained=now()-start;bool equal=!memcmp(a,b,bytes);
    printf("{\"scope\":\"C port CPU offscreen far-corner animation only\",\"frames\":300,\"direct_ms\":%.6f,\"cached_ms\":%.6f,\"mean_executed_commands\":%.3f,",full*1000/N,retained*1000/N,(double)executed/N);
#ifdef CP_SCENE_BASELINE
    printf("\"mean_raster_pixels\":null,");
#else
    printf("\"mean_raster_pixels\":%.3f,",(double)area/N);
#endif
    printf("\"pixels_equal\":%s}\n",equal?"true":"false");cp_scene_dispose(scene);free(a);free(b);return equal?0:4;
}
