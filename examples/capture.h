#ifndef C_PORT_CAPTURE_H
#define C_PORT_CAPTURE_H
#include <windows.h>
#include <stdio.h>
#include "c_port.h"
#include "c_port_scene.h"
static bool cp_capture_frame(cp_canvas *c,const char *path){
    cp_scene_direct(c);
    FILE *f=NULL;if(fopen_s(&f,path,"wb")||!f)return false;BITMAPFILEHEADER file={0};BITMAPINFOHEADER info={0};
    info.biSize=sizeof info;info.biWidth=c->width;info.biHeight=-c->height;info.biPlanes=1;info.biBitCount=32;info.biCompression=BI_RGB;
    file.bfType=0x4d42;file.bfOffBits=sizeof file+sizeof info;file.bfSize=file.bfOffBits+(DWORD)c->width*c->height*4;
    bool ok=fwrite(&file,sizeof file,1,f)==1&&fwrite(&info,sizeof info,1,f)==1;
    for(int y=0;y<c->height&&ok;y++)ok=fwrite(c->pixels+(size_t)y*c->stride,4,c->width,f)==(size_t)c->width;
    if(fclose(f))ok=false;return ok;
}
#endif
