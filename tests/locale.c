#include "c_port.h"
#include "c_port_edit.h"
#include "c_port_widgets.h"
#include "c_port_access.h"
#include <stdio.h>
#include <string.h>
static int checks,failures,draws;static uint32_t pixels[400*300];static cp_canvas canvas;
#define CHECK(x) do{checks++;if(!(x)){if(failures<15)fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);failures++;}}while(0)
static float text(void *user,cp_canvas *c,cp_rect r,const char *s,float size,uint32_t color,bool draw){
    (void)c;(void)r;(void)size;(void)color;cp_ui *u=user;if(draw)draws++;
    float width=u->font.weight>=700||u->font.italic||!strcmp(u->font.family,"Wide")?16:8;return (float)strlen(s)*width;
}
static void begin(cp_ui *u,cp_input input){cp_ui_begin(u,&canvas,&input,0,1.0f/60);}
static void languages(void){
    const char *tags[]={"en-US","ZH_hAnt_hk.UTF-8","zh-Hant-Hans","ja@other","ko-KR","zh_MO","zh-Hans-TW"};
    const char *expected[]={"Cancel","取消","取消","キャンセル","취소","取消","取消"};
    for(size_t i=0;i<sizeof tags/sizeof tags[0];i++){cp_locale l;CHECK(cp_locale_for_language(tags[i],&l));CHECK(!strcmp(l.cancel,expected[i]));}
    cp_locale en=cp_locale_en(),l=en;CHECK(!cp_locale_for_language("fr-FR",&l)&&l.ok==en.ok);CHECK(!cp_locale_for_language(NULL,&l));CHECK(!cp_locale_for_language("",&l));
    CHECK(cp_locale_for_language("zh-HK",&l)&&!strcmp(l.select_all,"全選"));CHECK(cp_locale_for_language("zh-Hant-Hans",&l)&&!strcmp(l.select_all,"全选"));
    char heading[128];CHECK(cp_locale_month_heading(&en,2026,12,heading,sizeof heading)==13&&!strcmp(heading,"December 2026"));
    l=cp_locale_ja();CHECK(cp_locale_month_heading(&l,2026,12,heading,sizeof heading)==12&&!strcmp(heading,"2026年12月"));
    CHECK(cp_locale_month_heading(&l,2026,12,heading,2)==12&&!heading[0]);CHECK(!cp_locale_month_heading(&l,2026,13,heading,sizeof heading));
    cp_language_list list=cp_preferred_languages();const char *tag=list.tags;for(size_t i=0;i<list.count;i++){CHECK(tag&&*tag&&cp_utf8_valid(tag,strlen(tag)));tag+=strlen(tag)+1;}
#ifdef _WIN32
    CHECK(list.count>0);
#endif
    cp_languages_dispose(&list);CHECK(!list.tags&&!list.count);cp_languages_dispose(&list);CHECK(cp_locale_system().ok!=NULL);
}
static void controls(void){
    cp_ui u;cp_ui_init(&u,text,&u);cp_locale l=cp_locale_zh_cn();CHECK(cp_set_locale(&u,&l));cp_locale invalid=l;invalid.cancel="\xc0\xaf";CHECK(!cp_set_locale(&u,&invalid)&&!strcmp(u.locale.cancel,"取消"));
    cp_date month={2024,2,1},date=month;cp_input input={0};input.mouse_x=130;input.mouse_y=215;input.pressed=input.released=true;
    begin(&u,input);CHECK(cp_calendar(&u,1,(cp_rect){0,0,280,280},&month,&date));cp_ui_end(&u);CHECK(date.day==29);
    bool previous=false,next=false;for(size_t i=0;i<cp_access_count(&u);i++){cp_access_node n;cp_access_get(&u,i,&n);if(n.role==CP_ACCESS_BUTTON){previous|=!strcmp(n.name,l.previous_month);next|=!strcmp(n.name,l.next_month);}}CHECK(previous&&next);
    l=cp_locale_en();CHECK(cp_set_locale(&u,&l));date=month;input.mouse_x=170;begin(&u,input);CHECK(cp_calendar(&u,1,(cp_rect){0,0,280,280},&month,&date));cp_ui_end(&u);CHECK(date.day==29);
    char value[64]="aa aa aa aa aa aa";begin(&u,(cp_input){0});draws=0;cp_textarea(&u,20,(cp_rect){0,0,110,280},value,sizeof value);cp_ui_end(&u);int normal=draws;CHECK(normal>1);
    u.font.weight=700;begin(&u,(cp_input){0});draws=0;cp_textarea(&u,20,(cp_rect){0,0,110,280},value,sizeof value);cp_ui_end(&u);CHECK(draws>normal);
    u.font.weight=400;begin(&u,(cp_input){0});draws=0;cp_textarea(&u,20,(cp_rect){0,0,110,280},value,sizeof value);cp_ui_end(&u);CHECK(draws==normal);
    strcpy(u.font.family,"Wide");begin(&u,(cp_input){0});draws=0;cp_textarea(&u,20,(cp_rect){0,0,110,280},value,sizeof value);cp_ui_end(&u);CHECK(draws>normal);cp_ui_dispose(&u);
}
int main(void){cp_canvas_init(&canvas,pixels,400,300,400,1);languages();controls();printf("locale/font-cache checks=%d failures=%d\n",checks,failures);return failures?1:0;}
