#include "c_port_edit.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static size_t encode(unsigned cp,char *p){
    if(cp<0x80){p[0]=(char)cp;return 1;}if(cp<0x800){p[0]=(char)(0xc0|(cp>>6));p[1]=(char)(0x80|(cp&63));return 2;}
    if(cp<0x10000){p[0]=(char)(0xe0|(cp>>12));p[1]=(char)(0x80|((cp>>6)&63));p[2]=(char)(0x80|(cp&63));return 3;}
    p[0]=(char)(0xf0|(cp>>18));p[1]=(char)(0x80|((cp>>12)&63));p[2]=(char)(0x80|((cp>>6)&63));p[3]=(char)(0x80|(cp&63));return 4;
}
static int run(const char *file,int mode){
    FILE *f=fopen(file,"r");if(!f)return 1;char line[32768];int cases=0,failures=0;
    while(fgets(line,sizeof line,f)){
        char *comment=strchr(line,'#');if(comment)*comment=0;char text[8192];bool expected[8193]={0},actual[8193]={0};size_t n=0;
        for(char *token=strtok(line," \t\r\n");token;token=strtok(NULL," \t\r\n")){
            if(strcmp(token,"\xc3\xb7")==0)expected[n]=true;
            else if(strcmp(token,"\xc3\x97")!=0){if(n+4>sizeof text){fclose(f);return 1;}unsigned cp=(unsigned)strtoul(token,NULL,16);n+=encode(cp,text+n);}
        }
        if(!n)continue;cases++;size_t at=0;bool invalid=false;
        while(at<n){size_t next=mode==0?cp_grapheme_next(text,n,at):mode==1?cp_word_next(text,n,at):cp_line_break_next(text,n,at);if(next<=at||next>n){invalid=true;break;}actual[next]=true;at=next;}
        for(size_t i=1;i<=n;i++)if(expected[i]!=actual[i]){invalid=true;break;}
        if(invalid){if(failures<3)fprintf(stderr,"Unicode mode=%d case=%d failed\n",mode,cases);failures++;}
    }
    fclose(f);printf("Unicode 17 mode=%d cases=%d failures=%d\n",mode,cases,failures);return failures?1:0;
}
int main(void){
    int a=run(CP_FIXTURE_DIR "/GraphemeBreakTest.txt",0),b=run(CP_FIXTURE_DIR "/WordBreakTest.txt",1),c=run(CP_FIXTURE_DIR "/LineBreakTest.txt",2);return a||b||c;
}
