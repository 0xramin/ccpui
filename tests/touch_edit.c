#include "c_port_edit.h"
#include "c_port_access.h"
#include <stdio.h>
#include <string.h>
static int checks,failures;static uint32_t pixels[800*400];static cp_canvas canvas;
#define CHECK(x) do{checks++;if(!(x)){failures++;fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);}}while(0)
static float text(void *a,cp_canvas *b,cp_rect r,const char *s,float z,uint32_t c,bool d){(void)a;(void)b;(void)r;(void)z;(void)c;(void)d;return (float)strlen(s)*8;}
static bool frame(cp_ui *u,cp_input input,char *value,cp_edit_options options){cp_ui_begin(u,&canvas,&input,(float)u->frame/60,.016f);bool result=cp_text_input_ex(u,10,(cp_rect){50,120,350,40},value,128,options);cp_ui_end(u);return result;}
static bool find(cp_ui *u,const char *name,cp_access_node *out){for(size_t i=0;i<cp_access_count(u);i++){cp_access_node n;cp_access_get(u,i,&n);if(!strcmp(n.name,name)){*out=n;return true;}}return false;}
static cp_input at(float x,float y){cp_input in={0};in.touch=true;in.mouse_x=x;in.mouse_y=y;return in;}
static void hold(cp_ui *u,char *value,cp_edit_options o){cp_input in=at(75,140);in.touch_long_pressed=true;in.cancel=true;in.down=true;frame(u,in,value,o);in=at(75,140);in.touch_ended=true;in.released=true;in.cancel=true;frame(u,in,value,o);}
int main(void){cp_canvas_init(&canvas,pixels,800,400,800,1);cp_ui u;cp_ui_init(&u,text,NULL);char value[128]="hello world";cp_edit_options o={0};frame(&u,(cp_input){0},value,o);hold(&u,value,o);
 cp_access_node start,end,all,copy,cut;CHECK(find(&u,"Selection start",&start));CHECK(find(&u,"Selection end",&end));CHECK(start.flags&CP_ACCESS_DRAGGABLE);CHECK(find(&u,u.locale.select_all,&all));CHECK(find(&u,u.locale.copy,&copy));
 cp_input in=at(start.rect.x+14,start.rect.y+20);in.touch_started=true;in.pressed=true;in.down=true;frame(&u,in,value,o);CHECK(u.focus==10);in.touch_started=in.pressed=false;in.mouse_x+=16;frame(&u,in,value,o);in.down=false;in.released=in.touch_ended=true;frame(&u,in,value,o);
 in=(cp_input){0};strcpy(in.text,"X");CHECK(frame(&u,in,value,o));CHECK(!strcmp(value,"heX world"));CHECK(!find(&u,"Selection start",&start));
 strcpy(value,"hello world");frame(&u,(cp_input){0},value,o);hold(&u,value,o);CHECK(find(&u,u.locale.select_all,&all));in=at(all.rect.x+all.rect.w*.5f,all.rect.y+all.rect.h*.5f);in.touch_started=true;in.down=true;CHECK(!frame(&u,in,value,o));in.touch_started=false;in.down=false;in.pressed=in.released=in.touch_ended=true;CHECK(!frame(&u,in,value,o));in=(cp_input){0};strcpy(in.text,"Z");CHECK(frame(&u,in,value,o)&&!strcmp(value,"Z"));
 strcpy(value,"hello world");o.readonly=true;frame(&u,(cp_input){0},value,o);hold(&u,value,o);CHECK(find(&u,u.locale.copy,&copy));CHECK(!find(&u,u.locale.cut,&cut));CHECK(find(&u,u.locale.select_all,&all));in=(cp_input){0};in.access_invoke=all.id;CHECK(!frame(&u,in,value,o));in=(cp_input){0};strcpy(in.text,"X");CHECK(!frame(&u,in,value,o)&&!strcmp(value,"hello world"));
 o=(cp_edit_options){.password=true};hold(&u,value,o);CHECK(find(&u,u.locale.copy,&copy)&&(copy.flags&CP_ACCESS_DISABLED));CHECK(find(&u,u.locale.cut,&cut)&&(cut.flags&CP_ACCESS_DISABLED));in=(cp_input){0};in.access_invoke=copy.id;CHECK(!frame(&u,in,value,o));CHECK(!strcmp(value,"hello world"));CHECK(find(&u,u.locale.copy,&copy));
 cp_ui_begin(&u,&canvas,NULL,1,.016f);cp_ui_end(&u);CHECK(!find(&u,"Selection start",&start));cp_ui_dispose(&u);CHECK(!u.touch_edit_store);printf("Touch editor overlay: %d checks, %d failures\n",checks,failures);return failures?1:0;}
