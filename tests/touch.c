/* Timing and gesture vectors adapted from CPUI app/touch/tests.rs. */
#include "c_port_touch.h"
#include "c_port_widgets.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
static int checks,failures;
#define CHECK(x) do{checks++;if(!(x)){if(failures<30)fprintf(stderr,"FAIL line=%d: %s\n",__LINE__,#x);failures++;}}while(0)
static void reset(cp_touch *t,cp_input *in){float x=in->mouse_x,y=in->mouse_y;bool down=in->down;*in=(cp_input){0};in->mouse_x=x;in->mouse_y=y;in->down=down;in->touch=t->active;in->touch_id=t->id;in->touch_start_x=t->start_x;in->touch_start_y=t->start_y;}
static void recognizer(void){cp_touch t={0};cp_input in={0};
    CHECK(cp_touch_start(&t,&in,1,10,10,0,false,false));CHECK(in.down&&!in.pressed&&in.touch_started);CHECK(cp_touch_move(&t,&in,1,12,13));CHECK(!in.pressed&&!in.touch_scroll);
    CHECK(cp_touch_end(&t,&in,1,12,13,false,.05));CHECK(in.pressed&&in.released&&!in.down&&!in.cancel);reset(&t,&in);CHECK(cp_touch_poll(&t,&in,.10)>.049f&&in.touch_visual_pressed);CHECK(isinf(cp_touch_poll(&t,&in,.16))&&!in.touch_visual_pressed);
    memset(&t,0,sizeof t);memset(&in,0,sizeof in);CHECK(cp_touch_start(&t,&in,1,100,100,1,false,false));CHECK(cp_touch_move(&t,&in,1,100,80));CHECK(cp_touch_move(&t,&in,1,90,60));CHECK(!in.pressed&&in.cancel&&in.touch_scroll&&in.touch_scroll_y==40&&in.touch_scroll_x==10);CHECK(isinf(cp_touch_poll(&t,&in,2)));reset(&t,&in);CHECK(cp_touch_end(&t,&in,1,90,60,false,2));CHECK(in.released&&!in.pressed&&in.cancel);
    memset(&t,0,sizeof t);memset(&in,0,sizeof in);CHECK(cp_touch_start(&t,&in,5,50,50,3,false,false));CHECK(fabsf(cp_touch_poll(&t,&in,3)-.1f)<.00001f);CHECK(fabsf(cp_touch_poll(&t,&in,3.1)-.4f)<.00001f&&in.touch_visual_pressed);reset(&t,&in);CHECK(isinf(cp_touch_poll(&t,&in,3.5))&&in.touch_long_pressed&&in.secondary_pressed&&in.secondary_released&&in.cancel);reset(&t,&in);cp_touch_poll(&t,&in,4);CHECK(!in.touch_long_pressed);CHECK(cp_touch_move(&t,&in,5,50,90)&&!in.touch_scroll);CHECK(cp_touch_end(&t,&in,5,50,90,false,4)&&!in.pressed&&in.cancel);
    memset(&t,0,sizeof t);memset(&in,0,sizeof in);CHECK(cp_touch_start(&t,&in,1,10,10,5,false,false));reset(&t,&in);CHECK(!cp_touch_start(&t,&in,2,200,200,5,false,false));CHECK(!cp_touch_move(&t,&in,2,200,300));CHECK(!cp_touch_end(&t,&in,2,200,300,false,5));CHECK(in.mouse_x==10&&in.mouse_y==10&&t.active);cp_touch_cancel(&t,&in,5.1);CHECK(in.touch_cancelled&&in.cancel&&in.released&&!t.active);
    memset(&t,0,sizeof t);memset(&in,0,sizeof in);CHECK(cp_touch_start(&t,&in,1,10,10,6,true,false));CHECK(in.pressed);reset(&t,&in);CHECK(cp_touch_move(&t,&in,1,100,120)&&!in.touch_scroll&&!in.cancel);CHECK(isinf(cp_touch_poll(&t,&in,7))&&!in.touch_long_pressed);CHECK(cp_touch_end(&t,&in,1,100,120,false,7)&&!in.cancel);
    memset(&t,0,sizeof t);memset(&in,0,sizeof in);CHECK(cp_touch_start(&t,&in,1,10,10,8,false,true));CHECK(isinf(cp_touch_poll(&t,&in,9))&&!in.touch_long_pressed);CHECK(cp_touch_end(&t,&in,1,10,10,false,9)&&in.cancel&&!in.pressed);
    memset(&t,0,sizeof t);memset(&in,0,sizeof in);CHECK(cp_touch_start(&t,&in,1,10,10,10,false,false));CHECK(cp_touch_move(&t,&in,1,18,10)&&!in.touch_scroll);CHECK(cp_touch_move(&t,&in,1,18.1f,10)&&in.touch_scroll);cp_touch_cancel(&t,&in,11);CHECK(!cp_touch_start(&t,&in,2,NAN,0,12,false,false));
    for(unsigned n=0;n<2000;n++){memset(&t,0,sizeof t);memset(&in,0,sizeof in);CHECK(cp_touch_start(&t,&in,1,100,100,0,false,false));CHECK(cp_touch_move(&t,&in,1,100-(float)(n%80),80));CHECK(cp_touch_end(&t,&in,1,100-(float)(n%80),80,false,.03));CHECK(in.cancel&&!in.pressed);}
}
static uint32_t pixels[400*300];static cp_canvas canvas;static unsigned clicks;
static void nested(cp_ui *u,float *outer,float *inner){cp_scroll_token a=cp_scroll_begin(u,1,(cp_rect){0,0,220,220},800,outer);cp_scroll_token b=cp_scroll_begin(u,2,(cp_rect){20,20,140,120},600,inner);if(cp_button(u,3,(cp_rect){30,30-*inner,100,36},"Tap"))clicks++;cp_scroll_end(u,b);cp_scroll_end(u,a);}
static void frame(cp_ui *u,cp_input *in,double time,float dt,float *outer,float *inner){cp_ui_begin(u,&canvas,in,(float)time,dt);nested(u,outer,inner);cp_ui_end(u);}
static void scrolling(void){cp_ui u;cp_ui_init(&u,NULL,NULL);cp_canvas_init(&canvas,pixels,400,300,400,1);float outer=0,inner=0;cp_input in={0};cp_touch t={0};frame(&u,&in,0,.016f,&outer,&inner);
    CHECK(cp_touch_start(&t,&in,1,60,100,.01,false,cp_scroll_touch_catch(&u)));frame(&u,&in,.01,.01f,&outer,&inner);CHECK(u.focus==0&&clicks==0);reset(&t,&in);
    cp_touch_move(&t,&in,1,60,80);frame(&u,&in,.03,.02f,&outer,&inner);CHECK(inner==20&&outer==0&&u.active==0&&clicks==0);reset(&t,&in);
    cp_touch_move(&t,&in,1,60,60);frame(&u,&in,.05,.02f,&outer,&inner);CHECK(inner==40&&outer==0);reset(&t,&in);
    cp_touch_end(&t,&in,1,60,50,false,.06);frame(&u,&in,.06,.01f,&outer,&inner);CHECK(inner==50&&u.repaint&&clicks==0);reset(&t,&in);
    float before=inner;frame(&u,&in,.076,.016f,&outer,&inner);CHECK(inner>before&&outer==0);CHECK(cp_scroll_touch_catch(&u));
    memset(&in,0,sizeof in);CHECK(cp_touch_start(&t,&in,2,60,60,.08,false,true));frame(&u,&in,.08,.004f,&outer,&inner);reset(&t,&in);CHECK(cp_touch_end(&t,&in,2,60,60,false,.10));frame(&u,&in,.10,.02f,&outer,&inner);CHECK(in.cancel&&clicks==0);float stopped=inner;for(int i=0;i<20;i++){in=(cp_input){0};frame(&u,&in,.12+i*.016,.016f,&outer,&inner);}CHECK(inner==stopped);
    inner=480;outer=0;in=(cp_input){0};frame(&u,&in,1,.016f,&outer,&inner);memset(&t,0,sizeof t);cp_touch_start(&t,&in,3,60,100,1,false,cp_scroll_touch_catch(&u));reset(&t,&in);cp_touch_move(&t,&in,3,60,80);frame(&u,&in,1.02,.02f,&outer,&inner);CHECK(inner==480&&outer==20);reset(&t,&in);cp_touch_cancel(&t,&in,1.03);frame(&u,&in,1.03,.01f,&outer,&inner);CHECK(!cp_scroll_touch_catch(&u));
    cp_ui_dispose(&u);cp_ui_init(&u,NULL,NULL);float x=0;memset(&t,0,sizeof t);in=(cp_input){0};cp_ui_begin(&u,&canvas,&in,0,.016f);cp_scroll_token token=cp_scroll_begin_ex(&u,7,(cp_rect){0,0,200,100},800,&x,(cp_scroll_options){.horizontal=true});cp_scroll_end(&u,token);cp_ui_end(&u);
    cp_touch_start(&t,&in,1,100,50,.01,false,false);reset(&t,&in);cp_touch_move(&t,&in,1,80,48);cp_ui_begin(&u,&canvas,&in,.03,.02f);token=cp_scroll_begin_ex(&u,7,(cp_rect){0,0,200,100},800,&x,(cp_scroll_options){.horizontal=true});cp_scroll_end(&u,token);cp_ui_end(&u);CHECK(x==20);reset(&t,&in);cp_touch_move(&t,&in,1,78,10);cp_ui_begin(&u,&canvas,&in,.05,.02f);token=cp_scroll_begin_ex(&u,7,(cp_rect){0,0,200,100},800,&x,(cp_scroll_options){.horizontal=true});cp_scroll_end(&u,token);cp_ui_end(&u);CHECK(x==22);cp_ui_dispose(&u);
}
int main(void){recognizer();scrolling();printf("touch/gesture/inertia checks=%d failures=%d\n",checks,failures);return failures?1:0;}
