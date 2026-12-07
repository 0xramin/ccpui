#include "c_port_action.h"
#include "c_port_widgets.h"
#include "c_port_access.h"
#include "c_port_edit.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
static int checks,failures;static uint32_t pixels[400*300];static cp_canvas canvas;
#define CHECK(x) do{checks++;if(!(x)){if(failures<15)fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);failures++;}}while(0)
static float text(void *user,cp_canvas *c,cp_rect r,const char *s,float size,uint32_t color,bool draw){(void)user;(void)c;(void)r;(void)size;(void)color;(void)draw;return (float)strlen(s)*8;}
static void begin(cp_ui *u,cp_input input){cp_ui_begin(u,&canvas,&input,0,1.0f/60);}
static cp_shortcut key(const char *text){cp_shortcut key={0};CHECK(cp_shortcut_parse(text,&key));return key;}
static void shortcuts(void){
    const char *valid[]={"mod-shift-s","CTRL-ALT-f5","-","mod--","mod-,","escape","Return","shift-space","cmd-q","\xc3\x89"};
    for(size_t i=0;i<sizeof valid/sizeof valid[0];i++){cp_shortcut a=key(valid[i]),b;char spec[128];CHECK(cp_shortcut_format(a,spec,sizeof spec)>1);CHECK(cp_shortcut_parse(spec,&b)&&a.key==b.key&&a.mods==b.mods);}
    const char *invalid[]={"","hyper-q","mod-","ctrl--x","ctrl-unknown","ctrl-f13","ctrl- ","\xc0\xaf"};
    for(size_t i=0;i<sizeof invalid/sizeof invalid[0];i++){cp_shortcut ignored;CHECK(!cp_shortcut_parse(invalid[i],&ignored));}
    cp_keymap *map=cp_keymap_create();uint64_t previous=0;CHECK(map!=NULL);
    CHECK(cp_keymap_bind(map,key("mod-s"),1,&previous)&&!previous);CHECK(cp_keymap_bind(map,key("mod-f"),2,NULL));CHECK(cp_keymap_bind(map,key("f5"),2,NULL));CHECK(cp_keymap_bind(map,key("mod-q"),3,NULL));
    cp_action_def defs[]={{1,"save"},{2,"find"},{3,"quit"}};
    const char *overrides="\xef\xbb\xbf" "find = mod-k, hyper-x\nsave = mod-k\nquit =\nunknown = f3\nbroken\nsave = mod-,, mod--\n";
    CHECK(cp_keymap_overrides(map,overrides,defs,3,NULL,NULL)==4);
    char spec[512];CHECK(cp_keymap_text(map,defs,3,spec,sizeof spec)>1);CHECK(!strcmp(spec,"save = mod-k, mod-,, mod--\nfind =\nquit =\n"));
    cp_keymap *restored=cp_keymap_create();CHECK(cp_keymap_overrides(restored,spec,defs,3,NULL,NULL)==0);char copy[512];CHECK(cp_keymap_text(restored,defs,3,copy,sizeof copy)>0&&!strcmp(copy,spec));
    CHECK(cp_keymap_bind(map,key("f3"),2,NULL));CHECK(cp_keymap_overrides(map,"find = bad-key",defs,3,NULL,NULL)==1&&cp_keymap_keys(map,2,NULL,0)==1);
    char small[2]={'X','Y'};CHECK(cp_keymap_text(map,defs,3,small,2)>2&&small[0]=='X'&&small[1]=='Y');cp_keymap_destroy(restored);cp_keymap_destroy(map);
}
static void actions(void){
    cp_ui u;cp_ui_init(&u,text,NULL);cp_keymap *map=cp_keymap_create();CHECK(cp_keymap_bind(map,key("mod-s"),1,NULL));CHECK(cp_keymap_bind(map,key("mod-a"),2,NULL));cp_ui_keymap(&u,map);
    cp_input input={0};input.keys[0]=(cp_key_event){'S',CP_MOD_CTRL,false};input.key_count=1;
    begin(&u,input);CHECK(cp_action_pressed(&u,1));CHECK(cp_action_take(&u,1));CHECK(!cp_action_take(&u,1));cp_action_enable(&u,1,false);CHECK(!cp_action_pressed(&u,1));cp_ui_end(&u);
    begin(&u,(cp_input){0});cp_action_enable(&u,1,true);CHECK(!cp_action_pressed(&u,1));cp_action_trigger(&u,1);CHECK(!cp_action_pressed(&u,1)&&u.repaint);cp_ui_end(&u);
    begin(&u,(cp_input){0});CHECK(cp_action_pressed(&u,1));cp_ui_end(&u);begin(&u,(cp_input){0});CHECK(!cp_action_pressed(&u,1));cp_action_trigger(&u,2);CHECK(cp_action_pressed(&u,2));cp_ui_end(&u);
    char value[64]="Edit";u.focus=99;begin(&u,(cp_input){0});cp_text_input(&u,99,(cp_rect){0,0,200,40},value,sizeof value);cp_ui_end(&u);
    input=(cp_input){0};input.keys[0]=(cp_key_event){'a',CP_MOD_CTRL,false};input.key_count=1;begin(&u,input);CHECK(!cp_action_pressed(&u,2));cp_text_input(&u,99,(cp_rect){0,0,200,40},value,sizeof value);cp_ui_end(&u);
    input.keys[0].key='s';begin(&u,input);CHECK(cp_action_pressed(&u,1));cp_ui_end(&u);
    u.modal_id=123;begin(&u,input);CHECK(!cp_action_pressed(&u,1));u.popup_scope=123;CHECK(cp_action_pressed(&u,1));cp_ui_end(&u);
    u.modal_id=0;u.focus=99;begin(&u,(cp_input){0});cp_access_put(&u,99,CP_ACCESS_SPINBUTTON,(cp_rect){0,0,100,30},"Number","2",2,0,10,0);u.focus_seen=true;cp_ui_end(&u);input=(cp_input){0};input.keys[0]=(cp_key_event){'a',CP_MOD_CTRL,false};input.key_count=1;begin(&u,input);CHECK(!cp_action_pressed(&u,2));cp_ui_end(&u);
    cp_ui_dispose(&u);CHECK(!u.action_store);cp_keymap_destroy(map);
}
typedef struct {char value[64];cp_rect rect;} field;
static bool control(cp_ui *u,cp_rect rect,void *user){field *f=user;f->rect=rect;return cp_text_input(u,1,rect,f->value,sizeof f->value);}
static void forms(void){
    cp_ui u;cp_ui_init(&u,text,NULL);field a={"Ada",{0}},b={"bad",{0}};
    cp_field_desc fields[]={{.id=1,.label="Name",.description="Your name",.required=true,.control=control,.user=&a},{.id=2,.label="Longer label",.error="Invalid value",.control=control,.user=&b}};
    begin(&u,(cp_input){0});cp_form_result result=cp_form(&u,200,(cp_rect){0,0,380,300},fields,2);cp_ui_end(&u);
    CHECK(a.rect.x==b.rect.x&&a.rect.w==b.rect.w&&result.label_width==96&&result.invalid_fields==1&&result.first_invalid);
    cp_access_node invalid;CHECK(cp_access_find(&u,result.first_invalid,&invalid));CHECK(!strcmp(invalid.name,"Longer label")&&!strcmp(invalid.description,"Invalid value")&&(invalid.flags&CP_ACCESS_INVALID));
    bool required=false;for(size_t i=0;i<cp_access_count(&u);i++){cp_access_node node;cp_access_get(&u,i,&node);if(node.role==CP_ACCESS_EDIT&&!strcmp(node.name,"Name"))required=(node.flags&CP_ACCESS_REQUIRED)&&!strcmp(node.description,"Your name");}CHECK(required);
    cp_input click={0};click.mouse_x=20;click.mouse_y=b.rect.y+10;click.pressed=click.released=true;
    begin(&u,click);result=cp_form(&u,200,(cp_rect){0,0,380,300},fields,2);cp_ui_end(&u);CHECK(u.focus==result.first_invalid);
    begin(&u,(cp_input){0});result=cp_field_render(&u,201,(cp_rect){0,0,380,200},fields);cp_ui_end(&u);CHECK(a.rect.x==0&&a.rect.y>24&&result.height>60&&!u.invalid);
    cp_ui_dispose(&u);
}
static uint64_t button_named(cp_ui *u,const char *label){for(size_t i=0;i<cp_access_count(u);i++){cp_access_node n;cp_access_get(u,i,&n);if(n.role==CP_ACCESS_BUTTON&&!strcmp(n.name,label))return n.id;}return 0;}
static void edit_buttons(void){
    cp_ui u;cp_ui_init(&u,text,NULL);char value[64]="Secret sample";cp_edit_options options={.password=true,.revealable=true,.clearable=true};cp_rect rect={0,0,300,38};
    begin(&u,(cp_input){0});CHECK(!cp_text_input_ex(&u,100,rect,value,sizeof value,options));cp_ui_end(&u);
    uint64_t reveal=button_named(&u,u.locale.show_password),clear=button_named(&u,u.locale.clear);CHECK(reveal&&clear);cp_input input={0};input.access_invoke=reveal;
    begin(&u,input);CHECK(!cp_text_input_ex(&u,100,rect,value,sizeof value,options));cp_ui_end(&u);CHECK(button_named(&u,u.locale.hide_password)==reveal&&u.focus==100);
    for(size_t i=0;i<cp_access_count(&u);i++){cp_access_node n;cp_access_get(&u,i,&n);CHECK(!strstr(n.name,"Secret")&&!strstr(n.value,"Secret"));}
    input=(cp_input){0};input.access_invoke=clear;begin(&u,input);CHECK(cp_text_input_ex(&u,100,rect,value,sizeof value,options));cp_ui_end(&u);CHECK(!value[0]&&u.focus==100);
    begin(&u,(cp_input){0});cp_text_input_ex(&u,100,rect,value,sizeof value,options);cp_ui_end(&u);CHECK(!button_named(&u,u.locale.clear));
    input=(cp_input){0};input.undo=true;begin(&u,input);CHECK(cp_text_input_ex(&u,100,rect,value,sizeof value,options));cp_ui_end(&u);CHECK(!strcmp(value,"Secret sample"));
    options.readonly=true;begin(&u,(cp_input){0});cp_text_input_ex(&u,100,rect,value,sizeof value,options);cp_ui_end(&u);CHECK(!button_named(&u,u.locale.clear));
    options.readonly=false;begin(&u,(cp_input){0});cp_ui_set_enabled(&u,false);cp_text_input_ex(&u,100,rect,value,sizeof value,options);cp_ui_end(&u);clear=button_named(&u,u.locale.clear);
    input=(cp_input){0};input.access_invoke=clear;begin(&u,input);cp_ui_set_enabled(&u,false);CHECK(!cp_text_input_ex(&u,100,rect,value,sizeof value,options));cp_ui_end(&u);CHECK(!strcmp(value,"Secret sample"));
    cp_ui_dispose(&u);
}
int main(void){cp_canvas_init(&canvas,pixels,400,300,400,1);shortcuts();actions();forms();edit_buttons();printf("forms/actions checks=%d failures=%d\n",checks,failures);return failures?1:0;}
