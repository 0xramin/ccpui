#include "c_port.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
static int checks,failures;
#define CHECK(x) do{checks++;if(!(x)){fprintf(stderr,"FAIL line %d: %s\n",__LINE__,#x);failures++;}}while(0)
static void render_tests(void){
    uint32_t storage[2+32*32+2];for(size_t i=0;i<sizeof storage/sizeof *storage;i++)storage[i]=0x12345678;
    cp_canvas c;CHECK(!cp_canvas_init(&c,storage,0,32,32,1));CHECK(!cp_canvas_init(&c,storage,32,32,31,1));
    CHECK(!cp_canvas_init(&c,storage,32,32,32,NAN));CHECK(cp_canvas_init(&c,storage+2,32,32,32,1));
    cp_clear(&c,0);CHECK(c.pixels[0]==0xff000000);
    cp_fill_rect(&c,(cp_rect){1,2,3,4},0xffffffff);
    CHECK(c.pixels[2*32+1]==0xffffffff);CHECK(c.pixels[2*32+4]==0xff000000);
    cp_fill_rect(&c,(cp_rect){10,10,1,1},0x80ff0000);CHECK(c.pixels[10*32+10]==0xff800000);
    cp_fill_rect(&c,(cp_rect){10,10,1,1},0);CHECK(c.pixels[10*32+10]==0xff800000);
    cp_irect old=cp_clip_push(&c,(cp_rect){8,8,2,2});cp_fill_rect(&c,(cp_rect){-100,-100,1000,1000},0xff00ff00);
    CHECK(c.pixels[8*32+8]==0xff00ff00);CHECK(c.pixels[8*32+7]==0xff000000);cp_clip_pop(&c,old);
    cp_clear(&c,0);cp_rounded(&c,(cp_rect){2,2,28,28},8,0xffffffff);
    CHECK(c.pixels[2*32+2]==0xff000000);CHECK(c.pixels[16*32+16]==0xffffffff);
    CHECK(c.pixels[2*32+16]==0xffffffff);
    for(int y=0;y<32;y++)for(int x=0;x<32;x++)CHECK(c.pixels[y*32+x]==c.pixels[y*32+31-x]);
    cp_clear(&c,0);cp_line(&c,(cp_point){4,16},(cp_point){28,16},4,0xffffffff);
    CHECK(c.pixels[16*32+16]==0xffffffff);CHECK(c.pixels[4*32+16]==0xff000000);
    cp_circle(&c,(cp_point){16,16},5,0xffff0000);CHECK(c.pixels[16*32+16]==0xffff0000);
    uint8_t rgba[8]={255,0,0,255,0,255,0,128};cp_clear(&c,0);
    cp_image(&c,(cp_rect){0,0,4,2},rgba,2,1,8,1);
    CHECK(c.pixels[0]==0xffff0000);CHECK(c.pixels[3]==0xff008000);CHECK(c.pixels[4]==0xff000000);
    cp_fill_rect(&c,(cp_rect){NAN,0,1,1},0xffffffff);cp_rounded(&c,(cp_rect){1,1,INFINITY,3},3,0xffffffff);
    cp_line(&c,(cp_point){NAN,0},(cp_point){1,1},1,0xffffffff);
    CHECK(storage[0]==0x12345678&&storage[1]==0x12345678&&storage[1026]==0x12345678&&storage[1027]==0x12345678);
    uint32_t padded[12];for(int i=0;i<12;i++)padded[i]=0x12345678;
    CHECK(cp_canvas_init(&c,padded,2,3,4,2));cp_clear(&c,0xffabcdef);
    CHECK(padded[2]==0x12345678&&padded[3]==0x12345678&&padded[10]==0x12345678);
    cp_fill_rect(&c,(cp_rect){0,0,0.5f,0.5f},0xffffffff);CHECK(padded[0]==0xffffffff&&padded[1]==0xffabcdef);
}
static void ui_tests(void){
    uint32_t p[100*100];cp_canvas c;cp_canvas_init(&c,p,100,100,100,1);cp_ui u;cp_ui_init(&u,NULL,NULL);
    cp_rect r={5,5,80,30};cp_input in={0};in.mouse_x=10;in.mouse_y=10;in.down=true;in.pressed=true;
    cp_ui_begin(&u,&c,&in,0,0.016f);CHECK(!cp_button(&u,1,r,"button"));cp_ui_end(&u);CHECK(u.focus==1&&u.active==1);
    in=(cp_input){0};in.mouse_x=10;in.mouse_y=10;in.released=true;
    cp_ui_begin(&u,&c,&in,0,0.016f);CHECK(cp_button(&u,1,r,"button"));cp_ui_end(&u);CHECK(u.active==0);
    in=(cp_input){0};in.activate=true;bool checked=false;
    cp_ui_begin(&u,&c,&in,0,0.016f);CHECK(cp_checkbox(&u,1,r,"check",&checked));cp_ui_end(&u);CHECK(checked);
    u.focus=2;char s[32]="a\xd8\xb3";
    in=(cp_input){0};in.backspace=true;
    cp_ui_begin(&u,&c,&in,0,0.016f);CHECK(cp_text_input(&u,2,r,s,sizeof s));cp_ui_end(&u);CHECK(strcmp(s,"a")==0);
    in=(cp_input){0};strcpy(in.text,"\xf0\x9f\x98\x80");
    cp_ui_begin(&u,&c,&in,0,0.016f);CHECK(cp_text_input(&u,2,r,s,sizeof s));cp_ui_end(&u);CHECK(strlen(s)==5);
    in=(cp_input){0};in.backspace=true;cp_ui_begin(&u,&c,&in,0,0.016f);cp_text_input(&u,2,r,s,sizeof s);cp_ui_end(&u);CHECK(strcmp(s,"a")==0);
    char tiny[2]="a";in=(cp_input){0};strcpy(in.text,"long");cp_ui_begin(&u,&c,&in,0,0.016f);CHECK(!cp_text_input(&u,2,r,tiny,sizeof tiny));cp_ui_end(&u);CHECK(strcmp(tiny,"a")==0);
    in=(cp_input){0};cp_ui_begin(&u,&c,&in,0,0.016f);
    for(int i=0;i<32;i++)CHECK(cp_layout_begin(&u,r,false,2,true));CHECK(!cp_layout_begin(&u,r,false,2,true));
    cp_ui_end(&u);CHECK(u.depth==0&&c.clip.x0==0&&c.clip.x1==100);
    CHECK(fabsf(cp_animate(0,1,10,0.1f)-0.63212055f)<0.00001f);CHECK(cp_animate(0,1,10,-1)==0);
}
int main(void){render_tests();ui_tests();printf("%d checks, %d failures\n",checks,failures);return failures?1:0;}
