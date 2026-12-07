#include "c_port_widgets.h"
#include "c_port_access.h"
#include <stdio.h>
#include <string.h>
static int checks,failures;static uint32_t pixels[400*300];static cp_canvas canvas;
typedef struct {char text[128];cp_rect rect;float size;uint32_t color;} paint_call;
static paint_call calls[512];static size_t call_count;static bool capture;
#define CHECK(x) do{checks++;if(!(x)){if(failures<15)fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);failures++;}}while(0)
static float text(void *a,cp_canvas *b,cp_rect r,const char *s,float z,uint32_t c,bool d){(void)a;(void)b;if(d&&capture&&call_count<512){paint_call *p=calls+call_count++;snprintf(p->text,sizeof p->text,"%s",s);p->rect=r;p->size=z;p->color=c;}return (float)strlen(s)*8;}
static int frame(cp_ui *u,cp_input input,cp_menu_entry *entries,size_t count,bool *open,bool context){cp_ui_begin(u,&canvas,&input,0,.016f);int choice=context?cp_context_menu(u,10,(cp_rect){10,10,180,0},entries,count,open):cp_dropdown_menu(u,10,(cp_rect){10,10,180,25},entries,count,open);cp_ui_end(u);CHECK(!u->failed);return choice;}
static uint64_t named(cp_ui *u,const char *name){for(size_t i=0;i<cp_access_count(u);i++){cp_access_node n;cp_access_get(u,i,&n);if((n.role==CP_ACCESS_MENUITEM||n.role==CP_ACCESS_MENUITEM_CHECKBOX)&&!strcmp(n.name,name))return n.id;}return 0;}
static void focused(cp_ui *u,const char *name){cp_access_node n;CHECK(cp_access_find(u,u->focus,&n));if(cp_access_find(u,u->focus,&n)){CHECK(!strcmp(n.name,name));CHECK(n.rect.y>=0&&n.rect.y+n.rect.h<=300);}}
static void menus(bool context){
 cp_ui u;cp_ui_init(&u,text,NULL);bool open=true;
 cp_menu_entry items[]={{"A",true,true,false},{"Disabled",false,false,false},{"",false,false,true},{"Toggle",true,false,false,true,false},{"Keep",true,false,false,false,true},{"End",true,false,false}};
 cp_input in={0};in.down_key=true;CHECK(frame(&u,in,items,6,&open,context)==-1);focused(&u,"A");cp_input tab={0};tab.tab=true;frame(&u,tab,items,6,&open,context);CHECK(u.focus==0);frame(&u,in,items,6,&open,context);focused(&u,"A");
 CHECK(frame(&u,in,items,6,&open,context)==-1);focused(&u,"Toggle");in=(cp_input){0};in.up=true;frame(&u,in,items,6,&open,context);focused(&u,"A");frame(&u,in,items,6,&open,context);focused(&u,"End");
 in=(cp_input){0};in.down_key=true;frame(&u,in,items,6,&open,context);focused(&u,"A");in=(cp_input){0};in.end=true;frame(&u,in,items,6,&open,context);focused(&u,"End");in=(cp_input){0};in.home=true;frame(&u,in,items,6,&open,context);focused(&u,"A");
 uint64_t toggle=named(&u,"Toggle"),keep=named(&u,"Keep"),a=named(&u,"A");CHECK(toggle&&keep&&a);cp_access_node root,row;CHECK(cp_access_find(&u,10,&root)&&root.role==CP_ACCESS_MENU&&root.parent==0);CHECK(cp_access_find(&u,a,&row)&&row.parent==root.id);
 in=(cp_input){0};in.access_invoke=toggle;CHECK(frame(&u,in,items,6,&open,context)==3&&open);items[3].checked=true;frame(&u,(cp_input){0},items,6,&open,context);cp_access_node n;CHECK(cp_access_find(&u,toggle,&n)&&(n.flags&CP_ACCESS_CHECKED)&&n.role==CP_ACCESS_MENUITEM_CHECKBOX);
 in=(cp_input){0};in.access_invoke=keep;CHECK(frame(&u,in,items,6,&open,context)==4&&open);
 in=(cp_input){0};in.access_invoke=a;CHECK(frame(&u,in,items,6,&open,context)==0&&!open);frame(&u,(cp_input){0},items,6,&open,context);
 open=true;in=(cp_input){0};in.up=true;frame(&u,in,items,6,&open,context);focused(&u,"End");in=(cp_input){0};in.activate=true;CHECK(frame(&u,in,items,6,&open,context)==5&&!open);cp_ui_dispose(&u);
}
static void tall(void){
 cp_ui u;cp_ui_init(&u,text,NULL);cp_menu_entry entries[100];char labels[100][24];for(size_t i=0;i<100;i++){snprintf(labels[i],sizeof labels[i],"Row %zu",i);entries[i]=(cp_menu_entry){labels[i],i!=99,false,false};}bool open=true;cp_input in={0};in.up=true;
 frame(&u,in,entries,100,&open,false);focused(&u,"Row 98");in=(cp_input){0};in.down_key=true;frame(&u,in,entries,100,&open,false);focused(&u,"Row 0");
 for(size_t i=1;i<99;i++){frame(&u,in,entries,100,&open,false);focused(&u,labels[i]);}
 frame(&u,in,entries,100,&open,false);focused(&u,"Row 0");
 for(size_t i=0;i<100;i++)entries[i].enabled=false;frame(&u,in,entries,100,&open,false);CHECK(u.focus==0);cp_ui_dispose(&u);
}
static uint64_t barframe(cp_ui *u,cp_input input,cp_menu_node *nodes){cp_ui_begin(u,&canvas,&input,0,.016f);uint64_t choice=cp_menu_bar(u,50,(cp_rect){0,0,400,32},nodes,1);cp_ui_end(u);CHECK(!u->failed);return choice;}
static void bar(void){cp_ui u;cp_ui_init(&u,text,NULL);cp_menu_node rows[]={{.label="Toggle",.enabled=true,.key=101,.toggle=true},{.label="Keep",.enabled=true,.key=102,.keep_open=true},{.label="Command",.enabled=true,.checked=true,.key=103}};cp_menu_node top[]={{.label="File",.enabled=true,.children=rows,.count=3}};
 barframe(&u,(cp_input){0},top);uint64_t file=named(&u,"File");CHECK(file);cp_input in={0};in.access_invoke=file;barframe(&u,in,top);uint64_t toggle=named(&u,"Toggle"),keep=named(&u,"Keep"),command=named(&u,"Command");CHECK(toggle&&keep&&command);cp_access_node root,header,panel,row;CHECK(cp_access_find(&u,50,&root)&&root.role==CP_ACCESS_MENUBAR);CHECK(cp_access_find(&u,file,&header)&&header.parent==root.id);CHECK(cp_access_find(&u,toggle,&row));CHECK(cp_access_find(&u,row.parent,&panel)&&panel.role==CP_ACCESS_MENU&&panel.parent==root.id);
 in=(cp_input){0};in.access_invoke=toggle;CHECK(barframe(&u,in,top)==101);barframe(&u,(cp_input){0},top);CHECK(named(&u,"Command")!=0);
 in=(cp_input){0};in.access_invoke=keep;CHECK(barframe(&u,in,top)==102);barframe(&u,(cp_input){0},top);CHECK(named(&u,"Command")!=0);
 in=(cp_input){0};in.access_invoke=command;CHECK(barframe(&u,in,top)==103);barframe(&u,(cp_input){0},top);CHECK(named(&u,"Command")==0);cp_ui_dispose(&u);
}
static bool access_named(cp_ui *u,const char *name,cp_access_node *out){uint64_t id=named(u,name);return id&&cp_access_find(u,id,out);}
static paint_call *paint_named(const char *text){for(size_t i=0;i<call_count;i++)if(!strcmp(calls[i].text,text))return calls+i;return NULL;}
static void options(void){
 cp_ui u;cp_ui_init(&u,text,NULL);u.theme.motion=0;cp_keymap *map=cp_keymap_create();CHECK(map);CHECK(cp_keymap_bind(map,(cp_shortcut){'s',CP_MOD_CMD},77,NULL));CHECK(cp_keymap_bind(map,(cp_shortcut){'s',CP_MOD_CTRL},77,NULL));CHECK(cp_keymap_bind(map,(cp_shortcut){'s',CP_MOD_CTRL|CP_MOD_SHIFT},77,NULL));cp_ui_keymap(&u,map);cp_action_enable(&u,78,false);
 char description[128]="Store changes safely";cp_menu_entry items[]={{.label="Save",.enabled=true,.icon="Save",.description=description,.action=77},{.label="Unavailable",.enabled=true,.action=78},{.label="Plain",.enabled=true,.shortcut={'p',CP_MOD_CTRL},.keep_open=true},{.label="Delete",.enabled=true,.icon="Trash",.danger=true,.shortcut={CP_KEY_F5,CP_MOD_CTRL|CP_MOD_SHIFT}}};bool open=true;
 capture=true;call_count=0;frame(&u,(cp_input){0},items,4,&open,false);capture=false;cp_access_node save,plain,disabled,del;
 CHECK(access_named(&u,"Save",&save));CHECK(!strcmp(save.description,description)&&!strcmp(save.shortcut,"Ctrl+S"));CHECK(access_named(&u,"Plain",&plain));CHECK(save.rect.h>plain.rect.h);CHECK(access_named(&u,"Unavailable",&disabled)&&(disabled.flags&CP_ACCESS_DISABLED));CHECK(access_named(&u,"Delete",&del));
 paint_call *label=paint_named("Save"),*body=paint_named(description),*unadorned=paint_named("Plain"),*key=paint_named("Ctrl+S"),*danger=paint_named("Delete");CHECK(label&&body&&unadorned&&key&&danger);if(label&&body&&unadorned&&key&&danger){CHECK(label->rect.x==unadorned->rect.x);CHECK(body->rect.y>label->rect.y);CHECK(body->size<label->size&&body->color==u.theme.muted);CHECK(key->rect.x>label->rect.x);CHECK(danger->color==u.theme.danger);}CHECK(paint_named("Ctrl+Shift+F5")!=NULL);
 size_t red=0;for(int y=(int)del.rect.y;y<(int)(del.rect.y+del.rect.h);y++)for(int x=(int)del.rect.x;x<(int)(del.rect.x+40);x++)if(x>=0&&x<400&&y>=0&&y<300&&pixels[y*400+x]==u.theme.danger)red++;CHECK(red>0);
 cp_input in={0};in.down_key=true;frame(&u,in,items,4,&open,false);focused(&u,"Save");frame(&u,in,items,4,&open,false);focused(&u,"Plain");in=(cp_input){0};in.access_invoke=disabled.id;CHECK(frame(&u,in,items,4,&open,false)==-1&&open&&!cp_action_pressed(&u,78));
 in=(cp_input){0};in.keys[0]=(cp_key_event){'p',CP_MOD_CTRL,false};in.key_count=1;CHECK(frame(&u,in,items,4,&open,false)==-1&&open&&!cp_action_pressed(&u,77));
 float old_width=save.rect.w;strcpy(description,"An improved change log that is quite wide");frame(&u,(cp_input){0},items,4,&open,false);CHECK(access_named(&u,"Save",&save)&&save.rect.w>old_width&&!strcmp(save.description,description));
 items[0].shortcut=(cp_shortcut){CP_KEY_F8,0};frame(&u,(cp_input){0},items,4,&open,false);CHECK(access_named(&u,"Save",&save)&&!strcmp(save.shortcut,"F8"));items[0].shortcut=(cp_shortcut){0};
 in=(cp_input){0};in.access_invoke=save.id;cp_ui_begin(&u,&canvas,&in,0,.016f);CHECK(!cp_action_pressed(&u,77));int selected=cp_dropdown_menu(&u,10,(cp_rect){10,10,180,25},items,4,&open);cp_ui_end(&u);CHECK(selected==0&&!open&&!cp_action_pressed(&u,77));/* Same-frame prior query defers the trigger. */
 frame(&u,(cp_input){0},items,4,&open,false);CHECK(cp_action_pressed(&u,77));
 in=(cp_input){0};in.keys[0]=(cp_key_event){'s',CP_MOD_CTRL,false};in.key_count=1;frame(&u,in,items,4,&open,false);CHECK(cp_action_pressed(&u,77));
 cp_ui_dispose(&u);cp_keymap_destroy(map);
}
static void descriptions(void){
 cp_ui u;cp_ui_init(&u,text,NULL);u.theme.motion=0;cp_menu_entry rows[40];char labels[40][24];for(size_t i=0;i<40;i++){snprintf(labels[i],sizeof labels[i],"Description %zu",i);rows[i]=(cp_menu_entry){.label=labels[i],.enabled=true,.description=i%2?"Second line":NULL};}bool open=true;cp_input in={0};in.end=true;frame(&u,in,rows,40,&open,true);focused(&u,labels[39]);
 for(size_t i=39;i>0;i--){in=(cp_input){0};in.up=true;frame(&u,in,rows,40,&open,true);focused(&u,labels[i-1]);}
 cp_state_stats a=cp_ui_state_stats(&u);for(int i=0;i<10;i++)frame(&u,(cp_input){0},rows,40,&open,true);cp_state_stats b=cp_ui_state_stats(&u);CHECK(a.allocations==b.allocations);
 cp_ui_dispose(&u);
}
static void bar_options(void){
 cp_ui u;cp_ui_init(&u,text,NULL);u.theme.motion=0;cp_keymap *map=cp_keymap_create();cp_keymap_bind(map,(cp_shortcut){'r',CP_MOD_CTRL},81,NULL);cp_ui_keymap(&u,map);cp_action_enable(&u,80,false);
 cp_menu_node rows[]={{.label="Unavailable",.enabled=true,.key=201,.action=80,.description="Disabled action"},{.label="Run",.enabled=true,.key=202,.action=81,.icon="Play",.description="Run the task",.danger=true,.keep_open=true}};cp_menu_node top[]={{.label="File",.enabled=true,.children=rows,.count=2}};
 barframe(&u,(cp_input){0},top);cp_input in={0};in.access_invoke=named(&u,"File");barframe(&u,in,top);focused(&u,"Run");cp_access_node run,disabled;CHECK(access_named(&u,"Run",&run)&&!strcmp(run.description,"Run the task")&&!strcmp(run.shortcut,"Ctrl+R"));CHECK(access_named(&u,"Unavailable",&disabled)&&(disabled.flags&CP_ACCESS_DISABLED));
 in=(cp_input){0};in.activate=true;CHECK(barframe(&u,in,top)==202&&cp_action_pressed(&u,81));barframe(&u,(cp_input){0},top);CHECK(named(&u,"Run")!=0);cp_ui_dispose(&u);cp_keymap_destroy(map);
}

