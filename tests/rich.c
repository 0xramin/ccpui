#include "c_port_rich.h"
#include "c_port_edit.h"
#include "c_port_widgets.h"
#include "c_port_access.h"
#include <stdio.h>
#include <string.h>
#include <math.h>
static int checks,failures;static uint32_t pixels[400*300];static cp_canvas canvas;
#define CHECK(x) do{checks++;if(!(x)){if(failures<15)fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);failures++;}}while(0)
static float text(void *user,cp_canvas *c,cp_rect rect,const char *s,float size,uint32_t color,bool draw){
    (void)user;(void)c;(void)rect;(void)size;(void)color;(void)draw;size_t n=strlen(s),count=0;for(size_t at=0;at<n;at=cp_grapheme_next(s,n,at))count++;return (float)count*8;
}
static void begin(cp_ui *u,cp_input input){cp_ui_begin(u,&canvas,&input,0,1.0f/60);}
static cp_rich_options options={true,false,16,24,0,CP_TEXT_START};
static void wrapping(void){
    cp_ui u;cp_ui_init(&u,text,NULL);
    const char *cases[]={"Lines break after spaces and nowhere inside a word","\xe4\xb8\xad\xe6\x96\x87\xe5\x9c\xa8\xe5\xad\x97\xe4\xb8\x8e\xe5\xad\x97\xe4\xb9\x8b\xe9\x97\xb4\xe6\x8d\xa2\xe8\xa1\x8c","Mixed Chinese and English, cut mid word"};
    for(size_t test=0;test<3;test++){
        const char *value=cases[test];size_t n=strlen(value);cp_rich_run plain={value,CP_RICH_TEXT,0,0,0};
        begin(&u,(cp_input){0});cp_rich_result a=cp_rich_text(&u,1,(cp_rect){0,0,56,300},&plain,1,options);cp_ui_end(&u);CHECK(a.lines>1);
        for(size_t cut=1;cut<n;cut++){
            if(!cp_utf8_valid(value,cut))continue;char left[256],right[256];memcpy(left,value,cut);left[cut]=0;strcpy(right,value+cut);
            cp_rich_run runs[]={{left,CP_RICH_TEXT,0,0,0},{right,CP_RICH_TEXT,0,0,0}};
            begin(&u,(cp_input){0});cp_rich_result b=cp_rich_text(&u,2,(cp_rect){0,0,56,300},runs,2,options);cp_ui_end(&u);
            CHECK(a.lines==b.lines&&a.height==b.height&&a.width==b.width&&!u.failed);
        }
    }
    cp_rich_run lines={"a\r\nb\nc\n",CP_RICH_TEXT,0,0,0};begin(&u,(cp_input){0});cp_rich_result result=cp_rich_text(&u,3,(cp_rect){0,0,300,300},&lines,1,options);cp_ui_end(&u);CHECK(result.lines==4);
    options.line_clamp=2;begin(&u,(cp_input){0});result=cp_rich_text(&u,3,(cp_rect){0,0,300,300},&lines,1,options);cp_ui_end(&u);CHECK(result.lines==2&&result.height==48);options.line_clamp=0;
    cp_ui_dispose(&u);
}
static void interaction(void){
    cp_ui u;cp_ui_init(&u,text,NULL);cp_rich_run runs[]={{"Assigned to ",CP_RICH_TEXT,0,0,0},{"@ada lovelace",CP_RICH_TAG,0,0,7},{" read ",CP_RICH_TEXT,0,0,0},{"plan",CP_RICH_LINK,0,0,8},{" now",CP_RICH_TEXT,CP_RICH_BOLD|CP_RICH_ITALIC,0,0}};
    begin(&u,(cp_input){0});cp_rich_text(&u,10,(cp_rect){0,0,180,300},runs,5,options);cp_ui_end(&u);
    cp_access_node link={0};size_t links=0;for(size_t i=0;i<cp_access_count(&u);i++){cp_access_node node;cp_access_get(&u,i,&node);if(node.role==CP_ACCESS_LINK){links++;if(!strcmp(node.name,"@ada lovelace"))link=node;}}
    CHECK(links==2&&link.rect.h==24&&link.parent==10);
    cp_input input={0};input.mouse_x=link.rect.x+link.rect.w/2;input.mouse_y=link.rect.y+12;input.pressed=input.released=true;
    begin(&u,input);cp_rich_result result=cp_rich_text(&u,10,(cp_rect){0,0,180,300},runs,5,options);cp_ui_end(&u);CHECK(result.clicked_key==7);
    begin(&u,input);cp_ui_set_enabled(&u,false);result=cp_rich_text(&u,10,(cp_rect){0,0,180,300},runs,5,options);cp_ui_end(&u);CHECK(!result.clicked_key);
    u.focus=0;input=(cp_input){0};input.tab=true;
    begin(&u,input);cp_rich_text(&u,10,(cp_rect){0,0,180,300},runs,5,options);cp_ui_end(&u);CHECK(u.focus==link.id);
    input=(cp_input){0};input.activate=true;begin(&u,input);result=cp_rich_text(&u,10,(cp_rect){0,0,180,300},runs,5,options);cp_ui_end(&u);CHECK(result.clicked_key==7);
    u.focus=10;options.selectable=true;input=(cp_input){0};input.select_all=true;
    begin(&u,input);result=cp_rich_text(&u,10,(cp_rect){0,0,180,300},runs,5,options);cp_ui_end(&u);CHECK(result.selection_changed);
    char copied[256];CHECK(cp_rich_selection(&u,10,copied,sizeof copied)>1&&!strcmp(copied,"Assigned to @ada lovelace read plan now"));
    char tiny[2]={'X','Y'};CHECK(cp_rich_selection(&u,10,tiny,2)>2&&tiny[0]=='X'&&tiny[1]=='Y');
    cp_rich_run utf8={"e\xcc\x81\xf0\x9f\x91\xa8\xe2\x80\x8d\xf0\x9f\x91\xa9",CP_RICH_TEXT,0,0,0};
    begin(&u,input);cp_rich_text(&u,10,(cp_rect){0,0,300,100},&utf8,1,options);cp_ui_end(&u);CHECK(cp_rich_selection(&u,10,copied,sizeof copied)==strlen(utf8.text)+1&&!strcmp(copied,utf8.text));
    CHECK(u.font.weight==400&&!u.font.italic&&!strcmp(u.font.family,"Segoe UI"));cp_ui_dispose(&u);options.selectable=false;
}
static cp_rich_result click_frame(cp_ui *u,cp_input input,const cp_rich_run *runs,size_t count){begin(u,input);cp_rich_result result=cp_rich_text(u,91,(cp_rect){0,0,350,120},runs,count,(cp_rich_options){true,true,16,24,0,CP_TEXT_START});cp_ui_end(u);return result;}
static void multi_click(void){
    cp_ui u;cp_ui_init(&u,text,NULL);cp_rich_run runs[]={{"hello ",CP_RICH_TEXT,0,0,0},{"wonder",CP_RICH_TEXT,CP_RICH_BOLD,0,0},{"ful ",CP_RICH_TEXT,CP_RICH_ITALIC,0,0},{"link",CP_RICH_LINK,0,0,8},{" ",CP_RICH_TEXT,0,0,0},{"tag",CP_RICH_TAG,0,0,9}};char selected[128];cp_input in={0};in.mouse_x=64;in.mouse_y=12;in.clicks=2;in.pressed=in.down=true;
    cp_rich_result result=click_frame(&u,in,runs,6);CHECK(result.selection_changed&&!result.clicked_key);CHECK(cp_rich_selection(&u,91,selected,sizeof selected)==10&&!strcmp(selected,"wonderful"));
    in.pressed=false;in.mouse_x=0;result=click_frame(&u,in,runs,6);CHECK(result.selection_changed&&!result.clicked_key);CHECK(cp_rich_selection(&u,91,selected,sizeof selected)==7&&!strcmp(selected,"hello "));in.down=false;in.released=true;click_frame(&u,in,runs,6);
    in=(cp_input){0};in.mouse_x=8;in.mouse_y=12;in.clicks=3;in.pressed=in.down=true;result=click_frame(&u,in,runs,6);CHECK(result.selection_changed&&!result.clicked_key);CHECK(cp_rich_selection(&u,91,selected,sizeof selected)==25&&!strcmp(selected,"hello wonderful link tag"));
    in.pressed=false;in.mouse_x=48;click_frame(&u,in,runs,6);CHECK(cp_rich_selection(&u,91,selected,sizeof selected)==7&&!strcmp(selected,"hello "));in.down=false;in.released=true;click_frame(&u,in,runs,6);
    /* A multi-click over an actual link/tag retains activation rather than selecting. */
    for(unsigned clicks=2;clicks<=3;clicks++)for(unsigned target=0;target<2;target++){cp_access_node link={0};for(size_t i=0;i<cp_access_count(&u);i++){cp_access_node n;cp_access_get(&u,i,&n);if(n.role==CP_ACCESS_LINK&&!strcmp(n.name,target?"tag":"link"))link=n;}CHECK(link.id!=0);in=(cp_input){0};in.mouse_x=link.rect.x+link.rect.w*.5f;in.mouse_y=link.rect.y+12;in.pressed=in.released=true;in.clicks=clicks;result=click_frame(&u,in,runs,6);CHECK(result.clicked_key==(target?9:8)&&!result.selection_changed);CHECK(cp_rich_selection(&u,91,selected,sizeof selected)==7&&!strcmp(selected,"hello "));}
    /* Shift+drag keeps the pre-existing logical anchor, as Cursor::move_to does. */
    in=(cp_input){0};in.mouse_x=8;in.mouse_y=12;in.pressed=in.released=true;click_frame(&u,in,runs,6);in.released=false;in.pressed=in.down=in.shift=true;in.mouse_x=32;click_frame(&u,in,runs,6);CHECK(cp_rich_selection(&u,91,selected,sizeof selected)==4&&!strcmp(selected,"ell"));in.pressed=false;in.mouse_x=40;click_frame(&u,in,runs,6);CHECK(cp_rich_selection(&u,91,selected,sizeof selected)==5&&!strcmp(selected,"ello"));cp_ui_dispose(&u);
}
static bool named(cp_ui *u,cp_access_role role,const char *name,cp_access_node *out){for(size_t i=0;i<cp_access_count(u);i++){cp_access_node n;if(cp_access_get(u,i,&n)&&n.role==role&&!strcmp(n.name,name)){if(out)*out=n;return true;}}return false;}
static cp_rich_result touch_frame(cp_ui *u,cp_input input,const cp_rich_run *runs,size_t count){begin(u,input);cp_rich_result r=cp_rich_text(u,81,(cp_rect){20,60,300,120},runs,count,(cp_rich_options){true,true,16,24,0,CP_TEXT_START});cp_ui_end(u);return r;}
static void touch_selection(void){
    cp_ui u;cp_ui_init(&u,text,NULL);cp_rich_run runs[]={{"hello ",CP_RICH_TEXT,0,0,0},{"wonder",CP_RICH_LINK,CP_RICH_BOLD,0,7},{"ful ",CP_RICH_TEXT,CP_RICH_ITALIC,0,0},{"world",CP_RICH_TEXT,0,0,0}};char selected[128];cp_access_node front={0},back={0},all={0};
    touch_frame(&u,(cp_input){0},runs,4);cp_input in={0};in.mouse_x=84;in.mouse_y=72;in.touch=true;in.touch_long_pressed=true;in.secondary_pressed=in.secondary_released=true;in.pressed=in.released=true;
    cp_rich_result result=touch_frame(&u,in,runs,4);CHECK(!result.clicked_key&&result.selection_changed&&u.focus==81);CHECK(u.input_used&&!u.input.secondary_pressed&&!u.input.secondary_released);CHECK(cp_rich_selection(&u,81,selected,sizeof selected)==10&&!strcmp(selected,"wonderful"));
    CHECK(named(&u,CP_ACCESS_CUSTOM,"Selection start",&front));CHECK(named(&u,CP_ACCESS_CUSTOM,"Selection end",&back));CHECK(front.parent==81&&back.parent==81&&(front.flags&CP_ACCESS_DRAGGABLE));CHECK(fabsf(front.rect.x+14-68)<.01f&&fabsf(back.rect.x+14-140)<.01f);
    CHECK(named(&u,CP_ACCESS_BUTTON,u.locale.copy,NULL));CHECK(named(&u,CP_ACCESS_BUTTON,u.locale.select_all,&all));CHECK(!named(&u,CP_ACCESS_BUTTON,u.locale.cut,NULL)&&!named(&u,CP_ACCESS_BUTTON,u.locale.paste,NULL));
    /* The helper owns handle capture; crossing or meeting the other end is ignored. */
    in=(cp_input){0};in.touch=true;in.touch_started=true;in.down=true;in.mouse_x=front.rect.x+14;in.mouse_y=72;touch_frame(&u,in,runs,4);
    in.touch_started=false;in.mouse_x=156;touch_frame(&u,in,runs,4);CHECK(cp_rich_selection(&u,81,selected,sizeof selected)==10&&!strcmp(selected,"wonderful"));
    in.mouse_x=140;touch_frame(&u,in,runs,4);CHECK(cp_rich_selection(&u,81,selected,sizeof selected)==10&&!strcmp(selected,"wonderful"));
    in.mouse_x=84;result=touch_frame(&u,in,runs,4);CHECK(result.selection_changed&&!result.clicked_key);CHECK(cp_rich_selection(&u,81,selected,sizeof selected)==8&&!strcmp(selected,"nderful"));
    in.down=false;in.released=in.touch_ended=true;touch_frame(&u,in,runs,4);touch_frame(&u,(cp_input){0},runs,4);CHECK(named(&u,CP_ACCESS_BUTTON,u.locale.select_all,&all));
    canvas.scale=2;begin(&u,(cp_input){0});cp_irect dpi_clip=canvas.clip;canvas.clip=(cp_irect){200,130,300,160};cp_rich_text(&u,81,(cp_rect){20,60,300,120},runs,4,(cp_rich_options){true,true,16,24,0,CP_TEXT_START});canvas.clip=dpi_clip;cp_ui_end(&u);canvas.scale=1;CHECK(!named(&u,CP_ACCESS_CUSTOM,"Selection start",NULL));CHECK(named(&u,CP_ACCESS_CUSTOM,"Selection end",&back));CHECK(fabsf(back.rect.x+14-140)<.01f&&fabsf(back.rect.y-65)<.01f&&fabsf(back.rect.h-27)<.01f);
    in=(cp_input){0};in.access_invoke=all.id;result=touch_frame(&u,in,runs,4);CHECK(result.selection_changed);CHECK(cp_rich_selection(&u,81,selected,sizeof selected)==22&&!strcmp(selected,"hello wonderful world"));
    /* A claimed long press cannot leak to an app context menu or another owner. */
    in=(cp_input){0};in.touch=true;in.touch_long_pressed=true;in.secondary_pressed=in.secondary_released=true;in.mouse_x=84;in.mouse_y=72;begin(&u,in);cp_rich_text(&u,81,(cp_rect){20,60,300,120},runs,4,(cp_rich_options){true,true,16,24,0,CP_TEXT_START});CHECK(u.input_used&&!u.input.secondary_pressed&&!u.input.secondary_released);cp_rich_text(&u,92,(cp_rect){20,60,300,120},runs,4,(cp_rich_options){true,true,16,24,0,CP_TEXT_START});CHECK(u.focus==81&&cp_rich_selection(&u,92,selected,sizeof selected)==1);cp_ui_end(&u);
    in=(cp_input){0};in.access_invoke=all.id;touch_frame(&u,in,runs,4);
    /* Endpoint visibility follows the owner's physical clip, not overlay bounds. */
    begin(&u,(cp_input){0});cp_irect old=canvas.clip;canvas.clip=(cp_irect){20,65,100,80};cp_rich_text(&u,81,(cp_rect){20,60,300,120},runs,4,(cp_rich_options){true,true,16,24,0,CP_TEXT_START});canvas.clip=old;cp_ui_end(&u);
    CHECK(named(&u,CP_ACCESS_CUSTOM,"Selection start",&front));CHECK(!named(&u,CP_ACCESS_CUSTOM,"Selection end",NULL));CHECK(fabsf(front.rect.y+12-65)<.01f&&fabsf(front.rect.h-27)<.01f);
    in=(cp_input){0};in.escape=true;touch_frame(&u,in,runs,4);CHECK(cp_rich_selection(&u,81,selected,sizeof selected)==1);CHECK(!named(&u,CP_ACCESS_CUSTOM,"Selection start",NULL));
    /* A readonly mixed-style owner retains its font/theme for its floating UI. */
    begin(&u,(cp_input){0});cp_set_font(&u,"Arial",500,true);cp_theme owner=u.theme;owner.accent=0xff12ab34;u.theme=owner;in=(cp_input){0};in.touch=true;in.touch_long_pressed=true;in.mouse_x=84;in.mouse_y=72;u.input=in;cp_rich_text(&u,81,(cp_rect){20,60,300,120},runs,4,(cp_rich_options){true,true,16,24,0,CP_TEXT_START});CHECK(u.font.weight==500&&u.font.italic&&!strcmp(u.font.family,"Arial"));u.theme=cp_dark_theme();cp_set_font(&u,"Segoe UI",400,false);cp_ui_end(&u);
    CHECK(named(&u,CP_ACCESS_CUSTOM,"Selection start",&front));int px=(int)(front.rect.x+14),py=(int)(front.rect.y+17);CHECK(px>=0&&px<400&&py>=0&&py<300&&pixels[py*400+px]==owner.accent);CHECK(u.font.weight==400&&!u.font.italic&&!strcmp(u.font.family,"Segoe UI"));CHECK(u.theme.accent==cp_dark_theme().accent);
    /* RTL logical front/back are visually reversed without a native text backend. */
    cp_rich_run arabic={"\xd8\xb3\xd9\x84\xd8\xa7\xd9\x85",CP_RICH_TEXT,0,0,0};
    in=(cp_input){0};in.touch=true;in.touch_long_pressed=true;in.mouse_x=310;in.mouse_y=72;result=touch_frame(&u,in,&arabic,1);CHECK(!result.clicked_key);CHECK(cp_rich_selection(&u,81,selected,sizeof selected)==strlen(arabic.text)+1&&!strcmp(selected,arabic.text));CHECK(named(&u,CP_ACCESS_CUSTOM,"Selection start",&front)&&named(&u,CP_ACCESS_CUSTOM,"Selection end",&back));CHECK(front.rect.x>back.rect.x);
    cp_rich_run wrapped={"one two three four five",CP_RICH_TEXT,0,0,0};in=(cp_input){0};in.touch=true;in.touch_long_pressed=true;in.mouse_x=30;in.mouse_y=72;begin(&u,in);cp_rich_text(&u,81,(cp_rect){20,60,56,120},&wrapped,1,(cp_rich_options){true,true,16,24,1,CP_TEXT_START});cp_ui_end(&u);CHECK(named(&u,CP_ACCESS_BUTTON,u.locale.select_all,&all));in=(cp_input){0};in.access_invoke=all.id;begin(&u,in);cp_rich_text(&u,81,(cp_rect){20,60,56,120},&wrapped,1,(cp_rich_options){true,true,16,24,1,CP_TEXT_START});cp_ui_end(&u);CHECK(cp_rich_selection(&u,81,selected,sizeof selected)==strlen(wrapped.text)+1&&!strcmp(selected,wrapped.text));CHECK(named(&u,CP_ACCESS_CUSTOM,"Selection start",NULL)&&!named(&u,CP_ACCESS_CUSTOM,"Selection end",NULL));
    CHECK(named(&u,CP_ACCESS_BUTTON,u.locale.select_all,&all));cp_rich_run trailing={"tail\n",CP_RICH_TEXT,0,0,0};in=(cp_input){0};in.access_invoke=all.id;begin(&u,in);cp_rich_text(&u,81,(cp_rect){20,60,300,120},&trailing,1,(cp_rich_options){true,true,16,24,0,CP_TEXT_CENTER});cp_ui_end(&u);CHECK(named(&u,CP_ACCESS_CUSTOM,"Selection end",&back));CHECK(fabsf(back.rect.x+14-170)<.01f&&fabsf(back.rect.y-84)<.01f);
    in=(cp_input){0};in.right=true;begin(&u,in);cp_rich_text(&u,81,(cp_rect){20,60,300,120},&trailing,1,(cp_rich_options){true,true,16,24,0,CP_TEXT_CENTER});cp_ui_end(&u);CHECK(cp_rich_selection(&u,81,selected,sizeof selected)==1);CHECK(!named(&u,CP_ACCESS_CUSTOM,"Selection start",NULL)&&!named(&u,CP_ACCESS_BUTTON,u.locale.select_all,NULL));
    begin(&u,(cp_input){0});cp_rich_text(&u,81,(cp_rect){20,60,300,120},runs,4,(cp_rich_options){true,false,16,24,0,CP_TEXT_START});cp_ui_end(&u);CHECK(!named(&u,CP_ACCESS_CUSTOM,"Selection start",NULL));cp_ui_dispose(&u);
}

