#include "text_visual.h"
#include "c_port_edit.h"
#include <stdio.h>
#include <string.h>
static int checks,failures;
#define CHECK(x) do{checks++;if(!(x)){fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);failures++;}}while(0)
static bool point(void *user,size_t unit,bool before,float *x,float *other){(void)user;float a[]={0,30,20,30},b[]={10,20,10,40};if(unit>4)return false;if((before&&unit)||unit==4){unit--;*x=b[unit];*other=a[unit];}else{*x=a[unit];*other=b[unit];}return true;}
static float fake_text(void *user,cp_canvas *c,cp_rect r,const char *s,float size,uint32_t color,bool draw){(void)user;(void)c;(void)r;(void)size;(void)color;(void)draw;return (float)strlen(s)*10;}
static cp_text_position move_side(void *user,cp_canvas *c,const char *s,cp_text_position from,int direction,bool word,float size){(void)user;(void)c;(void)size;return cp_visual_neighbor(s,from,direction,word,point,NULL);}
static float caret_side(void *user,cp_canvas *c,const char *s,cp_text_position p,float size){(void)user;(void)c;(void)size;size_t unit=0;for(size_t i=0;i<p.byte&&s[i];i++){if(((unsigned char)s[i]&0xc0)!=0x80)unit++;}float x=0,other=0;point(NULL,unit,p.before,&x,&other);return x;}
static void editor_queue(void){uint32_t pixels[320*100];cp_canvas canvas;cp_canvas_init(&canvas,pixels,320,100,320,1);cp_ui u;cp_ui_init(&u,fake_text,NULL);u.text_caret_side=caret_side;u.text_move_side=move_side;u.focus=7;char value[64]="aאבb";cp_input input={0};input.key_count=3;input.keys[0]=(cp_key_event){CP_KEY_HOME,0,false};input.keys[1]=input.keys[2]=(cp_key_event){CP_KEY_RIGHT,0,true};cp_ui_begin(&u,&canvas,&input,0,.016f);cp_text_input_ex(&u,7,(cp_rect){0,0,300,40},value,sizeof value,(cp_edit_options){0});cp_ui_end(&u);CHECK(u.caret==3);
 input=(cp_input){0};input.key_count=1;input.keys[0]=(cp_key_event){CP_KEY_RIGHT,0,true};cp_ui_begin(&u,&canvas,&input,0,.016f);cp_text_input_ex(&u,7,(cp_rect){0,0,300,40},value,sizeof value,(cp_edit_options){0});cp_ui_end(&u);CHECK(u.caret==1);cp_ui_begin(&u,&canvas,&input,0,.016f);cp_text_input_ex(&u,7,(cp_rect){0,0,300,40},value,sizeof value,(cp_edit_options){0});cp_ui_end(&u);CHECK(u.caret==6);CHECK(!u.failed);cp_ui_dispose(&u);}
int main(void){const char *s="aאבb";cp_text_position p={0,true};cp_text_position right[]={{1,true},{3,false},{1,false},{6,true}};
    for(size_t i=0;i<4;i++){p=cp_visual_neighbor(s,p,1,false,point,NULL);CHECK(p.byte==right[i].byte&&p.before==right[i].before);}CHECK(cp_visual_neighbor(s,p,1,false,point,NULL).byte==SIZE_MAX);
    cp_text_position left[]={{5,false},{3,true},{5,true},{0,false}};for(size_t i=0;i<4;i++){p=cp_visual_neighbor(s,p,-1,false,point,NULL);CHECK(p.byte==left[i].byte&&p.before==left[i].before);}CHECK(cp_visual_neighbor(s,p,-1,false,point,NULL).byte==SIZE_MAX);
    cp_editor *e=cp_editor_create(s,128);CHECK(e!=NULL);cp_editor_select_side(e,1,(cp_text_position){1,false});CHECK(!cp_editor_position(e).before);CHECK(cp_editor_insert(e,"X"));CHECK(cp_editor_position(e).before);CHECK(cp_editor_undo(e)&&!cp_editor_position(e).before&&cp_editor_caret(e)==1);CHECK(cp_editor_redo(e)&&cp_editor_position(e).before);cp_editor_destroy(e);
    editor_queue();printf("visual bidi affinity checks=%d failures=%d\n",checks,failures);return failures?1:0;
}
