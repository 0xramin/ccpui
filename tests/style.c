#include "c_port_style.h"
#include "c_port_theme.h"
#include "c_port_edit.h"
#include "c_port_access.h"
#include <stdio.h>
#include <string.h>
#include <math.h>
static int checks,failures;static uint32_t pixels[400*300];static cp_canvas canvas;
#define CHECK(x) do{checks++;if(!(x)){if(failures<20)fprintf(stderr,"FAIL line=%d: %s\n",__LINE__,#x);failures++;}}while(0)
static void begin(cp_ui *u,float dt){cp_ui_begin(u,&canvas,NULL,0,dt);}
static float measure(void *p,cp_canvas *c,cp_rect r,const char *s,float f,uint32_t color,bool draw){(void)p;(void)c;(void)r;(void)color;(void)draw;return (float)strlen(s)*f/2;}
static void words(const char *fixture){
    FILE *f=fopen(fixture,"rb");CHECK(f!=NULL);if(!f)return;char line[2048],hex[1024],text[512];size_t at,previous,next,from,to;unsigned records=0;
    while(fgets(line,sizeof line,f)){if(sscanf(line,"%1023s %zu %zu %zu %zu %zu",hex,&at,&previous,&next,&from,&to)!=6){CHECK(false);continue;}
        size_t n=!strcmp(hex,"-")?0:strlen(hex)/2;for(size_t i=0;i<n;i++){unsigned b=0;sscanf(hex+i*2,"%2x",&b);text[i]=(char)b;}text[n]=0;
        CHECK(cp_edit_word_previous(text,n,at)==previous);CHECK(cp_edit_word_next(text,n,at)==next);
        cp_editor *e=cp_editor_create(text,sizeof text);CHECK(e!=NULL);if(e){cp_editor_select_word(e,at,false);CHECK(cp_editor_anchor(e)==from&&cp_editor_caret(e)==to);cp_editor_destroy(e);}records++;
    }fclose(f);printf("actual upstream editor word records=%u\n",records);
    cp_editor *e=cp_editor_create("hello,   world!",128);cp_editor_select(e,9,9);CHECK(cp_editor_delete(e,-1,true)&&!strcmp(cp_editor_text(e),"world!"));CHECK(cp_editor_undo(e));cp_editor_move(e,-1,true,false);CHECK(cp_editor_caret(e)==0);cp_editor_move(e,1,true,false);CHECK(cp_editor_caret(e)==5);cp_editor_destroy(e);
}
static void animations(void){cp_ui u;cp_ui_init(&u,measure,NULL);cp_motion m=cp_motion_make(1);m.easing.kind=CP_LINEAR;
    begin(&u,.1f);CHECK(cp_animate_value(&u,1,0,m)==0&&!u.repaint);cp_ui_end(&u);
    begin(&u,.1f);CHECK(fabsf(cp_animate_value(&u,1,1,m)-.1f)<1e-6f&&u.repaint);CHECK(fabsf(cp_animate_value(&u,1,1,m)-.1f)<1e-6f);cp_ui_end(&u);
    begin(&u,.05f);CHECK(fabsf(cp_animate_value(&u,1,0,m)-.05f)<1e-6f);cp_ui_end(&u);
    u.theme.motion=0;begin(&u,.001f);CHECK(cp_animate_value(&u,1,5,m)==5&&!u.repaint);cp_ui_end(&u);u.theme.motion=.2f;
    begin(&u,0);CHECK(cp_animate_length(&u,2,0,1)==0);cp_ui_end(&u);begin(&u,.1f);CHECK(fabsf(cp_animate_length(&u,2,100,1)-75)<1e-4f);cp_ui_end(&u);
    begin(&u,.1f);CHECK(cp_animate_length(&u,2,100,1)==100);cp_state_stats before=cp_ui_state_stats(&u);cp_animate_length(&u,2,100,1);CHECK(cp_ui_state_stats(&u).allocations==before.allocations);cp_ui_end(&u);
    begin(&u,0);cp_theme dark=cp_dark_theme(),light=cp_light_theme();CHECK(cp_animate_theme(&u,3,dark,1).background==dark.background);cp_ui_end(&u);begin(&u,.5f);cp_theme mid=cp_animate_theme(&u,3,light,1);CHECK(mid.background!=dark.background&&mid.background!=light.background);cp_ui_end(&u);begin(&u,.5f);CHECK(cp_animate_theme(&u,3,light,1).background==light.background);cp_ui_end(&u);
    begin(&u,0);cp_repaint_after(&u,1);cp_repaint_after(&u,.2f);cp_repaint_after(&u,NAN);CHECK(u.wake_after==.2f&&!u.repaint);cp_repaint_after(&u,0);CHECK(u.repaint);cp_ui_end(&u);cp_ui_dispose(&u);
}
static void controls(void){cp_ui u;cp_ui_init(&u,measure,NULL);begin(&u,0);cp_style_token outer=cp_style_push(&u);u.theme=cp_light_theme();u.disabled=true;u.invalid=true;cp_set_font(&u,"Arial",700,true);cp_style_token inner=cp_style_push(&u);u.theme=cp_dark_theme();u.disabled=false;CHECK(cp_style_pop(&u,inner));CHECK(u.disabled&&u.invalid&&!strcmp(u.font.family,"Arial")&&u.theme.background==0xffffffff);CHECK(cp_style_pop(&u,outer));CHECK(!u.disabled&&!u.invalid&&!strcmp(u.font.family,"Segoe UI"));cp_ui_end(&u);
    cp_rect r={20,20,180,40};for(int variant=0;variant<6;variant++){begin(&u,0);u.input.access_invoke=10;CHECK(cp_button_ex(&u,10,r,"Apply",(cp_button_options){(cp_button_variant)variant}));cp_ui_end(&u);}
    begin(&u,0);u.input.access_invoke=10;CHECK(!cp_button_ex(&u,10,r,"Wait",(cp_button_options){.loading=true,.icon_only=true}));CHECK(u.repaint&&!u.disabled);cp_ui_end(&u);size_t count=cp_access_count(&u);bool disabled=false;for(size_t i=0;i<count;i++){cp_access_node node;if(cp_access_get(&u,i,&node)&&node.id==10)disabled=(node.flags&CP_ACCESS_DISABLED)!=0;}CHECK(disabled);
    begin(&u,0);u.input.access_invoke=10;CHECK(!cp_button_ex(&u,10,r,"Disabled",(cp_button_options){.disabled=true}));CHECK(!u.disabled);cp_ui_end(&u);
    begin(&u,0);cp_button_ex(&u,10,(cp_rect){20,20,1,1},"tiny",(cp_button_options){.icon="Search",.icon_end="Check"});cp_ui_end(&u);CHECK(cp_control_height(u.theme,CP_SIZE_SMALL)==u.theme.control_height_sm);CHECK(!cp_style_pop(&u,outer));cp_ui_dispose(&u);
}
int main(int argc,char **argv){if(argc!=2)return 2;cp_canvas_init(&canvas,pixels,400,300,400,1);words(argv[1]);animations();controls();printf("style/motion/editor checks=%d failures=%d\n",checks,failures);return failures?1:0;}