typedef struct {char text[128];cp_font_desc font;cp_rect rect;uint32_t color;} trace_draw;
typedef struct {cp_font_desc font;trace_draw draw[128];size_t count,measures;} trace;
static bool trace_font(void *user,const cp_font_desc *font){((trace *)user)->font=*font;return true;}
static float trace_text(void *user,cp_canvas *c,cp_rect rect,const char *s,float size,uint32_t color,bool draw){trace *t=user;(void)c;(void)size;if(draw){if(t->count<128){trace_draw *d=t->draw+t->count++;snprintf(d->text,sizeof d->text,"%s",s);d->font=t->font;d->rect=rect;d->color=color;}}else t->measures++;size_t n=strlen(s),count=0;for(size_t at=0;at<n;at=cp_grapheme_next(s,n,at))count++;return (float)count*8;}
static void tracing(cp_ui *u,trace *t){memset(t,0,sizeof *t);cp_ui_init(u,trace_text,t);u->font_backend=trace_font;t->font=u->font;}
static cp_rich_result traced_frame(cp_ui *u,trace *t,cp_input input,cp_rect r,const cp_rich_run *runs,size_t count,cp_rich_options o){t->count=t->measures=0;begin(u,input);cp_rich_result result=cp_rich_text(u,500,r,runs,count,o);cp_ui_end(u);return result;}
static void run_options(void){
    cp_ui u;trace t;tracing(&u,&t);cp_rich_run runs[]={
        {.text="A",.font_weight=650,.flags=CP_RICH_ITALIC,.background=0xff12ab34,.has_background=true},
        {.text="B",.font_weight=950,.mono=true,.color=0xff123456,.has_color=true},
        {.text="C",.kind=CP_RICH_CODE,.font_weight=450,.background=0,.has_background=true,.color=0,.has_color=true}};
    cp_rect r={20,30,200,30};cp_rich_result result=traced_frame(&u,&t,(cp_input){0},r,runs,3,(cp_rich_options){.size=16,.line_height=24,.color=0xff876543});
    CHECK(result.lines==1&&!u.failed&&t.count==3);CHECK(t.draw[0].font.weight==650&&t.draw[0].font.italic&&!strcmp(t.draw[0].font.family,"Segoe UI"));CHECK(t.draw[0].color==0xff876543);CHECK(t.draw[1].font.weight==950&&!t.draw[1].font.italic&&!strcmp(t.draw[1].font.family,"Consolas"));CHECK(t.draw[1].color==0xff123456);CHECK(t.draw[2].font.weight==450&&!strcmp(t.draw[2].font.family,"Consolas"));CHECK(t.draw[2].color==0);CHECK(pixels[40*400+23]==0xff12ab34);CHECK(pixels[40*400+32]==u.theme.background);CHECK(pixels[40*400+39]==u.theme.background);CHECK(u.font.weight==400&&!u.font.italic&&!strcmp(u.font.family,"Segoe UI"));CHECK(!strcmp(t.font.family,"Segoe UI")&&t.font.weight==400);
    cp_rich_run plain={.text="mono",.mono=true};traced_frame(&u,&t,(cp_input){0},r,&plain,1,(cp_rich_options){.color=0,.has_color=true});CHECK(t.count==1&&t.draw[0].color==0&&!strcmp(t.draw[0].font.family,"Consolas"));CHECK(pixels[40*400+23]==u.theme.background);
    for(int kind=CP_RICH_TEXT;kind<=CP_RICH_TAG;kind++){cp_rich_run own={.text="own",.kind=(cp_rich_kind)kind,.background=0xff45ab67,.color=0xfffedcba,.font_weight=650};traced_frame(&u,&t,(cp_input){0},r,&own,1,(cp_rich_options){0});CHECK(t.count==1&&t.draw[0].color==0xfffedcba&&t.draw[0].font.weight==650);CHECK(pixels[40*400+28]==0xff45ab67);}
    plain.font_weight=1001;traced_frame(&u,&t,(cp_input){0},r,&plain,1,(cp_rich_options){0});CHECK(u.failed&&t.count==0);CHECK(u.font.weight==400&&!strcmp(u.font.family,"Segoe UI"));cp_ui_dispose(&u);
}
static void ellipsis_options(void){
    cp_ui u;trace t;tracing(&u,&t);cp_rich_run run={.text="abc def ghi"};cp_rich_options o={.truncate=true,.size=16,.line_height=24};cp_rich_result r=traced_frame(&u,&t,(cp_input){0},(cp_rect){0,0,56,120},&run,1,o);
    CHECK(r.lines==1&&r.width==56&&t.count==2);CHECK(!strcmp(t.draw[0].text,"abc de"));CHECK(!strcmp(t.draw[1].text,"\xe2\x80\xa6")&&t.draw[1].rect.x==48);
    r=traced_frame(&u,&t,(cp_input){0},(cp_rect){0,0,96,120},&run,1,o);CHECK(r.width==88&&t.count==1&&!strcmp(t.draw[0].text,run.text));
    r=traced_frame(&u,&t,(cp_input){0},(cp_rect){0,0,4,120},&run,1,o);CHECK(r.lines==1&&t.count==1&&!strcmp(t.draw[0].text,"\xe2\x80\xa6"));
    run.text="one two three four five";o=(cp_rich_options){.line_clamp=2,.size=16,.line_height=24};r=traced_frame(&u,&t,(cp_input){0},(cp_rect){0,0,56,120},&run,1,o);CHECK(r.lines==2&&r.height==48);CHECK(!strcmp(t.draw[t.count-1].text,"\xe2\x80\xa6")&&t.draw[t.count-1].rect.y==24);CHECK(!strcmp(t.draw[0].text,"one"));
    run.text="one\n \n\t ";o.line_clamp=1;r=traced_frame(&u,&t,(cp_input){0},(cp_rect){0,0,56,120},&run,1,o);CHECK(r.lines==1&&t.count==1&&!strcmp(t.draw[0].text,"one"));
    run.text="one\n\ntwo";r=traced_frame(&u,&t,(cp_input){0},(cp_rect){0,0,56,120},&run,1,o);CHECK(r.lines==1&&t.count==2&&!strcmp(t.draw[1].text,"\xe2\x80\xa6"));
    run.text="\xd7\x90\xd7\x91\xd7\x92\xd7\x93\xd7\x94\xd7\x95";o=(cp_rich_options){.truncate=true,.size=16,.line_height=24};r=traced_frame(&u,&t,(cp_input){0},(cp_rect){0,0,40,120},&run,1,o);CHECK(t.count==2&&r.width==40);CHECK(t.draw[0].rect.x==8&&t.draw[1].rect.x==0);
    /* A clamped paragraph must not lay out its entire hidden tail. */
    char huge[12001];for(size_t i=0;i<12000;i++)huge[i]=i%4==3?' ':'a';huge[12000]=0;run.text=huge;o=(cp_rich_options){.line_clamp=1};r=traced_frame(&u,&t,(cp_input){0},(cp_rect){0,0,56,120},&run,1,o);CHECK(r.lines==1&&t.count>=1&&t.measures<100);cp_ui_dispose(&u);
}
static void clipped_links(void){
    cp_ui u;trace t;tracing(&u,&t);cp_rich_run runs[]={{.text="abc "},{.text="long link",.kind=CP_RICH_LINK,.key=7}};cp_rich_options o={.truncate=true};cp_access_node link;
    traced_frame(&u,&t,(cp_input){0},(cp_rect){0,0,40,100},runs,2,o);CHECK(!named(&u,CP_ACCESS_LINK,"long link",NULL));
    cp_rich_run run={.text="abcdefgh",.kind=CP_RICH_LINK,.key=9};cp_rich_result r=traced_frame(&u,&t,(cp_input){0},(cp_rect){0,0,40,100},&run,1,o);CHECK(named(&u,CP_ACCESS_LINK,run.text,&link)&&link.rect.w==32);cp_input in={0};in.mouse_x=36;in.mouse_y=12;in.pressed=in.released=true;r=traced_frame(&u,&t,in,(cp_rect){0,0,40,100},&run,1,o);CHECK(!r.clicked_key);
    in.mouse_x=12;r=traced_frame(&u,&t,in,(cp_rect){0,0,40,100},&run,1,o);CHECK(r.clicked_key==9);
    u.focus=link.id;r=traced_frame(&u,&t,(cp_input){.activate=true},(cp_rect){0,0,4,100},&run,1,o);CHECK(!r.clicked_key&&!u.focus&&!named(&u,CP_ACCESS_LINK,run.text,NULL));
    run.text="abcdef gh";o=(cp_rich_options){.wrap=true,.line_height=24};r=traced_frame(&u,&t,(cp_input){0},(cp_rect){0,0,56,100},&run,1,o);CHECK(named(&u,CP_ACCESS_LINK,run.text,&link)&&link.rect.h==48);in=(cp_input){.mouse_x=40,.mouse_y=36,.pressed=true,.released=true};r=traced_frame(&u,&t,in,(cp_rect){0,0,56,100},&run,1,o);CHECK(!r.clicked_key&&u.active==0&&u.cursor!=CP_CURSOR_POINTER);
    in=(cp_input){.mouse_x=12,.mouse_y=12,.pressed=true,.released=true};r=traced_frame(&u,&t,in,(cp_rect){0,0,56,6},&run,1,o);CHECK(!r.clicked_key);CHECK(named(&u,CP_ACCESS_LINK,run.text,&link)&&link.rect.h==6);cp_ui_dispose(&u);
}
static void rtl_fallback(void){
    cp_ui u;trace t;tracing(&u,&t);u.theme.selection=0xff12abcd;cp_rich_run run={.text="\xd7\x90\xd7\x91\xd7\x92\xd7\x93"};cp_rich_options o={.selectable=true,.size=16,.line_height=24};cp_rect r={0,0,100,24};cp_input in={.mouse_x=96,.mouse_y=12,.pressed=true,.released=true};traced_frame(&u,&t,in,r,&run,1,o);CHECK(u.caret_id==0||u.focus==500);in.mouse_x=80;in.shift=true;traced_frame(&u,&t,in,r,&run,1,o);char selection[32];CHECK(cp_rich_selection(&u,500,selection,sizeof selection)==5&&!strcmp(selection,"\xd7\x90\xd7\x91"));CHECK(pixels[12*400+90]==u.theme.selection);CHECK(pixels[12*400+74]==u.theme.background);cp_ui_dispose(&u);
}