static void shortcut_labels(void){
 cp_ui u;cp_ui_init(&u,text,NULL);u.theme.motion=0;
 for(int i=0;i<12;i++){cp_ui_begin(&u,&canvas,NULL,0,.016f);cp_menu_item_ex(&u,99,(cp_rect){0,0,350,28},"Function",true,false,(cp_menu_item_options){.shortcut={(uint32_t)(CP_KEY_F1+i),CP_MOD_CTRL|CP_MOD_ALT|CP_MOD_SHIFT}});cp_ui_end(&u);cp_access_node n;char expected[128];snprintf(expected,sizeof expected,"Ctrl+Alt+Shift+F%d",i+1);CHECK(cp_access_find(&u,99,&n)&&!strcmp(n.shortcut,expected));}
 cp_ui_begin(&u,&canvas,NULL,0,.016f);cp_menu_item_ex(&u,99,(cp_rect){0,0,350,28},"Unicode",true,false,(cp_menu_item_options){.shortcut={0xdf,CP_MOD_CTRL}});cp_ui_end(&u);cp_access_node n;CHECK(cp_access_find(&u,99,&n)&&!strcmp(n.shortcut,"Ctrl+SS"));
 cp_ui_begin(&u,&canvas,NULL,0,.016f);cp_menu_item_ex(&u,99,(cp_rect){0,0,350,28},"Escape",true,false,(cp_menu_item_options){.shortcut={CP_KEY_ESCAPE,0}});cp_ui_end(&u);CHECK(cp_access_find(&u,99,&n)&&!strcmp(n.shortcut,"Esc"));
 cp_input in={0};in.access_focus=99;cp_ui_begin(&u,&canvas,&in,0,.016f);CHECK(!cp_menu_item_ex(&u,99,(cp_rect){0,0,350,28},"Focused",true,false,(cp_menu_item_options){0}));cp_ui_end(&u);CHECK(u.focus==99);in=(cp_input){0};in.activate=true;cp_ui_begin(&u,&canvas,&in,0,.016f);CHECK(cp_menu_item_ex(&u,99,(cp_rect){0,0,350,28},"Focused",true,false,(cp_menu_item_options){0}));cp_ui_end(&u);
 cp_ui_dispose(&u);
}

