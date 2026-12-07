#include "c_port_core.h"
#include "c_port_draw.h"
#include "c_port_layout.h"
#include <stdio.h>
#include <math.h>
#include <string.h>
#include <limits.h>
static unsigned long long checks;static int failures;
#define CHECK(x) do{checks++;if(!(x)){if(failures<15)fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);failures++;}}while(0)
static bool near(float a,float b){return fabsf(a-b)<0.0001f;}
static void dates(void){
    CHECK(cp_date_days((cp_date){1970,1,1})==0);CHECK(cp_date_weekday((cp_date){2000,1,1})==5);
    cp_date d;CHECK(!cp_date_make(1900,2,29,&d));CHECK(cp_date_make(2000,2,29,&d));CHECK(!cp_date_make(0,1,1,&d));
    for(int64_t days=-719162;days<=2932896;days++){
        d=cp_date_from_days(days);CHECK(cp_date_days(d)==days);CHECK(d.day>=1&&d.day<=cp_date_month_days(d.year,d.month));
    }
    d=cp_date_add_days((cp_date){9999,12,31},INT64_MAX);CHECK(d.year==9999&&d.month==12&&d.day==31);
    d=cp_date_add_days((cp_date){1,1,1},INT64_MIN);CHECK(d.year==1&&d.month==1&&d.day==1);
    d=cp_date_add_months((cp_date){2024,1,31},1);CHECK(d.year==2024&&d.month==2&&d.day==29);
    CHECK(cp_date_parse("2026-12-04",&d));char text[11];cp_date_format(d,text);CHECK(strcmp(text,"2026-12-04")==0);
    CHECK(!cp_date_parse("2026-02-29",&d));CHECK(!cp_date_parse("2026-12-04junk",&d));
}
static void motion(void){
    for(int kind=CP_LINEAR;kind<=CP_CUBIC_BEZIER;kind++){
        cp_easing e={(cp_easing_kind)kind,0.25f,0.1f,0.25f,1};CHECK(near(cp_easing_at(e,0),0));CHECK(near(cp_easing_at(e,1),1));
        float last=-1;for(int i=0;i<=100;i++){float value=cp_easing_at(e,i/100.0f);CHECK(value>=last);last=value;}
    }
    cp_transition t;cp_transition_start(&t,0,0.5f,cp_motion_make(1));CHECK(near(cp_transition_step(&t,0.25f),0.375f));CHECK(near(cp_transition_step(&t,0.25f),0.5f)&&!t.active);
    cp_inertia p={0};for(int i=0;i<10;i++)cp_inertia_drag(&p,1,16,i*0.016);cp_inertia_release(&p,0.144);
    CHECK(p.fling_id==1&&fabsf(p.speed-1000)<1);float total=0,last=INFINITY,delta=0;uint64_t id=0;int n=0;
    while(cp_inertia_step(&p,1/60.0f,&id,&delta)){CHECK(id==1&&delta>0&&delta<=last);last=delta;total+=delta;n++;CHECK(n<200);if(n>=200)break;}
    CHECK(total>440&&total<510&&n>80&&n<100);
    memset(&p,0,sizeof p);for(int i=0;i<10;i++)cp_inertia_drag(&p,1,16,i*0.016);cp_inertia_release(&p,0.204);CHECK(p.fling_id==0);
    cp_color c=cp_color_mix(cp_color_hex(0),cp_color_hex(0xffffff),0.5f);CHECK(cp_color_argb(c)==0xff808080);
    CHECK(cp_color_argb(cp_color_alpha(cp_color_hex(0xff0000),0.5f))==0x80ff0000);
    CHECK(cp_id_u64(UINT64_C(0x9e3779b97f4a7c15),123)==cp_id_bytes(UINT64_C(0x9e3779b97f4a7c15),(uint8_t[]){123,0,0,0,0,0,0,0},8));
}
static void graphics(void){
    uint32_t pixels[64*64];cp_canvas c;cp_canvas_init(&c,pixels,64,64,64,1);cp_clear(&c,0);
    cp_stroke strokes[]={{CP_STROKE_LINE,4,32,60,32,0},{CP_STROKE_LINE,32,4,32,60,0}};
    CHECK(cp_stroke_draw(&c,strokes,2,4,0x80ffffff));CHECK(pixels[32*64+32]==0xff808080);CHECK(pixels[32*64+10]==0xff808080);
    cp_point triangle[]={{8,8},{56,8},{32,56}};cp_clear(&c,0);CHECK(cp_polygon(&c,triangle,3,0xffffffff));CHECK(pixels[20*64+32]==0xffffffff);CHECK(pixels[55*64+8]==0xff000000);
    cp_clear(&c,0xffffffff);cp_round_corners(&c,(cp_rect){0,0,64,64},20,0xff000000);CHECK(pixels[0]==0xff000000&&pixels[32*64+32]==0xffffffff);
    cp_clear(&c,0xffffffff);cp_shadow(&c,(cp_rect){16,16,32,32},6,4,0xff000000);CHECK(pixels[32*64+32]==0xff000000&&pixels[0]==0xffffffff);
    for(int i=0;i<64*64;i++)pixels[i]=0xff000000|(uint32_t)i;
    uint32_t saved=pixels[10*64+10];CHECK(cp_move_rect(&c,(cp_rect){0,0,64,64},4,3));CHECK(pixels[13*64+14]==saved);
    CHECK(cp_move_rect(&c,(cp_rect){0,0,64,64},INT_MAX,INT_MIN));
    CHECK(cp_icon_count()==297);char svg[4096];const cp_icon *icon=cp_icon_find("Check");CHECK(icon!=NULL);
    CHECK(cp_icon_svg(icon,svg,sizeof svg)>0&&strstr(svg,"<svg")&&strstr(svg,"<line"));
    char tiny[2]={'X','Y'};CHECK(cp_icon_svg(icon,tiny,2)>2&&tiny[0]=='X'&&tiny[1]=='Y');CHECK(cp_icon_at(cp_icon_count())==NULL);
}
static void layout(void){
    cp_boxes b;CHECK(cp_boxes_init(&b,2));CHECK(cp_boxes_begin(&b,(cp_rect){0,0,300,200}));
    cp_box_style row=cp_style(CP_ROW);row.width=cp_fixed(300);row.height=cp_fixed(100);row.padding=(cp_edges){10,10,10,10};row.gap=8;
    uint32_t parent=cp_box_open(&b,row);cp_box_style a=cp_style(CP_COLUMN);a.width=cp_fixed(40);a.height=cp_fixed(20);uint32_t ia=cp_box_leaf(&b,a,0,0);
    a.width=cp_grow(1);a.height=cp_fixed(30);uint32_t ib=cp_box_leaf(&b,a,0,0);
    a.width=cp_grow(2);a.height=cp_fixed(40);uint32_t ic=cp_box_leaf(&b,a,0,0);
    CHECK(cp_box_close(&b));CHECK(cp_boxes_layout(&b));CHECK(parent==1);CHECK(near(b.nodes[ia].rect.x,10)&&near(b.nodes[ia].rect.y,40));
    CHECK(near(b.nodes[ib].rect.w,224.0f/3)&&near(b.nodes[ic].rect.w,448.0f/3));CHECK(near(b.nodes[ic].rect.x+b.nodes[ic].rect.w,290));
    CHECK(cp_boxes_begin(&b,(cp_rect){0,0,200,200}));row=cp_style(CP_ROW);row.width=cp_fixed(200);row.height=cp_fixed(50);cp_box_open(&b,row);
    a=cp_style(CP_COLUMN);a.width=cp_grow(1);a.max_width=30;uint32_t i1=cp_box_leaf(&b,a,0,10);a.max_width=1000;uint32_t i2=cp_box_leaf(&b,a,0,10);cp_box_close(&b);CHECK(cp_boxes_layout(&b));CHECK(near(b.nodes[i1].rect.w,30)&&near(b.nodes[i2].rect.w,170));
    CHECK(cp_boxes_begin(&b,(cp_rect){0,0,200,200}));row=cp_style(CP_ROW);row.width=cp_fixed(200);row.wrap=true;row.columns=3;row.gap=10;cp_box_open(&b,row);
    a=cp_style(CP_COLUMN);uint32_t ids[4];for(int i=0;i<4;i++)ids[i]=cp_box_leaf(&b,a,10,20);cp_box_close(&b);CHECK(cp_boxes_layout(&b));
    CHECK(near(b.nodes[ids[0]].rect.w,60));CHECK(near(b.nodes[ids[3]].rect.y,30));CHECK(near(b.nodes[1].rect.h,50));
    cp_boxes_dispose(&b);
}
static void layers(void){
    uint32_t pixels[16*12],copy[16*12];cp_canvas c;CHECK(cp_canvas_init(&c,pixels,12,12,16,1));
    for(size_t i=0;i<16*12;i++)pixels[i]=0x12345678;
    cp_clear(&c,0xff223344);cp_capture capture={0};CHECK(cp_capture_into(&c,(cp_rect){1,2,8,7},&capture));CHECK(cp_capture_covers(&capture,(cp_rect){1,2,8,7},1));
    uint32_t *buffer=capture.pixels;size_t capacity=capture.capacity;
    CHECK(cp_capture_into(&c,(cp_rect){2,3,4,4},&capture)&&capture.pixels==buffer&&capture.capacity==capacity);
    cp_clear(&c,0xff000000);cp_capture_restore(&c,&capture,0x80ffffff);CHECK(pixels[3*16+2]==0xff9099a1);CHECK(pixels[0]==0xff000000);
    memcpy(copy,pixels,sizeof pixels);c.scale=2;cp_capture_restore(&c,&capture,0);CHECK(!memcmp(copy,pixels,sizeof pixels));CHECK(!cp_capture_blend(&c,&capture,1,1,1));c.scale=1;
    cp_irect clip=cp_clip_push(&c,(cp_rect){3,4,1,1});cp_capture_restore(&c,&capture,0);cp_clip_pop(&c,clip);CHECK(pixels[4*16+3]==0xff223344&&pixels[3*16+2]==0xff9099a1);
    CHECK(cp_capture_blend(&c,&capture,1,0.5f,0.8f));CHECK(!cp_capture_blend(&c,&capture,NAN,1,1));
    CHECK(cp_capture_into(&c,(cp_rect){100,100,10,10},&capture));CHECK(!cp_capture_blend(&c,&capture,0,1,1));
    cp_capture_dispose(&capture);CHECK(!capture.pixels&&!capture.capacity);
    cp_checker(&c,(cp_rect){0,0,12,12},2,0xffff0000,0xff00ff00);CHECK(pixels[0]==0xffff0000&&pixels[2]==0xff00ff00&&pixels[2*16]==0xff00ff00);
    for(int y=0;y<12;y++)for(int x=12;x<16;x++)CHECK(pixels[y*16+x]==0x12345678);
}
int main(void){dates();motion();graphics();layout();layers();printf("extended checks=%llu failures=%d\n",checks,failures);return failures?1:0;}
