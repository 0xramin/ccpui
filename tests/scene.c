#include "c_port_scene.h"
#include "c_port_draw.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static int checks,failures;
#define CHECK(x) do{checks++;if(!(x)){if(failures<10)fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);failures++;}}while(0)
static uint32_t seed=1234567;
static uint32_t next(void){seed=seed*1664525u+1013904223u;return seed;}
static void scene(cp_canvas *c,unsigned frame){
    cp_clear(c,0xff19232d);cp_fill_rect(c,(cp_rect){0,0,96,72},0xff121820);
    cp_irect clip=cp_clip_push(c,(cp_rect){3.25f,2.5f,90.5f,67.5f});
    for(int i=0;i<15;i++){
        float x=(float)(i*11%83),y=(float)(i*7%61);uint32_t color=0x9f001234+(unsigned)i*0x1234;
        if(i==7){x+=(float)(frame%13);color^=(frame/10)%256;}
        cp_rounded(c,(cp_rect){x,y,20,16},3,color);
    }
    cp_point poly[]={{45,6},{70,14},{56,32}};cp_polygon(c,poly,3,0x88ff8822);
    cp_stroke strokes[]={{CP_STROKE_LINE,8,50,45,65,0},{CP_STROKE_CIRCLE,25,55,8,0,0}};cp_stroke_draw(c,strokes,2,2,0xaaffffff);
    cp_shadow(c,(cp_rect){55,40,25,22},4,3,0x88000000);cp_round_corners(c,(cp_rect){55,40,25,22},5,0xff99aabb);
    cp_line(c,(cp_point){1,2},(cp_point){90,68},1.5f,0x4488ffff);
    uint8_t image[]={255,0,0,255,0,255,0,128,0,0,255,64,255,255,255,255};cp_image(c,(cp_rect){55,45,20,16},image,2,2,8,0.7f);
    cp_checker(c,(cp_rect){3,50,20,17},3,0xff112233,0x88443322);
    if(frame%5)cp_circle(c,(cp_point){35,36},5,0xff00ff00);
    cp_clip_pop(c,clip);
}
static void random_scene(cp_canvas *c,const unsigned *data){
    cp_clear(c,0xff102030);
    for(int i=0;i<60;i++){
        unsigned v=data[i];cp_rect rect={(float)(v%96)-8,(float)((v>>8)%72)-8,5+(float)((v>>16)%30),5+(float)((v>>24)%25)};
        cp_irect clip=c->clip;if(v&0x800000)clip=cp_clip_push(c,(cp_rect){10,10,75,55});
        if(v&1)cp_fill_rect(c,rect,(v&4)?v|0xff000000:v|0x80000000);else cp_rounded(c,rect,(float)(v%12),v|0x99000000);
        cp_clip_pop(c,clip);
    }
}
static void differential(void){
    for(int scale=1;scale<=2;scale++){
        int width=96*scale,height=72*scale,stride=width+7;size_t bytes=(size_t)stride*height*4;
        uint32_t *a=malloc(bytes),*b=malloc(bytes);CHECK(a&&b);if(!a||!b)exit(2);memset(a,0x5a,bytes);memset(b,0x5a,bytes);
        cp_canvas full,cached;cp_canvas_init(&full,a,width,height,stride,(float)scale);cp_canvas_init(&cached,b,width,height,stride,(float)scale);
        cp_scene *s=cp_scene_create();CHECK(s!=NULL);if(scale==2)cp_scene_set_threads(s,2);cp_scene_stats stats={0};
        for(unsigned frame=0;frame<100;frame++){
            scene(&full,frame);CHECK(cp_scene_begin(s,&cached));scene(&cached,frame);CHECK(cp_scene_end(s,&stats));CHECK(!memcmp(a,b,bytes));
            CHECK(cp_scene_begin(s,&cached));scene(&cached,frame);CHECK(cp_scene_end(s,&stats));CHECK(stats.executed==0&&stats.skipped==stats.commands);CHECK(!memcmp(a,b,bytes));
        }
        unsigned data[60];for(int i=0;i<60;i++)data[i]=next();
        for(int frame=0;frame<300;frame++){
            data[next()%60]=next();random_scene(&full,data);CHECK(cp_scene_begin(s,&cached));random_scene(&cached,data);CHECK(cp_scene_end(s,&stats));CHECK(!memcmp(a,b,bytes));
        }
        uint64_t allocations=stats.allocations;
        /* Warm both retained buffers, then stable frames must allocate nothing. */
        for(int frame=0;frame<1000;frame++){CHECK(cp_scene_begin(s,&cached));random_scene(&cached,data);CHECK(cp_scene_end(s,&stats));CHECK(!stats.executed);if(frame==1)allocations=stats.allocations;else if(frame>1)CHECK(stats.allocations==allocations);}
        CHECK(cp_scene_begin(s,&cached));scene(&cached,999);cp_capture capture={0};CHECK(cp_capture_into(&cached,(cp_rect){0,0,96,72},&capture));CHECK(cp_scene_end(s,&stats)&&stats.fallback);scene(&full,999);CHECK(!memcmp(a,b,bytes));cp_capture_dispose(&capture);
        cp_scene_invalidate(s);CHECK(cp_scene_begin(s,&cached));scene(&cached,999);CHECK(cp_scene_end(s,&stats)&&stats.executed>0);CHECK(!memcmp(a,b,bytes));
        cp_scene_dispose(s);free(a);free(b);
    }
}
int main(void){differential();printf("scene differential checks=%d failures=%d\n",checks,failures);return failures?1:0;}
