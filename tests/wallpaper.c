#include "c_port_wallpaper.h"
#include "c_port_scene.h"
#include "c_port_draw.h"
#include <stdio.h>
#include <string.h>
#include <math.h>
static int checks,failures;
#define CHECK(x) do{checks++;if(!(x)){if(failures<15)fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);failures++;}}while(0)
static uint32_t direct[160*128],cached[160*128];
static void draw(cp_canvas *c,cp_wallpaper *w){
    cp_clear(c,0xff102030);
    CHECK(cp_wallpaper_surface(c,w,(cp_rect){-2,3,45,30},0,0xffcadbea));
    cp_irect clip=cp_clip_push(c,(cp_rect){26,22,44,35});
    CHECK(cp_wallpaper_surface(c,w,(cp_rect){20.5f,19.5f,53,41},8,0xff2a4b7c));
    cp_clip_pop(c,clip);
}
int main(int argc,char **argv){
    FILE *file=argc>1?fopen(argv[1],"wb"):NULL;if(argc>1&&!file)return 2;
    uint8_t rgba[7*3*4];for(int i=0;i<21;i++){rgba[i*4]=(uint8_t)(i*37);rgba[i*4+1]=(uint8_t)(i*71);rgba[i*4+2]=(uint8_t)(i*113);rgba[i*4+3]=(uint8_t)(i*17);}
    CHECK(!cp_wallpaper_create(0,3,rgba,sizeof rgba,1,CP_WALL_FILL));
    CHECK(!cp_wallpaper_create(7,3,rgba,1,1,CP_WALL_FILL));
    CHECK(!cp_wallpaper_create(7,3,rgba,sizeof rgba,NAN,CP_WALL_FILL));
    CHECK(!cp_wallpaper_create(7,3,rgba,sizeof rgba,1,(cp_wall_fit)4));
    const float scales[]={1,1.5f,2},opacities[]={0,.43f,1};
    for(int si=0;si<3;si++)for(int fit=0;fit<4;fit++)for(int oi=0;oi<3;oi++){
        cp_canvas a,b;int width=(int)(80*scales[si]),height=(int)(64*scales[si]);size_t bytes=(size_t)width*height*4;
        cp_canvas_init(&a,direct,width,height,width,scales[si]);cp_canvas_init(&b,cached,width,height,width,scales[si]);
        cp_wallpaper *w=cp_wallpaper_create(7,3,rgba,sizeof rgba,opacities[oi],(cp_wall_fit)fit);CHECK(w!=NULL);
        draw(&a,w);if(file)CHECK(fwrite(direct,1,bytes,file)==bytes);
        cp_scene *scene=cp_scene_create();CHECK(scene!=NULL);
        for(int frame=0;frame<3;frame++){cp_scene_stats stats={0};CHECK(cp_scene_begin(scene,&b));draw(&b,w);CHECK(cp_scene_end(scene,&stats));CHECK(!memcmp(direct,cached,bytes));if(frame)CHECK(!stats.executed);}
        /* Resizing and DPI changes recompute mapping, and invalidate cached output. */
        cp_canvas_init(&a,direct,99,77,99,1.5f);cp_canvas_init(&b,cached,99,77,99,1.5f);draw(&a,w);CHECK(cp_scene_begin(scene,&b));draw(&b,w);CHECK(cp_scene_end(scene,NULL));CHECK(!memcmp(direct,cached,99*77*4));
        CHECK(!cp_wallpaper_surface(&a,w,(cp_rect){NAN,0,1,1},0,0));
        cp_scene_dispose(scene);cp_wallpaper_destroy(w);
    }
    if(file)CHECK(!fclose(file));printf("wallpaper checks=%d failures=%d\n",checks,failures);return failures?1:0;
}
