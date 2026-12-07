#include "c_port_access.h"
#include "c_port_widgets.h"
#include "c_port_edit.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
static int checks,failures;
#define CHECK(x) do{checks++;if(!(x)){if(failures<20)fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);failures++;}}while(0)
static uint32_t pixels[800*600];static cp_canvas canvas;
static float fake_text(void *user,cp_canvas *c,cp_rect r,const char *s,float size,uint32_t color,bool draw){
    (void)user;(void)c;(void)r;(void)size;(void)color;(void)draw;size_t n=strlen(s),count=0;for(size_t i=0;i<n;i=cp_grapheme_next(s,n,i))count++;return (float)count*8;
}
static void begin(cp_ui *u,cp_input input){cp_ui_begin(u,&canvas,&input,1,1/60.0f);}
static cp_input click(float x,float y){cp_input in={0};in.mouse_x=x;in.mouse_y=y;in.pressed=in.released=true;return in;}
typedef struct {int init,drop;} lifetime;
static bool initialize(void *data,void *user){lifetime *l=user;l->init++;*(int *)data=42;return true;}
static void destroy(void *data,void *user){lifetime *l=user;CHECK(*(int *)data==42);l->drop++;}
static void state_tests(void){
    cp_ui u;cp_ui_init(&u,fake_text,NULL);lifetime l={0};void *stable=NULL;
    for(int frame=0;frame<1000;frame++){
        begin(&u,(cp_input){0});int *p=cp_local(&u,100,sizeof *p,initialize,destroy,&l);CHECK(p&&*p==42);
        if(!stable)stable=p;CHECK(p==stable);CHECK(((uintptr_t)p%16)==0);cp_ui_end(&u);
    }
    cp_state_stats stats=cp_ui_state_stats(&u);CHECK(l.init==1&&l.drop==0&&stats.allocations==1&&stats.entries==1);
    begin(&u,(cp_input){0});CHECK(cp_key_begin(&u,1));int *a=cp_local(&u,5,sizeof *a,NULL,NULL,NULL);uint64_t ida=cp_ui_id(&u,9);cp_key_end(&u);
    CHECK(cp_key_begin(&u,2));int *b=cp_local(&u,5,sizeof *b,NULL,NULL,NULL);uint64_t idb=cp_ui_id(&u,9);cp_key_end(&u);CHECK(a&&b&&a!=b&&ida!=idb);cp_ui_end(&u);
    for(int i=0;i<3;i++){begin(&u,(cp_input){0});cp_ui_end(&u);}CHECK(l.drop==1&&cp_ui_state_stats(&u).entries==0);cp_ui_dispose(&u);
}
typedef struct {size_t count,first,last;} rows;
static void row_callback(cp_ui *u,size_t index,cp_rect rect,void *user){(void)u;(void)rect;rows *r=user;if(!r->count)r->first=index;r->last=index;r->count++;}
static void cell_callback(cp_ui *u,size_t row,size_t column,cp_rect rect,void *user){(void)u;(void)row;(void)column;(void)rect;(*(size_t *)user)++;}
static void widgets(void){
    cp_ui u;cp_ui_init(&u,fake_text,NULL);float scroll=1000000;rows called={0};
    begin(&u,(cp_input){0});cp_virtual_list(&u,1,(cp_rect){0,0,200,100},100000,20,&scroll,row_callback,&called);cp_ui_end(&u);
    CHECK(called.count==5&&called.first==50000&&called.last==50004);CHECK(!u.failed);
    cp_input input={0};input.mouse_x=20;input.mouse_y=20;input.wheel=-100000;
    begin(&u,input);called=(rows){0};cp_virtual_list(&u,1,(cp_rect){0,0,200,100},100000,20,&scroll,row_callback,&called);cp_ui_end(&u);CHECK(scroll==1999900&&called.last==99999);
    bool value=false;int selected=0;begin(&u,click(20,20));CHECK(cp_switch(&u,2,(cp_rect){0,0,200,40},"Switch",&value)&&value);cp_ui_end(&u);
    begin(&u,click(20,20));bool old=cp_ui_set_enabled(&u,false);CHECK(!cp_switch(&u,2,(cp_rect){0,0,200,40},"Switch",&value)&&value);cp_ui_set_enabled(&u,old);cp_ui_end(&u);
    begin(&u,click(20,20));CHECK(cp_radio(&u,3,(cp_rect){0,0,200,40},"Radio",&selected,2)&&selected==2);cp_ui_end(&u);
    const char *labels[]={"One","Two","Three"};size_t tab=0;begin(&u,click(150,20));CHECK(cp_tabs(&u,4,(cp_rect){0,0,300,40},labels,3,&tab)&&tab==1);cp_ui_end(&u);
    float low=0.2f,high=0.8f;begin(&u,click(140,20));CHECK(cp_range_slider(&u,5,(cp_rect){0,0,200,40},&low,&high,0,1));cp_ui_end(&u);CHECK(low<=high&&high<0.8f);
    cp_color color={0.2f,0.3f,0.4f,1},copy=color;begin(&u,(cp_input){0});CHECK(!cp_color_picker(&u,6,(cp_rect){0,0,200,200},&color));cp_ui_end(&u);CHECK(memcmp(&color,&copy,sizeof color)==0);
    cp_date month={2024,2,1},date={2024,2,1};begin(&u,click(170,215));CHECK(cp_calendar(&u,7,(cp_rect){0,0,280,280},&month,&date));cp_ui_end(&u);CHECK(date.year==2024&&date.month==2&&date.day==29);
    cp_table_column columns[]={{"Name",100,true},{"Value",0,true}};cp_sort sort={0};size_t cells=0;scroll=0;
    begin(&u,click(20,10));CHECK(cp_table(&u,8,(cp_rect){0,0,300,120},columns,2,100000,20,&scroll,&sort,cell_callback,&cells));cp_ui_end(&u);CHECK(sort.column==0&&sort.direction==CP_SORT_ASCENDING&&cells==10);
    cp_tree_item nodes[]={{1,"Root",0,true,false,false},{2,"Child",1,false,false,false},{3,"Second",0,false,false,false}};scroll=0;
    begin(&u,click(8,10));CHECK(cp_tree(&u,9,(cp_rect){0,0,200,100},nodes,3,20,&scroll)&&nodes[0].open);cp_ui_end(&u);
    begin(&u,click(60,30));CHECK(cp_tree(&u,9,(cp_rect){0,0,200,100},nodes,3,20,&scroll)&&nodes[1].selected);cp_ui_end(&u);
    bool popup=true;begin(&u,(cp_input){0});cp_popup_token p=cp_popup_begin(&u,10,(cp_rect){20,20,200,100},&popup,true);CHECK(p.open&&u.modal_id);cp_popup_end(&u,p);cp_ui_end(&u);
    begin(&u,click(10,10));CHECK(!cp_button(&u,11,(cp_rect){0,0,100,30},"Blocked"));input=(cp_input){0};u.input.escape=true;p=cp_popup_begin(&u,10,(cp_rect){20,20,200,100},&popup,true);CHECK(!p.open&&!popup&&!u.modal_id);cp_ui_end(&u);
    cp_toasts toasts={0};char message[]="Saved";CHECK(cp_toast_push(&toasts,message,CP_SUCCESS,0,2));message[0]='X';CHECK(strcmp(toasts.items[0].message,"Saved")==0);
    begin(&u,(cp_input){0});u.time=3;cp_toast_draw(&u,&toasts,(cp_rect){0,0,800,600});cp_ui_end(&u);CHECK(!toasts.count);cp_toasts_dispose(&toasts);
    cp_ui_dispose(&u);
}
static void editor(void){
    const char *family="A\xf0\x9f\x91\xa8\xe2\x80\x8d\xf0\x9f\x91\xa9\xe2\x80\x8d\xf0\x9f\x91\xa7\xe2\x80\x8d\xf0\x9f\x91\xa6" "B";
    cp_editor *e=cp_editor_create(family,1024);CHECK(e!=NULL);cp_editor_move(e,-1,false,false);CHECK(cp_editor_delete(e,-1,false));CHECK(strcmp(cp_editor_text(e),"AB")==0);
    CHECK(cp_editor_undo(e)&&strcmp(cp_editor_text(e),family)==0);CHECK(cp_editor_redo(e)&&strcmp(cp_editor_text(e),"AB")==0);
    CHECK(cp_editor_reset(e,"e\xcc\x81"));CHECK(cp_editor_delete(e,-1,false)&&cp_editor_length(e)==0);
    CHECK(cp_editor_reset(e,"hello world"));cp_editor_select_all(e);CHECK(cp_editor_insert(e,"\xd8\xb3\xd9\x84\xd8\xa7\xd9\x85"));CHECK(cp_editor_undo(e)&&strcmp(cp_editor_text(e),"hello world")==0);
    CHECK(!cp_editor_insert(e,"\xc0\xaf"));cp_editor_destroy(e);
    e=cp_editor_create("",256);for(int i=0;i<100;i++)CHECK(cp_editor_insert(e,"a"));int undo=0;while(cp_editor_undo(e))undo++;CHECK(undo==63&&cp_editor_length(e)==37);cp_editor_destroy(e);
    CHECK(cp_utf8_contains_folded("\xc3\x84pfel","\xc3\xa4P"));CHECK(cp_utf8_contains_folded("\xd8\xb3\xd9\x84\xd8\xa7\xd9\x85","\xd9\x84\xd8\xa7"));
    CHECK(!cp_utf8_valid("\xed\xa0\x80",3));CHECK(cp_utf8_valid("\xef\xbf\xbd",3));
    cp_ui u;cp_ui_init(&u,fake_text,NULL);char value[256]="One\nTwo";u.focus=55;cp_input input={0};input.select_all=true;strcpy(input.text,"New\nText");
    begin(&u,input);CHECK(cp_textarea(&u,55,(cp_rect){0,0,200,100},value,sizeof value));cp_ui_end(&u);CHECK(strcmp(value,"New\nText")==0);
    input=(cp_input){0};input.undo=true;begin(&u,input);CHECK(cp_textarea(&u,55,(cp_rect){0,0,200,100},value,sizeof value));cp_ui_end(&u);CHECK(strcmp(value,"One\nTwo")==0);cp_ui_dispose(&u);
}
static void accessibility(void){
    cp_ui u;cp_ui_init(&u,fake_text,NULL);cp_access_node node;bool checked=false;char name[32]="Owned name",value[32]="Owned value";
    begin(&u,(cp_input){0});cp_access_put(&u,100,CP_ACCESS_EDIT,(cp_rect){0,0,200,30},name,value,0,0,0,CP_ACCESS_READONLY);
    CHECK(cp_access_count(&u)==0);cp_ui_end(&u);name[0]='X';value[0]='X';
    CHECK(cp_access_count(&u)==1&&cp_access_find(&u,100,&node));CHECK(!strcmp(node.name,"Owned name")&&!strcmp(node.value,"Owned value"));
    /* The published snapshot survives while the following frame is built. */
    begin(&u,(cp_input){0});cp_access_put(&u,100,CP_ACCESS_BUTTON,(cp_rect){0,0,200,30},"Updated","",0,0,0,0);
    CHECK(cp_access_find(&u,100,&node)&&node.role==CP_ACCESS_EDIT);cp_ui_end(&u);CHECK(cp_access_find(&u,100,&node)&&node.role==CP_ACCESS_BUTTON);
    cp_input input={0};input.access_invoke=101;begin(&u,input);CHECK(cp_checkbox(&u,101,(cp_rect){0,0,200,30},"Check",&checked));cp_ui_end(&u);
    CHECK(checked&&cp_access_find(&u,101,&node)&&(node.flags&CP_ACCESS_CHECKED));
    input=(cp_input){0};input.access_setvalue=102;input.access_number=0.75;float number=0;
    begin(&u,input);CHECK(cp_slider(&u,102,(cp_rect){0,0,200,30},&number,0,1));cp_ui_end(&u);CHECK(number==0.75f);
    input=(cp_input){0};input.access_setvalue=103;strcpy(input.access_text,"Accessible edit");char text[64]="Before";
    begin(&u,input);CHECK(cp_text_input(&u,103,(cp_rect){0,0,200,30},text,sizeof text));cp_ui_end(&u);CHECK(!strcmp(text,"Accessible edit"));
    begin(&u,(cp_input){0});cp_password_input(&u,104,(cp_rect){0,0,200,30},text,sizeof text);cp_ui_end(&u);
    CHECK(cp_access_find(&u,104,&node)&&(node.flags&CP_ACCESS_PASSWORD)&&!node.value[0]);
    for(size_t i=0;i<cp_access_count(&u);i++){cp_access_get(&u,i,&node);CHECK(!strstr(node.name,"Accessible edit")&&!strstr(node.value,"Accessible edit"));}
    begin(&u,(cp_input){0});cp_ui_set_enabled(&u,false);cp_checkbox(&u,105,(cp_rect){0,0,200,30},"Disabled",&checked);cp_ui_end(&u);CHECK(cp_access_find(&u,105,&node)&&(node.flags&CP_ACCESS_DISABLED));
    begin(&u,(cp_input){0});cp_ui_set_enabled(&u,true);cp_key_begin(&u,123);uint64_t id=cp_ui_id(&u,106);cp_sidebar_item(&u,106,(cp_rect){0,0,200,30},"Page",true);cp_key_end(&u);cp_ui_end(&u);
    CHECK(cp_access_find(&u,id,&node)&&node.role==CP_ACCESS_LISTITEM&&(node.flags&CP_ACCESS_SELECTED));
    cp_ui_dispose(&u);CHECK(!u.access_store);
}
static void panels(void){
    for(int side=CP_SIDE_LEFT;side<=CP_SIDE_BOTTOM;side++){
        cp_ui u;cp_ui_init(&u,fake_text,NULL);bool open=true;u.focus=55;
        begin(&u,(cp_input){0});cp_panel_token t=cp_sheet_begin(&u,1,(cp_side)side,200,"Panel",&open);CHECK(t.popup.open);
        CHECK(t.panel.x==(side==CP_SIDE_RIGHT?592:8)&&t.panel.y==(side==CP_SIDE_BOTTOM?392:8));
        CHECK(t.panel.w==(side<=CP_SIDE_RIGHT?200:784)&&t.panel.h==(side<=CP_SIDE_RIGHT?584:200));
        uint64_t child=cp_ui_id(&u,999);cp_button(&u,999,t.body,"Inside");cp_panel_end(&u,t);cp_ui_end(&u);
        cp_access_node node;CHECK(cp_access_find(&u,1,&node)&&node.role==CP_ACCESS_DIALOG&&!strcmp(node.name,"Panel"));CHECK(cp_access_find(&u,child,&node)&&node.parent==1);
        cp_input in={0};in.escape=true;begin(&u,in);t=cp_sheet_begin(&u,1,(cp_side)side,200,"Panel",&open);CHECK(!open&&!t.popup.open);cp_panel_end(&u,t);cp_ui_end(&u);CHECK(u.focus==55&&!u.modal_id);cp_ui_dispose(&u);
    }
    cp_ui u;cp_ui_init(&u,fake_text,NULL);bool open=true;begin(&u,(cp_input){0});cp_panel_token t=cp_sheet_begin(&u,1,CP_SIDE_RIGHT,200,"Panel",&open);cp_panel_end(&u,t);cp_ui_end(&u);
    begin(&u,click(20,300));CHECK(!cp_button(&u,777,(cp_rect){0,280,100,40},"Under"));t=cp_sheet_begin(&u,1,CP_SIDE_RIGHT,200,"Panel",&open);CHECK(!open&&!t.popup.open);cp_panel_end(&u,t);cp_ui_end(&u);cp_ui_dispose(&u);
    for(int mode=0;mode<3;mode++){
        cp_ui_init(&u,fake_text,NULL);open=true;begin(&u,(cp_input){0});t=cp_drawer_begin(&u,2,400,300,"Drawer",&open);cp_panel_end(&u,t);cp_ui_end(&u);
        cp_input in={0};in.pressed=in.down=true;in.mouse_x=300;in.mouse_y=308;
        begin(&u,in);t=cp_drawer_begin(&u,2,400,300,"Drawer",&open);cp_panel_end(&u,t);cp_ui_end(&u);
        in.pressed=false;in.mouse_y=mode==0?318:508;
        begin(&u,in);t=cp_drawer_begin(&u,2,400,300,"Drawer",&open);CHECK(open);cp_panel_end(&u,t);cp_ui_end(&u);
        in.down=false;in.released=true;in.cancel=mode==2;
        begin(&u,in);t=cp_drawer_begin(&u,2,400,300,"Drawer",&open);CHECK(open==(mode!=1));cp_panel_end(&u,t);cp_ui_end(&u);cp_ui_dispose(&u);
    }
    cp_ui_init(&u,fake_text,NULL);open=true;begin(&u,(cp_input){0});CHECK(cp_alert_dialog(&u,3,"Confirm?","Description","Cancel","Confirm",true,&open)==CP_ALERT_NONE);cp_ui_end(&u);
    begin(&u,click(450,365));CHECK(cp_alert_dialog(&u,3,"Confirm?","Description","Cancel","Confirm",true,&open)==CP_ALERT_CONFIRMED&&!open);cp_ui_end(&u);cp_ui_dispose(&u);
    cp_ui_init(&u,fake_text,NULL);bool expanded=false;cp_input in={0};in.access_expand=8;in.access_expanded=true;
    begin(&u,in);CHECK(cp_collapsible(&u,8,(cp_rect){0,0,300,30},"Expandable",&expanded)&&expanded);cp_ui_end(&u);
    cp_tree_item items[]={{1,"Parent",0,true,false,false},{2,"Child",1,false,false,false}};float scroll=0;in=(cp_input){0};in.access_expand=cp_id_u64(9,1);in.access_expanded=true;
    begin(&u,in);CHECK(cp_tree(&u,9,(cp_rect){0,0,300,100},items,2,30,&scroll)&&items[0].open);cp_ui_end(&u);
    in=(cp_input){0};in.access_invoke=cp_id_u64(9,1);in.mouse_x=0;
    begin(&u,in);CHECK(cp_tree(&u,9,(cp_rect){0,0,300,100},items,2,30,&scroll)&&items[0].selected&&items[0].open);cp_ui_end(&u);cp_ui_dispose(&u);
}
int main(void){cp_canvas_init(&canvas,pixels,800,600,800,1);state_tests();widgets();editor();accessibility();panels();printf("state/widget/editor checks=%d failures=%d\n",checks,failures);return failures?1:0;}