typedef struct {uint32_t last_color;size_t paints;} visual_trace;
static float visual_text(void *user,cp_canvas *c,cp_rect r,const char *s,float size,uint32_t color,bool draw){visual_trace *t=user;(void)size;if(draw){t->last_color=color;t->paints++;cp_fill_rect(c,(cp_rect){r.x+2,r.y+6,4,12},color);}return (float)strlen(s)*8;}
static void visual_frame(cp_ui *u,visual_trace *t,cp_input input,float dt,cp_rich_run run,bool disabled){t->paints=0;cp_ui_begin(u,&canvas,&input,(float)u->frame/60,dt);cp_ui_set_enabled(u,!disabled);cp_rich_text(u,800,(cp_rect){30,40,120,40},&run,1,(cp_rich_options){.size=16,.line_height=24});cp_ui_end(u);}
static size_t pixels_of(uint32_t color){size_t n=0;for(size_t i=0;i<400*300;i++)if(pixels[i]==color)n++;return n;}
static void motion_and_opacity(void){
    cp_ui u;visual_trace t={0};cp_ui_init(&u,visual_text,&t);u.theme.background=0xff000000;u.theme.accent=0xffff0000;u.theme.accent_hover=0xff0000ff;u.theme.ring=0xff00ff00;u.theme.motion=.2f;cp_rich_run link={.text="A",.kind=CP_RICH_LINK,.key=10};cp_input hover={.mouse_x=34,.mouse_y=52};
    /* Unlike fade, an interactive run born under the pointer starts at target. */
    visual_frame(&u,&t,hover,0,link,false);CHECK(t.last_color==u.theme.accent_hover);CHECK(pixels[61*400+34]==u.theme.accent_hover);CHECK(t.paints==1);CHECK(pixels_of(u.theme.ring)==0);
    cp_input outside={.mouse_x=300,.mouse_y=200};visual_frame(&u,&t,outside,0,link,false);CHECK(t.last_color==u.theme.accent_hover&&u.repaint);visual_frame(&u,&t,outside,.1f,link,false);CHECK(t.last_color!=u.theme.accent&&t.last_color!=u.theme.accent_hover&&u.repaint);visual_frame(&u,&t,outside,1,link,false);CHECK(t.last_color==u.theme.accent);CHECK(pixels[61*400+34]==u.theme.background);
    /* A keyboard focus ring starts from zero and later fades out again. */
    cp_input keyboard=outside;keyboard.tab=true;visual_frame(&u,&t,keyboard,0,link,false);CHECK(pixels_of(u.theme.ring)==0);CHECK(u.focus!=0);visual_frame(&u,&t,outside,1,link,false);CHECK(pixels_of(u.theme.ring)>0);u.focus=0;visual_frame(&u,&t,outside,0,link,false);CHECK(pixels_of(u.theme.ring)>0);visual_frame(&u,&t,outside,1,link,false);CHECK(pixels_of(u.theme.ring)==0);
    /* Tags shade with the same animated hover, but never gain a link underline. */
    cp_ui_dispose(&u);cp_ui_init(&u,visual_text,&t);u.theme.background=0xff000000;u.theme.motion=0;cp_rich_run tag={.text="A",.kind=CP_RICH_TAG,.key=20};visual_frame(&u,&t,hover,0,tag,false);CHECK(pixels[61*400+38]!=u.theme.text);cp_ui_dispose(&u);
    /* One group blend: black glyph over white background remains black; the
     * exposed background is gray. Per-primitive dimming would make it gray. */
    for(int dpi=1;dpi<=2;dpi++){
        cp_canvas_init(&canvas,pixels,400,300,400,(float)dpi);cp_ui_init(&u,visual_text,&t);u.theme.background=0xff000000;u.theme.text=0xff000000;u.theme.disabled_opacity=.5f;u.theme.motion=0;cp_rich_run run={.text="A",.background=0xffffffff};
        visual_frame(&u,&t,(cp_input){0},0,run,true);CHECK(pixels[(45*dpi)*400+31*dpi]==0xff808080);CHECK(pixels[(50*dpi)*400+34*dpi]==0xff000000);CHECK(t.paints==1&&!u.failed);CHECK(u.canvas==&canvas);size_t alloc=cp_ui_state_stats(&u).allocations;
        visual_frame(&u,&t,(cp_input){0},0,run,true);CHECK(cp_ui_state_stats(&u).allocations==alloc);
        cp_ui_begin(&u,&canvas,NULL,1,0);cp_ui_set_enabled(&u,false);cp_irect old=cp_clip_push(&canvas,(cp_rect){35,40,50,40});cp_rich_text(&u,800,(cp_rect){30,40,120,40},&run,1,(cp_rich_options){.size=16,.line_height=24});cp_clip_pop(&canvas,old);cp_ui_end(&u);CHECK(pixels[(45*dpi)*400+31*dpi]==0xff000000);CHECK(pixels[(45*dpi)*400+37*dpi]==0xff808080);CHECK(!u.failed);cp_ui_dispose(&u);
    }
    cp_canvas_init(&canvas,pixels,400,300,400,1);
}