static cp_input queued_keys(const uint32_t *keys,size_t count){cp_input in={0};CHECK(count<=32);for(size_t i=0;i<count&&i<32;i++)in.keys[i]=(cp_key_event){keys[i],0,i>0};in.key_count=count;return in;}
static void queued_menus(bool context){
 cp_ui u;cp_ui_init(&u,text,NULL);bool open=true;cp_menu_entry items[]={{.label="A",.enabled=true,.keep_open=true},{.label="Disabled",.enabled=false},{.label="B",.enabled=true,.keep_open=true},{.separator=true},{.label="C",.enabled=true,.keep_open=true}};
 frame(&u,(cp_input){0},items,5,&open,context);u.focus=0;uint32_t many[]={CP_KEY_DOWN,CP_KEY_DOWN,CP_KEY_DOWN,CP_KEY_DOWN,CP_KEY_DOWN};cp_input in=queued_keys(many,5);in.up=true;frame(&u,in,items,5,&open,context);focused(&u,"A"); /* No focus: a positive net batch starts at the first item. */
 uint32_t two[]={CP_KEY_DOWN,CP_KEY_DOWN};frame(&u,queued_keys(two,2),items,5,&open,context);focused(&u,"C");uint32_t back[]={CP_KEY_UP,CP_KEY_UP,CP_KEY_UP,CP_KEY_UP};frame(&u,queued_keys(back,4),items,5,&open,context);focused(&u,"B");
 uint32_t ordered[]={CP_KEY_END,CP_KEY_UP,CP_KEY_HOME,CP_KEY_DOWN,CP_KEY_DOWN};frame(&u,queued_keys(ordered,5),items,5,&open,context);focused(&u,"C");uint32_t cancel[]={CP_KEY_DOWN,CP_KEY_UP};frame(&u,queued_keys(cancel,2),items,5,&open,context);focused(&u,"C");u.focus=0;frame(&u,queued_keys(cancel,2),items,5,&open,context);CHECK(u.focus==0);
 uint32_t filtered[]={CP_KEY_DOWN,CP_KEY_UP,CP_KEY_DOWN};in=queued_keys(filtered,3);in.keys[1].mods=CP_MOD_CMD;frame(&u,in,items,5,&open,context);focused(&u,"A"); /* Unavailable Command binding is not an editing key. */
 in=queued_keys(two,2);in.keys[0].mods=CP_MOD_SHIFT;in.keys[1].mods=CP_MOD_CTRL;frame(&u,in,items,5,&open,context);focused(&u,"C");
 in=queued_keys((uint32_t[]){CP_KEY_ESCAPE},1);in.keys[0].mods=CP_MOD_CMD;in.escape=true;frame(&u,in,items,5,&open,context);CHECK(open);in=queued_keys((uint32_t[]){CP_KEY_SPACE},1);in.keys[0].mods=CP_MOD_CTRL;in.activate=true;CHECK(frame(&u,in,items,5,&open,context)==-1&&open);
 in=queued_keys((uint32_t[]){CP_KEY_HOME,CP_KEY_ENTER},2);CHECK(frame(&u,in,items,5,&open,context)==0&&open);focused(&u,"A");in=queued_keys((uint32_t[]){CP_KEY_ESCAPE},1);frame(&u,in,items,5,&open,context);CHECK(!open);cp_ui_dispose(&u);
}
static uint64_t queued_bar_frame(cp_ui *u,cp_input input,cp_menu_node *nodes,size_t count){cp_ui_begin(u,&canvas,&input,0,.016f);uint64_t result=cp_menu_bar(u,60,(cp_rect){0,0,400,32},nodes,count);cp_ui_end(u);CHECK(!u->failed);return result;}
static void queued_bar(void){cp_ui u;cp_ui_init(&u,text,NULL);cp_menu_node child[]={{.label="Child A",.enabled=true,.key=101,.keep_open=true},{.label="Child disabled",.enabled=false},{.label="Child B",.enabled=true,.key=102,.keep_open=true}};cp_menu_node rows[]={{.label="More",.enabled=true,.children=child,.count=3},{.label="Command",.enabled=true,.key=103,.keep_open=true}};cp_menu_node other[]={{.label="Other A",.enabled=true,.key=201},{.label="Other B",.enabled=true,.key=202}};cp_menu_node top[]={{.label="File",.enabled=true,.children=rows,.count=2},{.label="Disabled top",.enabled=false,.children=other,.count=2},{.label="Edit",.enabled=true,.children=other,.count=2}};
 queued_bar_frame(&u,(cp_input){0},top,3);cp_input in={0};in.access_invoke=named(&u,"File");queued_bar_frame(&u,in,top,3);focused(&u,"More");
 in=queued_keys((uint32_t[]){CP_KEY_RIGHT,CP_KEY_DOWN},2);queued_bar_frame(&u,in,top,3);focused(&u,"Child B");
 in=queued_keys((uint32_t[]){CP_KEY_UP,CP_KEY_UP,CP_KEY_UP},3);queued_bar_frame(&u,in,top,3);focused(&u,"Child A");
 in=queued_keys((uint32_t[]){CP_KEY_LEFT,CP_KEY_DOWN,CP_KEY_HOME,CP_KEY_RIGHT,CP_KEY_END},5);queued_bar_frame(&u,in,top,3);focused(&u,"Child B");
 in=queued_keys((uint32_t[]){CP_KEY_LEFT,CP_KEY_LEFT,CP_KEY_END},3);queued_bar_frame(&u,in,top,3);focused(&u,"Other B");cp_access_node file_header,edit_header;CHECK(access_named(&u,"File",&file_header)&&access_named(&u,"Edit",&edit_header));CHECK(pixels[(int)(edit_header.rect.y+edit_header.rect.h*.5f)*400+(int)edit_header.rect.x+2]==u.theme.hover);CHECK(pixels[(int)(file_header.rect.y+file_header.rect.h*.5f)*400+(int)file_header.rect.x+2]==u.theme.background); /* Left closes child, then cycles top-level, skipping disabled. */
 in=queued_keys((uint32_t[]){CP_KEY_RIGHT,CP_KEY_RIGHT,CP_KEY_DOWN,CP_KEY_ENTER},4);CHECK(queued_bar_frame(&u,in,top,3)==102);focused(&u,"Child B");
 in=queued_keys((uint32_t[]){CP_KEY_LEFT,CP_KEY_HOME,CP_KEY_RIGHT},3);in.keys[2].mods=CP_MOD_CTRL;queued_bar_frame(&u,in,top,3);focused(&u,"More");CHECK(!named(&u,"Child A"));
 in=queued_keys((uint32_t[]){CP_KEY_RIGHT,CP_KEY_ESCAPE,CP_KEY_ESCAPE},3);queued_bar_frame(&u,in,top,3);CHECK(!named(&u,"More")&&!named(&u,"Other A"));focused(&u,"File");
 in=queued_keys((uint32_t[]){CP_KEY_DOWN,CP_KEY_RIGHT,CP_KEY_DOWN},3);queued_bar_frame(&u,in,top,3);focused(&u,"Child B");
 in=queued_keys((uint32_t[]){CP_KEY_ENTER},1);cp_ui_begin(&u,&canvas,&in,0,.016f);cp_ui_set_enabled(&u,false);CHECK(cp_menu_bar(&u,60,(cp_rect){0,0,400,32},top,3)==0);cp_ui_end(&u);cp_ui_dispose(&u);
}
int main(void){cp_canvas_init(&canvas,pixels,400,300,400,1);menus(false);menus(true);tall();bar();options();descriptions();bar_options();shortcut_labels();queued_menus(false);queued_menus(true);queued_bar();printf("Menu navigation/toggle checks=%d failures=%d\n",checks,failures);return failures?1:0;}
