#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#include "c_port.h"
#include "c_port_edit.h"
#include <stdio.h>
#include <string.h>
#if defined(__SANITIZE_ADDRESS__)
#include <sanitizer/asan_interface.h>
#endif
static int checks,failures;
#define CHECK(x) do{checks++;if(!(x)){failures++;fprintf(stderr,"FAIL %d: %s\n",__LINE__,#x);}}while(0)
typedef struct {cp_ui *ui;size_t total,last;unsigned frames;char paths[8][2048];bool nested;} state;
static HDROP make(const WCHAR *const *paths,size_t count){size_t units=1;for(size_t i=0;i<count;i++)units+=wcslen(paths[i])+1;HGLOBAL h=GlobalAlloc(GHND,sizeof(DROPFILES)+units*sizeof(WCHAR));if(!h)return NULL;DROPFILES *d=GlobalLock(h);if(!d){GlobalFree(h);return NULL;}d->pFiles=sizeof *d;d->fWide=TRUE;WCHAR *at=(WCHAR *)((char *)d+sizeof *d);for(size_t i=0;i<count;i++){size_t n=wcslen(paths[i])+1;memcpy(at,paths[i],n*sizeof *at);at+=n;}*at=0;GlobalUnlock(h);return (HDROP)h;}
static void send(HWND hwnd,const WCHAR *const *paths,size_t count){HDROP h=make(paths,count);CHECK(h!=NULL);if(!h)return;
#if defined(__SANITIZE_ADDRESS__)
 /* MSVC ASAN GlobalFlags retains fake movable-handle metadata after freeing.
  * Check the actual underlying allocation instead of querying the freed handle. */
 void *storage=GlobalLock((HGLOBAL)h);CHECK(storage!=NULL);GlobalUnlock((HGLOBAL)h);
#endif
 SendMessageW(hwnd,WM_DROPFILES,(WPARAM)h,0);
#if defined(__SANITIZE_ADDRESS__)
 CHECK(__asan_address_is_poisoned(storage));
#else
 CHECK(GlobalFlags((HGLOBAL)h)==GMEM_INVALID_HANDLE);
#endif
}
static void paint(HWND hwnd){SendMessageW(hwnd,WM_TIMER,1,0);SendMessageW(hwnd,WM_PAINT,0,0);}
static void frame(cp_ui *u,void *user){state *s=user;s->ui=u;s->frames++;s->last=u->input.dropped_count;for(size_t i=0;i<u->input.dropped_count;i++){CHECK(u->input.dropped&&u->input.dropped[i]);CHECK(cp_utf8_valid(u->input.dropped[i],strlen(u->input.dropped[i])));if(s->total<8)strcpy_s(s->paths[s->total],sizeof s->paths[0],u->input.dropped[i]);s->total++;}if(s->nested){s->nested=false;const char *borrowed=u->input.dropped_count?u->input.dropped[0]:NULL;char old[2048]="";if(borrowed)strcpy_s(old,sizeof old,borrowed);const WCHAR *paths[]={L"C:\\nested.txt"};send(u->native_window,paths,1);if(borrowed)CHECK(!strcmp(old,borrowed));}}
int main(void){state a={0},b={0};cp_window_options options=cp_window_default_options();options.hidden=true;cp_window_desc desc={"C own-window dropped-file validation",160,80,false,frame,&a};cp_window *wa=cp_window_open_ex(&desc,&options);CHECK(wa&&a.ui);if(!wa)return 1;desc.user=&b;cp_window *wb=cp_window_open_ex(&desc,&options);CHECK(wb&&b.ui);if(!wb){cp_window_destroy(wa);return 1;}HWND ha=a.ui->native_window,hb=b.ui->native_window;DWORD pid=0;GetWindowThreadProcessId(ha,&pid);CHECK(pid==GetCurrentProcessId());CHECK(GetWindowLongPtrW(ha,GWL_EXSTYLE)&WS_EX_ACCEPTFILES);
 const WCHAR *first[]={L"C:\\alpha.txt",L"C:\\نمونه\\فایل.txt"};send(ha,first,2);WCHAR longpath[800];wcscpy_s(longpath,800,L"C:\\");for(size_t i=3;i<703;i++)longpath[i]=L'a';longpath[703]=0;const WCHAR *second[]={longpath};send(ha,second,1);CHECK(a.total==0&&b.total==0);paint(ha);CHECK(a.total==3&&a.last==3);CHECK(!strcmp(a.paths[0],"C:\\alpha.txt"));CHECK(!strcmp(a.paths[1],"C:\\نمونه\\فایل.txt"));CHECK(strlen(a.paths[2])==703);CHECK(b.total==0);paint(ha);CHECK(a.total==3&&a.last==0);
 const WCHAR *other[]={L"D:\\other.txt"};send(hb,other,1);paint(hb);CHECK(b.total==1&&!strcmp(b.paths[0],"D:\\other.txt"));CHECK(a.total==3);
 a.nested=true;send(ha,first,1);paint(ha);paint(ha);CHECK(a.total==5);CHECK(!strcmp(a.paths[3],"C:\\alpha.txt")&&!strcmp(a.paths[4],"C:\\nested.txt"));paint(ha);CHECK(a.total==5&&a.last==0);
 cp_window_destroy(wb);cp_window_destroy(wa);printf("Own-window dropped files: %d checks, %d failures; UTF8, long paths, batches, nested delivery; no filesystem writes\n",checks,failures);return failures?1:0;}
