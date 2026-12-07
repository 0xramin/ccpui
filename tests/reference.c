/* Replay CPUI reference scenes: little-endian u32 count then [5*f32,u32] rectangles.
 * Output opaque AARRGGBB pixels, little-endian. Physical size 1600x1200.
 */
#include "c_port.h"
#include <stdio.h>
#include <stdlib.h>
int main(int argc,char **argv){
    if(argc!=4){fprintf(stderr,"usage: c_port_reference scene.bin output.bin frames\n");return 2;}
    int frames=atoi(argv[3]);if(frames<1||frames>10000)return 2;
    FILE *in=NULL,*out=NULL;
#ifdef _MSC_VER
    fopen_s(&in,argv[1],"rb");fopen_s(&out,argv[2],"wb");
#else
    in=fopen(argv[1],"rb");out=fopen(argv[2],"wb");
#endif
    uint32_t *pixels=malloc((size_t)1600*1200*4);cp_canvas canvas;
    if(!in||!out||!pixels||!cp_canvas_init(&canvas,pixels,1600,1200,1600,1))return 3;
    for(int f=0;f<frames;f++){
        uint32_t n=0;if(fread(&n,4,1,in)!=1||n>1000000)return 4;cp_clear(&canvas,0xff000000);
        for(uint32_t j=0;j<n;j++){
            float r[5];uint32_t color;if(fread(r,4,5,in)!=5||fread(&color,4,1,in)!=1)return 4;
            cp_rounded(&canvas,(cp_rect){r[0],r[1],r[2],r[3]},r[4],color);
        }
        if(fwrite(pixels,4,(size_t)1600*1200,out)!=(size_t)1600*1200)return 5;
    }
    int result=fclose(out);fclose(in);free(pixels);return result?5:0;
}
