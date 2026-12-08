/* Windows C adapters. Native text/clipboard/dialogs/WIC; no Rust linkage. */
#define COBJMACROS
#define UNICODE
#define _UNICODE
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shobjidl.h>
#include <wincodec.h>
#include <stdint.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
#include "c_port_platform.h"
static wchar_t *to_wide(const char *s){
    if(!s)return NULL;int n=MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s,-1,NULL,0);if(!n)return NULL;
    wchar_t *p=malloc((size_t)n*2);if(!p)return NULL;
    if(!MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,s,-1,p,n)){free(p);return NULL;}return p;
}
static char *to_utf8(const wchar_t *s,int count){
    int n=WideCharToMultiByte(CP_UTF8,0,s,count,NULL,0,NULL,NULL);if(n<=0)return NULL;
    char *p=malloc((size_t)n+1);if(!p)return NULL;
    if(!WideCharToMultiByte(CP_UTF8,0,s,count,p,n,NULL,NULL)){free(p);return NULL;}p[n]=0;return p;
}
void cp_string_free(char *p){free(p);}
static bool clipboard_open(HWND owner){for(int i=0;i<5;i++){if(OpenClipboard(owner))return true;if(i<4)Sleep(5);}return false;}
char *cp_clipboard_get(void){
    if(!clipboard_open(NULL))return NULL;char *result=NULL;HANDLE h=GetClipboardData(CF_UNICODETEXT);
    if(h){size_t cap=GlobalSize(h)/2;const wchar_t *p=GlobalLock(h);
        if(p){size_t n=0;while(n<cap&&p[n])n++;if(n<=INT_MAX)result=n?to_utf8(p,(int)n):calloc(1,1);GlobalUnlock(h);}}
    CloseClipboard();return result;
}
bool cp_clipboard_set(const char *utf8){
    wchar_t *text=to_wide(utf8);if(!text)return false;size_t bytes=(wcslen(text)+1)*2;
    HGLOBAL memory=GlobalAlloc(GMEM_MOVEABLE,bytes);if(!memory){free(text);return false;}
    void *p=GlobalLock(memory);if(!p){GlobalFree(memory);free(text);return false;}
    memcpy(p,text,bytes);GlobalUnlock(memory);free(text);
    HWND owner=GetActiveWindow(),temporary=NULL;
    if(!owner){temporary=CreateWindowExW(0,L"STATIC",L"",0,0,0,0,0,HWND_MESSAGE,NULL,GetModuleHandleW(NULL),NULL);owner=temporary;}
    bool ok=false;if(owner&&clipboard_open(owner)){if(EmptyClipboard()&&SetClipboardData(CF_UNICODETEXT,memory))ok=true;CloseClipboard();}
    if(temporary)DestroyWindow(temporary);
    if(!ok)GlobalFree(memory);return ok;
}
void cp_bitmap_free(cp_bitmap *b){if(b){free(b->rgba);memset(b,0,sizeof *b);}}
bool cp_bitmap_load(const char *path,cp_bitmap *out){
    if(!path||!out)return false;*out=(cp_bitmap){0};wchar_t *name=to_wide(path);if(!name)return false;
    HRESULT init=CoInitializeEx(NULL,COINIT_APARTMENTTHREADED);bool uninit=SUCCEEDED(init);
    if(FAILED(init)&&init!=RPC_E_CHANGED_MODE){free(name);return false;}
    IWICImagingFactory *factory=NULL;IWICBitmapDecoder *decoder=NULL;IWICBitmapFrameDecode *frame=NULL;IWICFormatConverter *convert=NULL;
    HRESULT hr=CoCreateInstance(&CLSID_WICImagingFactory,NULL,CLSCTX_INPROC_SERVER,&IID_IWICImagingFactory,(void **)&factory);
    if(SUCCEEDED(hr))hr=IWICImagingFactory_CreateDecoderFromFilename(factory,name,NULL,GENERIC_READ,WICDecodeMetadataCacheOnLoad,&decoder);
    if(SUCCEEDED(hr))hr=IWICBitmapDecoder_GetFrame(decoder,0,&frame);
    if(SUCCEEDED(hr))hr=IWICImagingFactory_CreateFormatConverter(factory,&convert);
    if(SUCCEEDED(hr))hr=IWICFormatConverter_Initialize(convert,(IWICBitmapSource *)frame,&GUID_WICPixelFormat32bppRGBA,WICBitmapDitherTypeNone,NULL,0,WICBitmapPaletteTypeCustom);
    UINT w=0,h=0;if(SUCCEEDED(hr))hr=IWICFormatConverter_GetSize(convert,&w,&h);
    if(SUCCEEDED(hr)&&(w==0||h==0||w>INT_MAX/4||h>INT_MAX||(uint64_t)w*h*4>UINT_MAX))hr=E_INVALIDARG;
    uint8_t *rgba=NULL;size_t bytes=(size_t)w*h*4;
    if(SUCCEEDED(hr)){rgba=malloc(bytes);if(!rgba)hr=E_OUTOFMEMORY;}
    if(SUCCEEDED(hr))hr=IWICFormatConverter_CopyPixels(convert,NULL,w*4,(UINT)bytes,rgba);
    if(convert)IWICFormatConverter_Release(convert);if(frame)IWICBitmapFrameDecode_Release(frame);
    if(decoder)IWICBitmapDecoder_Release(decoder);if(factory)IWICImagingFactory_Release(factory);
    if(uninit)CoUninitialize();free(name);
    if(FAILED(hr)){free(rgba);return false;}*out=(cp_bitmap){rgba,(int)w,(int)h,(int)w*4};return true;
}
void cp_paths_free(cp_paths *p){if(p){for(size_t i=0;i<p->count;i++)free(p->paths[i]);free(p->paths);*p=(cp_paths){0};}}
static bool path_add(cp_paths *p,IShellItem *item){
    PWSTR name=NULL;if(FAILED(IShellItem_GetDisplayName(item,SIGDN_FILESYSPATH,&name)))return false;
    char *s=to_utf8(name,-1);CoTaskMemFree(name);if(!s)return false;
    if(p->count==SIZE_MAX/sizeof(char *)){free(s);return false;}
    char **next=realloc(p->paths,(p->count+1)*sizeof *next);if(!next){free(s);return false;}
    p->paths=next;p->paths[p->count++]=s;return true;
}
cp_dialog_result cp_file_dialog(const cp_dialog_desc *d,cp_paths *out){
    if(!d||!out||d->kind<CP_OPEN_FILE||d->kind>CP_SAVE_FILE||d->filter_count>UINT_MAX||(!d->filters&&d->filter_count))return CP_DIALOG_ERROR;
    *out=(cp_paths){0};HRESULT init=CoInitializeEx(NULL,COINIT_APARTMENTTHREADED);bool uninit=SUCCEEDED(init);if(FAILED(init)&&init!=RPC_E_CHANGED_MODE)return CP_DIALOG_ERROR;
    IFileDialog *dialog=NULL;bool save=d->kind==CP_SAVE_FILE;
    HRESULT hr=CoCreateInstance(save?&CLSID_FileSaveDialog:&CLSID_FileOpenDialog,NULL,CLSCTX_INPROC_SERVER,&IID_IFileDialog,(void **)&dialog);
    DWORD options=FOS_FORCEFILESYSTEM|FOS_NOCHANGEDIR|(save?FOS_OVERWRITEPROMPT:FOS_PATHMUSTEXIST);
    if(d->kind==CP_OPEN_FILES)options|=FOS_ALLOWMULTISELECT;if(d->kind==CP_OPEN_FOLDER)options|=FOS_PICKFOLDERS;
    if(!save&&d->kind!=CP_OPEN_FOLDER)options|=FOS_FILEMUSTEXIST;
    if(SUCCEEDED(hr))hr=IFileDialog_SetOptions(dialog,options);
    wchar_t *title=to_wide(d->title),*filename=to_wide(d->filename),*directory=to_wide(d->directory);
    if(SUCCEEDED(hr)&&title)hr=IFileDialog_SetTitle(dialog,title);
    if(SUCCEEDED(hr)&&filename)hr=IFileDialog_SetFileName(dialog,filename);
    if(SUCCEEDED(hr)&&directory){IShellItem *item=NULL;HRESULT folder=SHCreateItemFromParsingName(directory,NULL,&IID_IShellItem,(void **)&item);if(SUCCEEDED(folder)){hr=IFileDialog_SetFolder(dialog,item);IShellItem_Release(item);}else hr=folder;}
    COMDLG_FILTERSPEC *filters=NULL;
    if(SUCCEEDED(hr)&&d->filter_count){
        filters=calloc(d->filter_count,sizeof *filters);if(!filters)hr=E_OUTOFMEMORY;
        if(filters)for(size_t i=0;i<d->filter_count;i++){filters[i].pszName=to_wide(d->filters[i].name);filters[i].pszSpec=to_wide(d->filters[i].pattern);if(!filters[i].pszName||!filters[i].pszSpec)hr=E_INVALIDARG;}
        if(SUCCEEDED(hr))hr=IFileDialog_SetFileTypes(dialog,(UINT)d->filter_count,filters);
    }
    if(SUCCEEDED(hr))hr=IFileDialog_Show(dialog,GetActiveWindow());
    cp_dialog_result result=hr==HRESULT_FROM_WIN32(ERROR_CANCELLED)?CP_DIALOG_CANCEL:CP_DIALOG_ERROR;
    if(SUCCEEDED(hr)){
        bool ok=true;
        if(d->kind==CP_OPEN_FILES){
            IFileOpenDialog *open=NULL;IShellItemArray *items=NULL;
            hr=IFileDialog_QueryInterface(dialog,&IID_IFileOpenDialog,(void **)&open);
            if(SUCCEEDED(hr))hr=IFileOpenDialog_GetResults(open,&items);
            DWORD count=0;if(SUCCEEDED(hr))hr=IShellItemArray_GetCount(items,&count);
            if(SUCCEEDED(hr))for(DWORD i=0;i<count;i++){IShellItem *item=NULL;if(FAILED(IShellItemArray_GetItemAt(items,i,&item))){ok=false;break;}ok=path_add(out,item);IShellItem_Release(item);if(!ok)break;}
            if(items)IShellItemArray_Release(items);if(open)IFileOpenDialog_Release(open);
        }else{IShellItem *item=NULL;hr=IFileDialog_GetResult(dialog,&item);if(SUCCEEDED(hr)){ok=path_add(out,item);IShellItem_Release(item);}}
        if(SUCCEEDED(hr)&&ok&&out->count)result=CP_DIALOG_OK;
    }
    if(filters){for(size_t i=0;i<d->filter_count;i++){free((void *)filters[i].pszName);free((void *)filters[i].pszSpec);}free(filters);}
    free(title);free(filename);free(directory);if(dialog)IFileDialog_Release(dialog);if(uninit)CoUninitialize();
    if(result!=CP_DIALOG_OK)cp_paths_free(out);return result;
}
bool cp_system_dark(void){
    DWORD value=1,size=sizeof value;
    return RegGetValueW(HKEY_CURRENT_USER,L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",L"AppsUseLightTheme",RRF_RT_REG_DWORD,NULL,&value,&size)==ERROR_SUCCESS&&value==0;
}
float cp_system_text_scale(void){DWORD value=100,size=sizeof value;
    if(RegGetValueW(HKEY_CURRENT_USER,L"Software\\Microsoft\\Accessibility",L"TextScaleFactor",RRF_RT_REG_DWORD,NULL,&value,&size)!=ERROR_SUCCESS||value<100||value>225)return 1;
    return (float)value/100;
}
#include "font_memory_win32.h"
struct cp_font_resource {HANDLE handle;void *data;size_t bytes;LONG refs;struct cp_font_resource *next;};
static SRWLOCK font_lock=SRWLOCK_INIT;static cp_font_resource *memory_fonts;static volatile LONG64 font_generation;
uint64_t cp_font_memory_generation(void){return (uint64_t)InterlockedCompareExchange64(&font_generation,0,0);}
void cp_font_memory_retain(cp_font_resource *r){if(r)InterlockedIncrement(&r->refs);}
void cp_font_memory_release(cp_font_resource *r){if(r&&InterlockedDecrement(&r->refs)==0){free(r->data);free(r);}}
const void *cp_font_memory_data(const cp_font_resource *r,size_t *bytes){if(bytes)*bytes=r?r->bytes:0;return r?r->data:NULL;}
bool cp_font_memory_snapshot(cp_font_resource ***items,size_t *count,uint64_t *generation){
    if(!items||!count||!generation)return false;*items=NULL;*count=0;AcquireSRWLockShared(&font_lock);size_t n=0;for(cp_font_resource *r=memory_fonts;r;r=r->next)n++;
    cp_font_resource **p=n?malloc(n*sizeof *p):NULL;if(n&&!p){ReleaseSRWLockShared(&font_lock);return false;}size_t i=0;for(cp_font_resource *r=memory_fonts;r;r=r->next){cp_font_memory_retain(r);p[i++]=r;}*items=p;*count=n;*generation=cp_font_memory_generation();ReleaseSRWLockShared(&font_lock);return true;
}
cp_font_resource *cp_font_resource_create(const void *data,size_t bytes){
    if(!data||!bytes||bytes>MAXDWORD)return NULL;cp_font_resource *r=calloc(1,sizeof *r);if(!r)return NULL;r->data=malloc(bytes);if(!r->data){free(r);return NULL;}memcpy(r->data,data,bytes);r->bytes=bytes;r->refs=1;DWORD count=0;r->handle=AddFontMemResourceEx(r->data,(DWORD)bytes,NULL,&count);
    if(!r->handle||!count){if(r->handle)RemoveFontMemResourceEx(r->handle);cp_font_memory_release(r);return NULL;}
    AcquireSRWLockExclusive(&font_lock);r->next=memory_fonts;memory_fonts=r;InterlockedIncrement64(&font_generation);ReleaseSRWLockExclusive(&font_lock);return r;
}
void cp_font_resource_destroy(cp_font_resource *r){if(r){AcquireSRWLockExclusive(&font_lock);cp_font_resource **p=&memory_fonts;while(*p&&*p!=r)p=&(*p)->next;if(*p)*p=r->next;InterlockedIncrement64(&font_generation);ReleaseSRWLockExclusive(&font_lock);if(r->handle)RemoveFontMemResourceEx(r->handle);r->handle=NULL;cp_font_memory_release(r);}}
