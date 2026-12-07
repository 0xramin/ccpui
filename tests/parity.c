#include "c_port_core.h"
#include "c_port_draw.h"
#include "c_port_layout.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
static int numerical(const char *path){
    FILE *f=fopen(path,"r");if(!f)return 2;char line[512];int cases=0,failed=0;
    cp_easing es[]={{CP_LINEAR},{CP_EASE_IN},{CP_EASE_OUT},{CP_EASE_IN_OUT},{CP_CUBIC_BEZIER,0.25f,0.1f,0.25f,1},{CP_CUBIC_BEZIER,1,0,0,1},{CP_CUBIC_BEZIER,0.34f,1.56f,0.64f,1}};
    while(fgets(line,sizeof line,f)){
        if(line[0]=='D'){
            int y,m,d,days,months,weekday;char added[32],shifted[32];
            if(sscanf(line,"D\t%d\t%d\t%d\t%d\t%d\t%d\t%31s\t%31s",&y,&m,&d,&days,&months,&weekday,added,shifted)!=8){failed++;continue;}
            cp_date date;char a[11],b[11];if(!cp_date_make(y,m,d,&date)){failed++;continue;}
            cp_date_format(cp_date_add_days(date,days),a);cp_date_format(cp_date_add_months(date,months),b);
            if(weekday!=cp_date_weekday(date)||strcmp(a,added)||strcmp(b,shifted))failed++;
        }else if(line[0]=='E'){
            int i;float t,value;
            if(sscanf(line,"E\t%d\t%f\t%f",&i,&t,&value)!=3||i<0||i>6){failed++;continue;}
            if(fabsf(cp_easing_at(es[i],t)-value)>2e-6f)failed++;
        }else failed++;
        cases++;
    }
    fclose(f);printf("upstream numerical cases=%d failures=%d\n",cases,failed);return failed?1:0;
}
static int icons(const char *path){
    int rows=((int)cp_icon_count()+19)/20,w=640,h=rows*32;
    uint32_t *pixels=malloc((size_t)w*h*4);cp_canvas c;if(!pixels||!cp_canvas_init(&c,pixels,w,h,w,1))return 2;
    cp_clear(&c,0xff10151e);
    for(size_t i=0;i<cp_icon_count();i++)if(!cp_icon_draw(&c,cp_icon_at(i),(cp_rect){(float)(i%20*32+4),(float)(i/20*32+4),24,24},0xbfedf4fa))return 3;
    FILE *f=fopen(path,"wb");if(!f)return 2;
    bool ok=fwrite(pixels,4,(size_t)w*h,f)==(size_t)w*h;fclose(f);free(pixels);return ok?0:4;
}
static int shapes(const char *path){
    FILE *f=fopen(path,"wb");if(!f)return 2;
    for(int scale=1;scale<=2;scale++){
        int w=640*scale,h=480*scale;uint32_t *pixels=malloc((size_t)w*h*4);cp_canvas c;
        if(!pixels||!cp_canvas_init(&c,pixels,w,h,w,(float)scale))return 2;cp_clear(&c,0xff10151e);
        cp_fill_rect(&c,(cp_rect){10.25f,10.75f,100.5f,50.5f},0x80ff6633);
        cp_round_rect(&c,(cp_rect){140.25f,10.75f,100.5f,50.5f},(float[]){2,16,24,8},0xcc69b8ff);
        cp_stroke outline[8];cp_stroke_rounded((cp_rect){10,95,120,70},14,outline);cp_stroke_draw(&c,outline,8,2.5f,0x99ffffff);
        cp_shadow(&c,(cp_rect){180,100,100,60},10,9,0xaa000000);cp_rounded(&c,(cp_rect){180,100,100,60},10,0xffee8877);
        cp_point poly[]={{320.25f,10.5f},{420.75f,35.25f},{400.5f,100.25f},{300.25f,80.75f}};cp_polygon(&c,poly,4,0x9f9933ff);
        cp_fill_rect(&c,(cp_rect){10,200,100,80},0xffffffff);cp_round_corners(&c,(cp_rect){10,200,100,80},20,0x80446688);
        uint8_t rgba[]={255,0,0,255,0,255,0,128,0,0,255,64,255,255,255,255};cp_image(&c,(cp_rect){160,220,116,63},rgba,2,2,8,1);
        cp_irect old=cp_clip_push(&c,(cp_rect){300.5f,200.5f,40.5f,40.5f});cp_rounded(&c,(cp_rect){280,190,100,100},10,0x88aaddff);cp_clip_pop(&c,old);
        if(fwrite(pixels,4,(size_t)w*h,f)!=(size_t)w*h)return 3;free(pixels);
    }
    fclose(f);return 0;
}
static int layers(const char *path){
    FILE *f=fopen(path,"wb");if(!f)return 2;
    for(int scale=1;scale<=2;scale++){
        int w=320*scale,h=240*scale;uint32_t *pixels=malloc((size_t)w*h*4);cp_canvas c;
        if(!pixels||!cp_canvas_init(&c,pixels,w,h,w,(float)scale))return 2;cp_clear(&c,0xff10151e);
        cp_checker(&c,(cp_rect){0,0,320,240},9,0xff334455,0xff778899);
        cp_rounded(&c,(cp_rect){20,20,120,80},12,0xff69b8ff);cp_fill_rect(&c,(cp_rect){30,40,90,25},0x99ff6600);
        cp_capture saved={0};if(!cp_capture_into(&c,(cp_rect){20,20,120,80},&saved))return 2;
        cp_fill_rect(&c,(cp_rect){20,20,120,80},0xff223344);if(!cp_capture_blend(&c,&saved,12,0.63f,0.87f))return 2;
        if(!cp_capture_into(&c,(cp_rect){160.25f,30.75f,120.5f,90.25f},&saved))return 2;
        cp_fill_rect(&c,(cp_rect){150,20,150,120},0xff000000);
        cp_capture_restore(&c,&saved,0x99772211);
        if(!cp_capture_into(&c,(cp_rect){-15,150,180,110},&saved))return 2;
        cp_fill_rect(&c,(cp_rect){0,150,165,90},0xff445566);if(!cp_capture_blend(&c,&saved,8,0.5f,1))return 2;
        cp_capture_dispose(&saved);if(fwrite(pixels,4,(size_t)w*h,f)!=(size_t)w*h)return 3;free(pixels);
    }fclose(f);return 0;
}
static int layout(const char *path){
    FILE *f=fopen(path,"r");if(!f)return 2;cp_rect rects[2][3]={0};
    for(int mode=0;mode<2;mode++){
        cp_boxes b;if(!cp_boxes_init(&b,8)||!cp_boxes_begin(&b,(cp_rect){0,0,300,200}))return 2;
        cp_box_style row=cp_style(CP_ROW);row.width=cp_fixed(mode?200.0f:300.0f);row.height=cp_fixed(mode?50.0f:100.0f);
        if(!mode){row.padding=(cp_edges){10,10,10,10};row.gap=8;}
        cp_box_open(&b,row);uint32_t ids[3];
        for(int i=0;i<(mode?2:3);i++){
            cp_box_style s=cp_style(CP_COLUMN);
            s.width=!mode&&i==0?cp_fixed(40):cp_grow(!mode&&i==2?2.0f:1.0f);s.height=cp_fixed(mode?10.0f:20.0f+i*10.0f);
            if(mode&&i==0)s.max_width=30;ids[i]=cp_box_leaf(&b,s,0,0);
        }
        cp_box_close(&b);if(!cp_boxes_layout(&b))return 2;
        for(int i=0;i<(mode?2:3);i++)rects[mode][i]=b.nodes[ids[i]].rect;cp_boxes_dispose(&b);
    }
    int mode,index,failures=0,cases=0;float x,y,w,h;
    while(fscanf(f,"%d\t%d\t%f\t%f\t%f\t%f",&mode,&index,&x,&y,&w,&h)==6){
        if(mode<0||mode>1||index<0||index>2){fclose(f);return 2;}
        cp_rect r=rects[mode][index];if(fabsf(r.x-x)>0.0001f||fabsf(r.y-y)>0.0001f||fabsf(r.w-w)>0.0001f||fabsf(r.h-h)>0.0001f)failures++;cases++;
    }
    fclose(f);printf("upstream layout boxes=%d failures=%d\n",cases,failures);return cases==5&&!failures?0:1;
}
int main(int argc,char **argv){
    if(argc!=3)return 2;if(strcmp(argv[1],"core")==0)return numerical(argv[2]);if(strcmp(argv[1],"icons")==0)return icons(argv[2]);if(strcmp(argv[1],"shapes")==0)return shapes(argv[2]);if(strcmp(argv[1],"layers")==0)return layers(argv[2]);if(strcmp(argv[1],"layout")==0)return layout(argv[2]);return 2;
}
