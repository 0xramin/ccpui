#include "c_port_effects.h"
#include "c_port_draw.h"
#include "c_port_widgets.h"
#include "c_port_access.h"
#include "c_port_scene.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
static int checks,failures,paints;static uint32_t pixels[400*300];static cp_canvas canvas;
#define CHECK(x) do{checks++;if(!(x)){if(failures<15)fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);failures++;}}while(0)
static void paint(cp_canvas *c,void *user){
    (void)user;paints++;cp_rounded(c,(cp_rect){4,5,50,35},7,0x8069b8ff);cp_fill_rect(c,(cp_rect){20,15,50,25},0x99ff7733);
    cp_line(c,(cp_point){10,60},(cp_point){90,70},3,0xbfedf4fa);cp_circle(c,(cp_point){85,30},12,0xffbb33aa);
}
static uint32_t naive(const uint32_t *source,int w,int h,int x,int y,int radius,bool vertical){
    unsigned sum[4]={0};for(int i=-radius;i<=radius;i++){int xx=vertical?x:x+i,yy=vertical?y+i:y;if(xx<0)xx=0;if(yy<0)yy=0;if(xx>=w)xx=w-1;if(yy>=h)yy=h-1;
        uint32_t p=source[yy*w+xx];for(unsigned c=0;c<4;c++)sum[c]+=(p>>(c*8))&255;}
    uint32_t out=0;unsigned n=(unsigned)radius*2+1;for(unsigned c=0;c<4;c++)out|=((sum[c]+n/2)/n)<<(c*8);return out;
}
static void effects(void){
    cp_layer layer={0};CHECK(cp_layer_render(&layer,128,96,1,paint,NULL));CHECK(paints==1);CHECK(layer.pixels[0]==0);CHECK((layer.pixels[30*128+85]>>24)==255);
    for(int i=0;i<128*96;i++){unsigned a=layer.pixels[i]>>24;CHECK(((layer.pixels[i]>>16)&255)<=a&&((layer.pixels[i]>>8)&255)<=a&&(layer.pixels[i]&255)<=a);}
    cp_clear(&canvas,0xff112233);CHECK(cp_layer_draw(&canvas,(cp_rect){0,0,128,96},&layer,1));CHECK(pixels[0]==0xff112233);
    cp_scene *scene=cp_scene_create();CHECK(cp_scene_begin(scene,&canvas));cp_clear(&canvas,0xff112233);CHECK(cp_layer_draw(&canvas,(cp_rect){0,0,128,96},&layer,1));CHECK(cp_scene_end(scene,NULL));CHECK(pixels[0]==0xff112233);cp_scene_dispose(scene);
    uint32_t small[7*5],horizontal[7*5],expected[7*5];for(int i=0;i<35;i++)small[i]=0x80000000u+(unsigned)i*0x010101u;
    cp_layer blur={0};blur.pixels=malloc(sizeof small);memcpy(blur.pixels,small,sizeof small);blur.capacity=35;blur.width=7;blur.height=5;blur.scale=1;
    for(int y=0;y<5;y++)for(int x=0;x<7;x++)horizontal[y*7+x]=naive(small,7,5,x,y,2,false);
    for(int y=0;y<5;y++)for(int x=0;x<7;x++)expected[y*7+x]=naive(horizontal,7,5,x,y,2,true);
    CHECK(cp_layer_blur(&blur,2,1)&&!memcmp(blur.pixels,expected,sizeof expected));CHECK(!cp_layer_blur(&blur,INFINITY,1));CHECK(!cp_layer_blur(&blur,1,7));
    cp_layer workspace={0};cp_clear(&canvas,0xff123456);cp_irect clip=cp_clip_push(&canvas,(cp_rect){20,20,20,20});
    CHECK(cp_backdrop_blur(&canvas,(cp_rect){10,10,100,100},3,2,0x80ffffff,&workspace));cp_clip_pop(&canvas,clip);
    CHECK(pixels[0]==0xff123456&&pixels[25*400+25]!=0xff123456&&pixels[15*400+15]==0xff123456);
    cp_layer_dispose(&workspace);cp_layer_dispose(&blur);cp_layer_dispose(&layer);CHECK(!layer.pixels);
}
static float text(void *user,cp_canvas *c,cp_rect r,const char *s,float size,uint32_t color,bool draw){(void)user;(void)c;(void)r;(void)size;(void)color;(void)draw;return (float)strlen(s)*8;}
static void begin(cp_ui *u,cp_input input){cp_ui_begin(u,&canvas,&input,0,1.0f/60);}
static bool named(cp_ui *u,const char *name,cp_access_node *out){for(size_t i=0;i<cp_access_count(u);i++){cp_access_node n;cp_access_get(u,i,&n);if(!strcmp(n.name,name)){if(out)*out=n;return true;}}return false;}
static void menus(void){
    cp_menu_node subitems[]={{"Nested",true,false,false,5,NULL,0}};
    cp_menu_node items[]={{"New",true,false,false,1,NULL,0},{"Disabled",false,false,false,2,NULL,0},{"More",true,false,false,0,subitems,1}};
    cp_menu_node help[]={{"About",true,false,false,9,NULL,0}};
    cp_menu_node bar[]={{"File",true,false,false,0,items,3},{"Disabled top",false,false,false,0,help,1},{"Help",true,false,false,0,help,1}};
    cp_ui u;cp_ui_init(&u,text,NULL);cp_input in={0};in.mouse_x=20;in.mouse_y=15;in.pressed=in.released=true;
    begin(&u,in);CHECK(!cp_menu_bar(&u,100,(cp_rect){0,0,400,32},bar,3));cp_ui_end(&u);cp_access_node node;CHECK(named(&u,"New",&node)&&u.focus==node.id);
    in=(cp_input){0};in.activate=true;begin(&u,in);CHECK(cp_menu_bar(&u,100,(cp_rect){0,0,400,32},bar,3)==1);cp_ui_end(&u);
    begin(&u,(cp_input){0});cp_menu_bar(&u,100,(cp_rect){0,0,400,32},bar,3);cp_ui_end(&u);CHECK(!u.modal_id);
    in=(cp_input){0};in.mouse_x=20;in.mouse_y=15;in.pressed=in.released=true;begin(&u,in);cp_menu_bar(&u,100,(cp_rect){0,0,400,32},bar,3);cp_ui_end(&u);
    in=(cp_input){0};in.down_key=true;begin(&u,in);cp_menu_bar(&u,100,(cp_rect){0,0,400,32},bar,3);cp_ui_end(&u);CHECK(named(&u,"More",&node)&&u.focus==node.id);
    in=(cp_input){0};in.right=true;begin(&u,in);cp_menu_bar(&u,100,(cp_rect){0,0,400,32},bar,3);cp_ui_end(&u);
    begin(&u,(cp_input){0});cp_menu_bar(&u,100,(cp_rect){0,0,400,32},bar,3);cp_ui_end(&u);CHECK(named(&u,"Nested",&node)&&u.focus==node.id);
    in=(cp_input){0};in.activate=true;begin(&u,in);CHECK(cp_menu_bar(&u,100,(cp_rect){0,0,400,32},bar,3)==5);cp_ui_end(&u);
    cp_ui_dispose(&u);
}
static void reference_paint(cp_canvas *c,void *user){
    (void)user;cp_rounded(c,(cp_rect){4,5,50,35},7,0x8069b8ff);cp_fill_rect(c,(cp_rect){20,15,50,25},0x99ff7733);
    cp_stroke strokes[]={{CP_STROKE_LINE,10,60,90,70,0},{CP_STROKE_CIRCLE,85,30,12,0,0}};cp_stroke_draw(c,strokes,2,3,0xbfedf4fa);
}
static int reference(const char *path){FILE *f=fopen(path,"wb");if(!f)return 2;for(int scale=1;scale<=2;scale++){cp_layer layer={0};if(!cp_layer_render(&layer,128*scale,96*scale,(float)scale,reference_paint,NULL))return 3;size_t count=(size_t)layer.width*layer.height;if(fwrite(layer.pixels,4,count,f)!=count)return 4;cp_layer_dispose(&layer);}return fclose(f)?5:0;}
int main(int argc,char **argv){if(argc==2)return reference(argv[1]);cp_canvas_init(&canvas,pixels,400,300,400,1);effects();menus();printf("advanced effects/menu checks=%d failures=%d\n",checks,failures);return failures?1:0;}
