#include "c_port_widgets.h"
#include "c_port_access.h"
#include <stdio.h>
#include <math.h>
static int checks,failures;static uint32_t pixels[400*300];static cp_canvas canvas;
#define CHECK(x) do{checks++;if(!(x)){if(failures<20)fprintf(stderr,"FAIL line=%d: %s\n",__LINE__,#x);failures++;}}while(0)
static void begin(cp_ui *u,float wheel,float horizontal,bool shift){cp_input in={0};in.mouse_x=50;in.mouse_y=50;in.wheel=wheel;in.wheel_x=horizontal;in.shift=shift;cp_ui_begin(u,&canvas,&in,0,.016f);}
static void nested(cp_ui *u,float *outer,float *inner,bool child){cp_scroll_token a=cp_scroll_begin(u,1,(cp_rect){0,0,200,200},500,outer);if(child){cp_scroll_token b=cp_scroll_begin(u,2,(cp_rect){20,20,120,120},400,inner);cp_scroll_end(u,b);}cp_scroll_end(u,a);}
int main(void){cp_ui u;cp_ui_init(&u,NULL,NULL);cp_canvas_init(&canvas,pixels,400,300,400,1);float outer=0,inner=0;
    begin(&u,0,0,false);nested(&u,&outer,&inner,true);cp_ui_end(&u);
    begin(&u,-1,0,false);nested(&u,&outer,&inner,true);CHECK(outer==0&&inner==40&&u.input.wheel==0);cp_ui_end(&u);
    inner=280;begin(&u,0,0,false);nested(&u,&outer,&inner,true);cp_ui_end(&u);
    begin(&u,-1,0,false);nested(&u,&outer,&inner,true);CHECK(outer==40&&inner==280);cp_ui_end(&u);
    begin(&u,1,0,false);nested(&u,&outer,&inner,true);CHECK(inner==240&&outer==40);cp_ui_end(&u);
    begin(&u,0,0,false);nested(&u,&outer,&inner,false);cp_ui_end(&u);begin(&u,-1,0,false);nested(&u,&outer,&inner,false);CHECK(outer==80);cp_ui_end(&u);
    float x=0;cp_scroll_options horizontal={.horizontal=true};begin(&u,0,0,false);cp_scroll_token t=cp_scroll_begin_ex(&u,3,(cp_rect){0,0,100,100},500,&x,horizontal);CHECK(t.open&&canvas.clip.y1==88&&canvas.clip.x1==100);cp_scroll_end(&u,t);cp_ui_end(&u);
    begin(&u,0,-.5f,false);t=cp_scroll_begin_ex(&u,3,(cp_rect){0,0,100,100},500,&x,horizontal);CHECK(x==20&&u.input.wheel_x==0);cp_scroll_end(&u,t);cp_ui_end(&u);
    begin(&u,-1,0,true);t=cp_scroll_begin_ex(&u,3,(cp_rect){0,0,100,100},500,&x,horizontal);CHECK(x==60&&u.input.wheel==0);cp_scroll_end(&u,t);cp_ui_end(&u);
    begin(&u,0,0,false);cp_scroll_to_end(&u,3);t=cp_scroll_begin_ex(&u,3,(cp_rect){0,0,100,100},500,&x,horizontal);CHECK(x==400&&cp_scroll_at_end(&u,3));cp_scroll_end(&u,t);cp_ui_end(&u);
    begin(&u,0,0,false);horizontal.sticky=true;t=cp_scroll_begin_ex(&u,3,(cp_rect){0,0,100,100},600,&x,horizontal);CHECK(x==500);cp_scroll_end(&u,t);cp_ui_end(&u);
    begin(&u,0,0,false);cp_scroll_reveal(&u,3,200,220);t=cp_scroll_begin_ex(&u,3,(cp_rect){0,0,100,100},600,&x,horizontal);CHECK(x==200&&!cp_scroll_at_end(&u,3));cp_scroll_end(&u,t);cp_ui_end(&u);
    begin(&u,0,0,false);t=cp_scroll_begin_ex(&u,3,(cp_rect){0,0,100,100},700,&x,horizontal);CHECK(x==200);cp_scroll_end(&u,t);cp_ui_end(&u);
    begin(&u,0,-1,false);u.disabled=true;t=cp_scroll_begin_ex(&u,3,(cp_rect){0,0,100,100},700,&x,horizontal);CHECK(x==200);cp_scroll_end(&u,t);cp_ui_end(&u);
    begin(&u,0,0,false);t=cp_scroll_begin_ex(&u,3,(cp_rect){0,0,100,100},700,&x,horizontal);cp_scroll_end(&u,t);cp_ui_end(&u);size_t count=cp_access_count(&u);uint64_t thumb=0;for(size_t i=0;i<count;i++){cp_access_node n;if(cp_access_get(&u,i,&n)&&n.role==CP_ACCESS_SLIDER)thumb=n.id;}CHECK(thumb!=0);
    begin(&u,0,0,false);u.input.access_setvalue=thumb;u.input.access_number=350;t=cp_scroll_begin_ex(&u,3,(cp_rect){0,0,100,100},700,&x,horizontal);CHECK(x==350);cp_scroll_end(&u,t);cp_ui_end(&u);
    begin(&u,0,0,false);horizontal.hide_bar=true;t=cp_scroll_begin_ex(&u,3,(cp_rect){0,0,100,100},700,&x,horizontal);CHECK(canvas.clip.y1==100);cp_scroll_end(&u,t);cp_state_stats before=cp_ui_state_stats(&u);for(int i=0;i<100;i++){t=cp_scroll_begin_ex(&u,3,(cp_rect){0,0,100,100},700,&x,horizontal);cp_scroll_end(&u,t);}CHECK(cp_ui_state_stats(&u).allocations==before.allocations);cp_ui_end(&u);
    begin(&u,0,0,false);t=cp_scroll_begin(&u,9,(cp_rect){0,0,100,100},NAN,&outer);CHECK(!t.open);cp_ui_end(&u);cp_ui_dispose(&u);printf("scroll checks=%d failures=%d\n",checks,failures);return failures?1:0;
}