#ifdef _WIN32
typedef struct {unsigned frames;size_t ink;bool valid;} native_rich;
static void native_rich_frame(cp_ui *u,void *user){native_rich *s=user;s->frames++;cp_rich_run runs[]={{.text="Weight650 ",.font_weight=650},{.text="Weight950 ",.font_weight=950},{.text="mono",.mono=true,.background=0xff203040}};cp_rich_result r=cp_rich_text(u,701,(cp_rect){10,10,360,60},runs,3,(cp_rich_options){.truncate=true});s->valid=!u->failed&&r.lines==1&&r.width>0&&u->font.weight==400&&!strcmp(u->font.family,"Segoe UI");for(int y=10;y<60&&y<u->canvas->height;y++)for(int x=10;x<370&&x<u->canvas->width;x++)if(u->canvas->pixels[y*u->canvas->stride+x]!=u->theme.background)s->ink++;}
static void native_options(void){native_rich s={0};cp_window_desc desc={"Rich font options native validation",400,100,false,native_rich_frame,&s};cp_window_options o=cp_window_default_options();o.hidden=true;cp_window *w=cp_window_open_ex(&desc,&o);CHECK(w!=NULL);CHECK(s.frames>=1&&s.valid&&s.ink>30);if(w)cp_window_destroy(w);}
#endif

int main(void){cp_canvas_init(&canvas,pixels,400,300,400,1);wrapping();interaction();multi_click();touch_selection();run_options();ellipsis_options();clipped_links();rtl_fallback();motion_and_opacity();
#ifdef _WIN32
 native_options();
#endif
 printf("rich text checks=%d failures=%d\n",checks,failures);return failures?1:0;}
