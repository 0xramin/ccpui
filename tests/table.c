#include "c_port_table.h"
#include "c_port_access.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
static int checks,failures;static uint32_t pixels[400*300];static cp_canvas canvas;
#define CHECK(x) do{checks++;if(!(x)){if(failures<15)fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);failures++;}}while(0)
static float text(void *user,cp_canvas *c,cp_rect r,const char *s,float size,uint32_t color,bool draw){(void)user;(void)c;(void)r;(void)size;(void)color;(void)draw;return (float)strlen(s)*8;}
static void bitsets(void){cp_row_selection s={0};CHECK(cp_row_selection_resize(&s,257));bool expected[257]={0};unsigned seed=97;
    for(int trial=0;trial<2000;trial++){seed=seed*1664525u+1013904223u;size_t a=seed%300;seed=seed*1664525u+1013904223u;size_t b=seed%300;bool replace=(seed&1)!=0;
        if(seed&2){cp_row_selection_set(&s,a,replace);if(a<257)expected[a]=replace;}else{size_t first=a<b?a:b,end=a>b?a:b;cp_row_selection_range(&s,first,end,replace);if(replace)memset(expected,0,sizeof expected);for(size_t i=first;i<end&&i<257;i++)expected[i]=true;}
        size_t count=0,last=0;for(size_t i=0;i<257;i++){CHECK(cp_row_selection_contains(&s,i)==expected[i]);if(expected[i])count++;}CHECK(count==s.count);
        for(size_t row=cp_row_selection_next(&s,0);row!=SIZE_MAX;row=cp_row_selection_next(&s,row+1)){CHECK(row>=last&&expected[row]);last=row+1;}
    }CHECK(cp_row_selection_resize(&s,0)&&!s.count);CHECK(cp_row_selection_resize(&s,257)&&!s.count);for(size_t i=0;i<257;i++)CHECK(!cp_row_selection_contains(&s,i));cp_row_selection_dispose(&s);CHECK(!s.words&&!s.capacity);
}
typedef struct {size_t calls,first,last;bool button,clicked;} cells;
static void cell(cp_ui *u,size_t row,size_t column,cp_rect r,void *user){cells *c=user;if(!c->calls)c->first=row;c->last=row;c->calls++;if(c->button&&row==0&&column==0)c->clicked|=cp_button(u,1,r,"Child button");else{char value[64];snprintf(value,sizeof value,"%zu:%zu",row,column);cp_table_text(u,r,value,u->theme.text);}}
static cp_table_result frame(cp_ui *u,cp_input input,cp_table_options options,float *scroll,cells *c){cp_ui_begin(u,&canvas,&input,0,.016f);cp_table_column columns[]={{"Name",100,true,true,CP_CELL_START,0,0},{"Value",0,false,false,CP_CELL_END,0,0}};cp_table_result result=cp_table_ex(u,100,(cp_rect){0,0,300,120},columns,2,100000,20,scroll,options,cell,c);cp_ui_end(u);return result;}
static cp_input click(float x,float y){cp_input input={0};input.mouse_x=x;input.mouse_y=y;input.pressed=input.released=true;input.clicks=1;return input;}
static void tables(void){cp_ui u;cp_ui_init(&u,text,NULL);size_t selected=SIZE_MAX;float scroll=0,widths[2]={100,0};cp_row_selection selection={0};cp_sort sort={0};cp_table_options options=cp_table_default_options();options.selected=&selected;options.selection=&selection;options.sort=&sort;options.column_widths=widths;options.width_count=2;cells c={0};
    cp_table_result result=frame(&u,click(20,50),options,&scroll,&c);CHECK(result.changed&&result.clicked==1&&selected==1&&selection.count==1&&c.calls==10&&c.first==0&&c.last==4);
    cp_input input=click(20,110);input.shift=true;c=(cells){0};result=frame(&u,input,options,&scroll,&c);CHECK(result.changed&&selected==4&&selection.count==4&&cp_row_selection_contains(&selection,1)&&cp_row_selection_contains(&selection,4));
    input=click(20,70);input.ctrl=true;c=(cells){0};frame(&u,input,options,&scroll,&c);CHECK(selected==2&&selection.count==3&&!cp_row_selection_contains(&selection,2));
    input=(cp_input){0};input.secondary_released=true;input.mouse_x=20;input.mouse_y=90;c=(cells){0};result=frame(&u,input,options,&scroll,&c);CHECK(result.secondary==3&&selected==3&&selection.count==3);
    input=(cp_input){0};input.end=true;c=(cells){0};result=frame(&u,input,options,&scroll,&c);CHECK(result.changed&&selected==99999&&selection.count==1&&scroll==1999900&&c.calls==10&&c.last==99999);
    input=(cp_input){0};input.enter=true;c=(cells){0};result=frame(&u,input,options,&scroll,&c);CHECK(result.activated==99999);
    input=(cp_input){0};input.ctrl=input.select_all=true;c=(cells){0};result=frame(&u,input,options,&scroll,&c);CHECK(result.changed&&selection.count==100000);
    input=(cp_input){0};input.keys[0]=(cp_key_event){CP_KEY_PAGEUP,0,false};input.key_count=1;c=(cells){0};frame(&u,input,options,&scroll,&c);CHECK(selected==99994&&selection.count==1);
    selected=SIZE_MAX;scroll=0;cp_row_selection_clear(&selection);input=click(20,30);input.clicks=2;c=(cells){0};result=frame(&u,input,options,&scroll,&c);CHECK(result.activated==0&&selected==0);
    input=(cp_input){0};input.pressed=input.down=true;input.mouse_x=99;input.mouse_y=10;c=(cells){0};frame(&u,input,options,&scroll,&c);
    input.pressed=false;input.mouse_x=129;c=(cells){0};result=frame(&u,input,options,&scroll,&c);CHECK(result.widths_changed&&widths[0]==130&&u.cursor==CP_CURSOR_RESIZE_H);
    input.down=false;input.released=true;c=(cells){0};frame(&u,input,options,&scroll,&c);input=(cp_input){0};input.enter=true;c=(cells){0};result=frame(&u,input,options,&scroll,&c);CHECK(result.widths_changed&&widths[0]==0);
    c=(cells){0};result=frame(&u,click(20,10),options,&scroll,&c);CHECK(result.sort_changed&&sort.column==0&&sort.direction==CP_SORT_ASCENDING);
    selected=SIZE_MAX;cp_row_selection_clear(&selection);c=(cells){.button=true};result=frame(&u,click(20,30),options,&scroll,&c);CHECK(c.clicked&&result.clicked==SIZE_MAX&&selected==SIZE_MAX&&!selection.count);
    cp_access_node table;CHECK(cp_access_find(&u,100,&table)&&table.role==CP_ACCESS_TABLE&&(table.flags&CP_ACCESS_MULTISELECT));size_t row_nodes=0;for(size_t i=0;i<cp_access_count(&u);i++){cp_access_node n;cp_access_get(&u,i,&n);if(n.role==CP_ACCESS_ROW){CHECK(n.parent==100&&n.size_of_set==100000);row_nodes++;}}CHECK(row_nodes==5);
    cp_input press={0};press.mouse_x=20;press.mouse_y=20;press.pressed=press.down=true;cp_ui_begin(&u,&canvas,&press,0,.016f);CHECK(!cp_button(&u,500,(cp_rect){0,0,100,40},"Cancel test"));cp_ui_end(&u);
    press.pressed=press.down=false;press.released=press.cancel=true;cp_ui_begin(&u,&canvas,&press,0,.016f);CHECK(!cp_button(&u,500,(cp_rect){0,0,100,40},"Cancel test"));cp_ui_end(&u);
    cp_ui_dispose(&u);cp_row_selection_dispose(&selection);
}
int main(void){cp_canvas_init(&canvas,pixels,400,300,400,1);bitsets();tables();printf("table/selection checks=%d failures=%d\n",checks,failures);return failures?1:0;}
