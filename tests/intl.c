#include "c_port_intl.h"
#include "c_port_edit.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif
static int checks,failures;
#define CHECK(x) do{checks++;if(!(x)){if(failures<15)fprintf(stderr,"FAIL line=%d: %s\n",__LINE__,#x);failures++;}}while(0)
static void breaks(void){cp_ui u;cp_ui_init(&u,NULL,NULL);CHECK(!u.word_break);CHECK(cp_ui_word_break(&u,true));
    const char *texts[]={"ภาษาไทยภาษาไทย","ພາສາລາວພາສາລາວ","ភាសាខ្មែរភាសាខ្មែរភាសា","မြန်မာဘာသာမြန်မာဘာသာ","hello world"};
    for(size_t j=0;j<sizeof texts/sizeof *texts;j++){const char *s=texts[j];size_t n=strlen(s),count=0;for(size_t at=0;at<n;){size_t next=cp_line_break_next_for(&u,s,n,at);CHECK(next>at&&next<=n&&cp_utf8_valid(s,next));if(j==0&&at==0)CHECK(next==12);at=next;count++;}CHECK(count>=2);}
    cp_word_break_stats before=cp_ui_word_break_stats(&u);CHECK(before.entries==4&&before.misses==4&&before.bytes<2*1024*1024);for(int i=0;i<500;i++)CHECK(cp_line_break_next_for(&u,texts[0],strlen(texts[0]),0)==12);cp_word_break_stats after=cp_ui_word_break_stats(&u);CHECK(after.misses==before.misses&&after.bytes==before.bytes&&after.hits>=before.hits+500);
    for(int i=0;i<150;i++){char text[256];snprintf(text,sizeof text,"%s%d",texts[0],i);cp_line_break_next_for(&u,text,strlen(text),0);}after=cp_ui_word_break_stats(&u);CHECK(after.entries==128&&after.bytes<=2*1024*1024);
    CHECK(cp_ui_word_break(&u,false));CHECK(cp_line_break_next_for(&u,texts[0],strlen(texts[0]),0)==cp_line_break_next(texts[0],strlen(texts[0]),0));cp_ui_dispose(&u);
}
static void fonts(const char *path){
#ifdef _WIN32
    FILE *f=fopen(path,"rb");CHECK(f!=NULL);if(!f)return;fseek(f,0,SEEK_END);long n=ftell(f);rewind(f);void *data=n>0?malloc((size_t)n):NULL;CHECK(data!=NULL);if(!data){fclose(f);return;}CHECK(fread(data,1,(size_t)n,f)==(size_t)n);fclose(f);
    for(int i=0;i<5;i++){cp_font_resource *font=cp_font_resource_create(data,(size_t)n);CHECK(font!=NULL);HFONT h=CreateFontW(-20,0,0,0,FW_NORMAL,FALSE,FALSE,FALSE,DEFAULT_CHARSET,0,0,ANTIALIASED_QUALITY,0,L"Noto Sans Arabic");HDC dc=CreateCompatibleDC(NULL);HGDIOBJ old=SelectObject(dc,h);wchar_t face[128];CHECK(GetTextFaceW(dc,128,face)>0&&wcsstr(face,L"Noto Sans Arabic")!=NULL);SelectObject(dc,old);DeleteDC(dc);DeleteObject(h);cp_font_resource_destroy(font);}free(data);
#else
    (void)path;
#endif
}
int main(int argc,char **argv){if(argc!=2)return 2;breaks();fonts(argv[1]);printf("dictionary/private-font checks=%d failures=%d\n",checks,failures);return failures?1:0;}
