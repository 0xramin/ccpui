/* Private DirectWrite in-memory fonts through C COM loaders. */
#include "font_collection_win32.h"
#include "font_memory_win32.h"
#include <stdlib.h>
#include <string.h>
typedef struct {dw_file_loader iface;LONG refs;cp_font_resource **fonts;size_t count;} file_loader;
typedef struct {dw_stream iface;LONG refs;cp_font_resource *font;} stream;
typedef struct {dw_collection_loader iface;LONG refs;file_loader *files;} collection_loader;
typedef struct {dw_files iface;LONG refs;dw_factory *factory;file_loader *files;size_t index;} enumerator;
struct cp_dw_fonts {dw_factory *factory;file_loader *files;collection_loader *loader;dw_collection *collection;bool file_registered,collection_registered;};
static const GUID file_id={0x727cad4e,0xd6af,0x4c9e,{0x8a,0x08,0xd6,0x95,0xb1,0x1c,0xaa,0x49}};
static const GUID stream_id={0x6d4865fe,0x0ab8,0x4d91,{0x8f,0x62,0x5d,0xd6,0xbe,0x34,0xa3,0xe0}};
static const GUID collection_id={0xcca920e4,0x52f0,0x492b,{0xbf,0xa8,0x29,0xc7,0x2e,0xe0,0xa4,0x68}};
static const GUID enumeration_id={0x72755049,0x5ff7,0x435d,{0x83,0x48,0x4b,0xe9,0x7c,0xfa,0x6c,0x7c}};
static HRESULT query(void *self,REFIID id,void **out,const GUID *own,LONG *refs){if(!out)return E_POINTER;*out=NULL;if(IsEqualGUID(id,&IID_IUnknown)||IsEqualGUID(id,own)){*out=self;InterlockedIncrement(refs);return S_OK;}return E_NOINTERFACE;}
static HRESULT STDMETHODCALLTYPE stream_query(void *self,REFIID id,void **out){return query(self,id,out,&stream_id,&((stream *)self)->refs);}
static ULONG STDMETHODCALLTYPE stream_add(void *self){return (ULONG)InterlockedIncrement(&((stream *)self)->refs);}
static ULONG STDMETHODCALLTYPE stream_release(void *self){stream *s=self;LONG count=InterlockedDecrement(&s->refs);if(!count){cp_font_memory_release(s->font);free(s);}return (ULONG)count;}
static HRESULT STDMETHODCALLTYPE fragment(void *self,const void **out,UINT64 offset,UINT64 size,void **context){if(!out||!context)return E_POINTER;*out=NULL;*context=NULL;stream *s=self;size_t bytes=0;const unsigned char *data=cp_font_memory_data(s->font,&bytes);if(offset>bytes||size>bytes-offset)return E_FAIL;*out=data+(size_t)offset;return S_OK;}
static void STDMETHODCALLTYPE fragment_release(void *self,void *context){(void)self;(void)context;}
static HRESULT STDMETHODCALLTYPE file_size(void *self,UINT64 *size){if(!size)return E_POINTER;size_t bytes=0;cp_font_memory_data(((stream *)self)->font,&bytes);*size=(UINT64)bytes;return S_OK;}
static HRESULT STDMETHODCALLTYPE file_time(void *self,UINT64 *time){(void)self;if(!time)return E_POINTER;*time=0;return S_OK;}
static const dw_stream_vtable stream_vtable={stream_query,stream_add,stream_release,fragment,fragment_release,file_size,file_time};
static HRESULT STDMETHODCALLTYPE loader_query(void *self,REFIID id,void **out){return query(self,id,out,&file_id,&((file_loader *)self)->refs);}
static ULONG STDMETHODCALLTYPE loader_add(void *self){return (ULONG)InterlockedIncrement(&((file_loader *)self)->refs);}
static ULONG STDMETHODCALLTYPE loader_release(void *self){file_loader *f=self;LONG count=InterlockedDecrement(&f->refs);if(!count){for(size_t i=0;i<f->count;i++)cp_font_memory_release(f->fonts[i]);free(f->fonts);free(f);}return (ULONG)count;}
static HRESULT STDMETHODCALLTYPE create_stream(void *self,const void *key,UINT32 bytes,void **out){if(!out)return E_POINTER;*out=NULL;file_loader *f=self;if(!key||bytes!=sizeof(UINT32))return E_INVALIDARG;UINT32 index;memcpy(&index,key,sizeof index);if(index>=f->count)return E_INVALIDARG;stream *s=calloc(1,sizeof *s);if(!s)return E_OUTOFMEMORY;s->iface.v=&stream_vtable;s->refs=1;s->font=f->fonts[index];cp_font_memory_retain(s->font);*out=s;return S_OK;}
static const dw_file_loader_vtable file_vtable={loader_query,loader_add,loader_release,create_stream};
static HRESULT STDMETHODCALLTYPE enumerator_query(void *self,REFIID id,void **out){return query(self,id,out,&enumeration_id,&((enumerator *)self)->refs);}
static ULONG STDMETHODCALLTYPE enumerator_add(void *self){return (ULONG)InterlockedIncrement(&((enumerator *)self)->refs);}
static ULONG STDMETHODCALLTYPE enumerator_release(void *self){enumerator *e=self;LONG count=InterlockedDecrement(&e->refs);if(!count){dw_release(e->factory);dw_release(e->files);free(e);}return (ULONG)count;}
static HRESULT STDMETHODCALLTYPE move_next(void *self,BOOL *has){if(!has)return E_POINTER;enumerator *e=self;if(e->index==SIZE_MAX)e->index=0;else if(e->index<e->files->count)e->index++;*has=e->index<e->files->count;return S_OK;}
static HRESULT STDMETHODCALLTYPE current_file(void *self,void **out){if(!out)return E_POINTER;*out=NULL;enumerator *e=self;if(e->index>=e->files->count||e->index>MAXDWORD)return E_FAIL;UINT32 key=(UINT32)e->index;return e->factory->v->CreateCustomFontFileReference(e->factory,&key,sizeof key,&e->files->iface,out);}
static const dw_files_vtable enumeration_vtable={enumerator_query,enumerator_add,enumerator_release,move_next,current_file};
static HRESULT STDMETHODCALLTYPE collection_query(void *self,REFIID id,void **out){return query(self,id,out,&collection_id,&((collection_loader *)self)->refs);}
static ULONG STDMETHODCALLTYPE collection_add(void *self){return (ULONG)InterlockedIncrement(&((collection_loader *)self)->refs);}
static ULONG STDMETHODCALLTYPE collection_release(void *self){collection_loader *l=self;LONG count=InterlockedDecrement(&l->refs);if(!count){dw_release(l->files);free(l);}return (ULONG)count;}
static HRESULT STDMETHODCALLTYPE create_enumerator(void *self,dw_factory *factory,const void *key,UINT32 size,void **out){(void)key;(void)size;if(!out)return E_POINTER;*out=NULL;collection_loader *l=self;enumerator *e=calloc(1,sizeof *e);if(!e)return E_OUTOFMEMORY;e->iface.v=&enumeration_vtable;e->refs=1;e->factory=factory;e->files=l->files;e->index=SIZE_MAX;factory->v->AddRef(factory);loader_add(e->files);*out=e;return S_OK;}
static const dw_collection_loader_vtable collection_vtable={collection_query,collection_add,collection_release,create_enumerator};
void cp_dw_fonts_destroy(cp_dw_fonts *fonts){if(fonts){dw_release(fonts->collection);if(fonts->collection_registered)fonts->factory->v->UnregisterFontCollectionLoader(fonts->factory,&fonts->loader->iface);if(fonts->file_registered)fonts->factory->v->UnregisterFontFileLoader(fonts->factory,&fonts->files->iface);dw_release(fonts->loader);dw_release(fonts->files);free(fonts);}}
bool cp_dw_fonts_create(dw_factory *factory,cp_dw_fonts **out,uint64_t *generation){if(!out||!generation)return false;*out=NULL;cp_font_resource **items=NULL;size_t count=0;if(!cp_font_memory_snapshot(&items,&count,generation))return false;if(!count){free(items);return true;}
    cp_dw_fonts *fonts=calloc(1,sizeof *fonts);file_loader *files=calloc(1,sizeof *files);collection_loader *loader=calloc(1,sizeof *loader);if(!fonts||!files||!loader){free(fonts);free(files);free(loader);for(size_t i=0;i<count;i++)cp_font_memory_release(items[i]);free(items);return false;}
    files->iface.v=&file_vtable;files->refs=1;files->fonts=items;files->count=count;loader->iface.v=&collection_vtable;loader->refs=1;loader->files=files;loader_add(files);fonts->files=files;fonts->loader=loader;fonts->factory=factory;
    HRESULT hr=factory->v->RegisterFontFileLoader(factory,&files->iface);fonts->file_registered=SUCCEEDED(hr);if(SUCCEEDED(hr)){hr=factory->v->RegisterFontCollectionLoader(factory,&loader->iface);fonts->collection_registered=SUCCEEDED(hr);}UINT32 key=0;if(SUCCEEDED(hr))hr=factory->v->CreateCustomFontCollection(factory,&loader->iface,&key,sizeof key,(void **)&fonts->collection);if(FAILED(hr)){cp_dw_fonts_destroy(fonts);return false;}*out=fonts;return true;
}
void *cp_dw_fonts_family(cp_dw_fonts *fonts,const WCHAR *family){if(!fonts||!fonts->collection)return NULL;BOOL exists=FALSE;UINT32 index=0;HRESULT hr=fonts->collection->v->FindFamilyName(fonts->collection,family,&index,&exists);return SUCCEEDED(hr)&&exists?fonts->collection:NULL;}
