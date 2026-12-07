#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <math.h>
#include <string.h>
#include "c_port.h"
#include "c_port_scene.h"
#include "c_port_draw.h"
typedef struct {int count,frames;bool light,animate,smoke;float value,displayed;char name[256];} state;
static bool capture(cp_canvas *c){
    cp_scene_direct(c);
    FILE *f=NULL;if(fopen_s(&f,"c-port-smoke.bmp","wb")||!f)return false;
    BITMAPFILEHEADER file={0};BITMAPINFOHEADER info={0};
    info.biSize=sizeof info;info.biWidth=c->width;info.biHeight=-c->height;info.biPlanes=1;info.biBitCount=32;info.biCompression=BI_RGB;
    file.bfType=0x4d42;file.bfOffBits=sizeof file+sizeof info;file.bfSize=file.bfOffBits+(DWORD)c->width*c->height*4;
    bool ok=fwrite(&file,sizeof file,1,f)==1&&fwrite(&info,sizeof info,1,f)==1;
    for(int y=0;y<c->height&&ok;y++)ok=fwrite(c->pixels+(size_t)y*c->stride,4,c->width,f)==(size_t)c->width;
    if(fclose(f))ok=false;return ok;
}
static void frame(cp_ui *u,void *user){
    state *s=user;
    u->theme=s->light?cp_light_theme():cp_dark_theme();
    cp_clear(u->canvas,u->theme.background);
    float width=u->canvas->width/u->canvas->scale;
    float height=u->canvas->height/u->canvas->scale;
    float pane=width>680?360:width-48;if(pane<120)pane=120;
    cp_rect r={24,24,pane,42};
    cp_label(u,r,"Experimental C port",u->theme.text);r.y+=46;
    cp_label(u,r,"Native Win32 / CPU rendering / no Rust",u->theme.muted);r.y+=46;
    char label[80];snprintf(label,sizeof label,"Click counter: %d",s->count);
    if(cp_button(u,1,r,label))s->count++;r.y+=52;
    cp_checkbox(u,2,r,"Light theme",&s->light);r.y+=45;
    cp_checkbox(u,3,r,"Animate shapes",&s->animate);r.y+=45;
    cp_slider(u,4,r,&s->value,0,1);r.y+=48;
    cp_progress(u,(cp_rect){r.x,r.y,r.w,10},s->value);r.y+=24;
    cp_label(u,r,"UTF-8 input / Persian shaping",u->theme.muted);r.y+=42;
    cp_text_input(u,5,r,s->name,sizeof s->name);r.y+=52;
    cp_label(u,r,"سلام، این متن فارسی است",u->theme.text);
    cp_rect artwork={width>680?420.0f:24.0f,width>680?44.0f:r.y+65,width>680?width-450:width-48,170};
    cp_irect old=cp_clip_push(u->canvas,artwork);
    cp_rounded(u->canvas,artwork,16,u->theme.surface);
    float t=s->animate?u->time:0;
    for(int i=0;i<6;i++){
        float x=artwork.x+24+(float)i*24,y=artwork.y+35+(float)i*12;
        if(s->animate)x+=12*sinf(t*2+(float)i);
        float rr[4]={5,20,5,20};cp_round_rect(u->canvas,(cp_rect){x,y,86,60},rr,0x8069b8ff);
    }
    cp_clip_pop(u->canvas,old);
    const char *names[]={"Folder","Search","Gear","Bell","Calendar","Check"};
    if(width>680)for(int i=0;i<6;i++)cp_icon_draw(u->canvas,cp_icon_find(names[i]),(cp_rect){artwork.x+12+(float)i*48,artwork.y+artwork.h+24,32,32},u->theme.accent);
    if(height>650)cp_label(u,(cp_rect){24,height-48,width-48,28},"Prototype: full CPUI feature parity is not implemented.",u->theme.muted);
    if(s->smoke&&++s->frames==1)PostQuitMessage(capture(u->canvas)?0:5);
}
int WINAPI wWinMain(HINSTANCE instance,HINSTANCE previous,PWSTR command,int show){
    (void)instance;(void)previous;(void)show;
    state s={0};s.value=0.4f;s.animate=true;s.smoke=wcsstr(command,L"--smoke")!=NULL;
    strcpy_s(s.name,sizeof s.name,"سلام دنیا / Hello");
    cp_window_desc desc={"Experimental C port",900,700,true,frame,&s};
    return cp_run(&desc);
}
