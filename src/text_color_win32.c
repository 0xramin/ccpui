/* CPU DirectWrite/GDI color-font text; C COM ABI only. */
#define COBJMACROS
#include "dwrite_abi.h"
#include <wincodec.h>
#include "text_color_win32.h"
#include "c_port_effects.h"
#include "c_port_edit.h"
#include "c_port_core.h"
#include "c_port_scene.h"
#include "grapheme.h"
#include "font_collection_win32.h"
#include "font_memory_win32.h"
#include "text_visual.h"
#include <math.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>
enum {DW_RUNS=128,DW_FMTS=16,DW_UNITS=524288,DW_PIXELS=4*1024*1024};
typedef struct {char family[128];int weight,px;bool italic;dw_format *format;float cap_height;uint64_t used;} dw_fmt_cache;
typedef struct {char *text;WCHAR *wide;size_t bytes,length;int px;cp_font_desc font;uint64_t hash;dw_layout *layout;dw_metrics metrics;dw_overhang overhang;float baseline,cap_height;uint64_t used;uint8_t *alpha;uint32_t *pixels,color;int x,y,width,height;bool rasterized,colored;} color_run;
struct cp_dw_text {SRWLOCK lock;HMODULE module;dw_factory *factory;dw_gdi *gdi;void *params;dw_bitmap *bitmap;int width,height,dib_stride;void *dib_bits;const void *mono_face;dw_fmt_cache fmts[DW_FMTS];color_run runs[DW_RUNS];uint64_t clock,fmt_clock;volatile LONG64 hits;uint64_t misses;size_t units,pixels;cp_dw_fonts *fonts;uint64_t font_generation;};
static const GUID factory2_id={0x0439fc60,0xca44,0x4994,{0x8d,0xee,0x3a,0x9a,0xf7,0xb7,0x32,0xec}};
static const GUID renderer_id={0xef8a8135,0x5cc6,0x45fe,{0x88,0x25,0xc5,0xa0,0x72,0x4e,0xb8,0x19}};
static const GUID snapping_id={0xeaf3a2da,0xecf4,0x4d24,{0xb6,0x44,0xb3,0x4f,0x68,0x42,0x02,0x4b}};
static float clamp(float x,float a,float b){return fminf(b,fmaxf(a,x));}
static unsigned div255(unsigned n){return (n+128+((n+128)>>8))>>8;}
static size_t run_bytes(const color_run *r){if(!r->width||!r->height)return 0;if(r->colored&&r->pixels)return (size_t)r->width*(size_t)r->height*4;if(!r->colored&&r->alpha)return (size_t)r->width*(size_t)r->height;return 0;}
static void discard(cp_dw_text *w,color_run *r){if(r->text)w->units-=r->bytes+r->length;w->pixels-=run_bytes(r);free(r->text);free(r->wide);free(r->alpha);free(r->pixels);dw_release(r->layout);memset(r,0,sizeof *r);}
void cp_dw_text_clear(cp_dw_text *w){if(w){for(size_t i=0;i<DW_RUNS;i++)discard(w,w->runs+i);for(size_t i=0;i<DW_FMTS;i++){dw_release(w->fmts[i].format);memset(w->fmts+i,0,sizeof w->fmts[i]);}dw_release(w->bitmap);w->bitmap=NULL;w->width=w->height=w->dib_stride=0;w->dib_bits=NULL;w->mono_face=NULL;}}
void cp_dw_text_destroy(cp_dw_text *w){if(w){cp_dw_text_clear(w);cp_dw_fonts_destroy(w->fonts);dw_release(w->bitmap);dw_release(w->params);dw_release(w->gdi);dw_release(w->factory);if(w->module)FreeLibrary(w->module);free(w);}}
cp_dw_text *cp_dw_text_create(void){cp_dw_text *w=calloc(1,sizeof *w);if(!w)return NULL;InitializeSRWLock(&w->lock);w->module=LoadLibraryExW(L"dwrite.dll",NULL,LOAD_LIBRARY_SEARCH_SYSTEM32);if(!w->module){cp_dw_text_destroy(w);return NULL;}
    typedef HRESULT (WINAPI *create_factory)(UINT32,REFIID,void **);create_factory create=NULL;FARPROC p=GetProcAddress(w->module,"DWriteCreateFactory");memcpy(&create,&p,sizeof p);
    HRESULT hr=create?create(0,&factory2_id,(void **)&w->factory):E_NOINTERFACE;if(SUCCEEDED(hr))hr=w->factory->v->GetGdiInterop(w->factory,&w->gdi);
    if(SUCCEEDED(hr))hr=w->factory->v->CreateCustomRenderingParams(w->factory,1.8f,0.5f,0.5f,1,5,&w->params);
    if(FAILED(hr)){cp_dw_text_destroy(w);return NULL;}return w;
}
static bool rtl(const char *text,size_t bytes){uint_least32_t local[256],*code=bytes<=256?local:malloc(bytes*sizeof *code);if(!code)return false;size_t at=0,count=0;while(at<bytes){uint_least32_t c;size_t n=grapheme_decode_utf8(text+at,bytes-at,&c);if(!n)break;code[count++]=c;at+=n;if(c=='\n'||c=='\r')break;}enum grapheme_bidirectional_direction dir;grapheme_bidirectional_preprocess_paragraph(code,count,GRAPHEME_BIDIRECTIONAL_DIRECTION_NEUTRAL,NULL,0,&dir);if(code!=local)free(code);return dir==GRAPHEME_BIDIRECTIONAL_DIRECTION_RTL;}
static uint64_t fnv1a_bytes(uint64_t h,const void *data,size_t n){const unsigned char *p=(const unsigned char *)data;for(size_t i=0;i<n;i++){h^=p[i];h*=UINT64_C(1099511628211);}return h;}
static float probe_cap_height(dw_layout *layout);
static UINT32 resolve_dw_weight(cp_dw_text *w,void *custom_coll,const WCHAR *family,UINT32 style,UINT32 weight){
    if(weight!=500||!w||!w->factory)return weight;
    dw_collection *sys_coll=NULL;
    dw_collection *coll=(dw_collection *)custom_coll;
    if(!coll){
        if(FAILED(w->factory->v->GetSystemFontCollection(w->factory,(void **)&sys_coll,FALSE))||!sys_coll)return weight;
        coll=sys_coll;
    }
    UINT32 idx=0;BOOL exists=FALSE;
    if(SUCCEEDED(coll->v->FindFamilyName(coll,family,&idx,&exists))&&exists){
        dw_font_family *fam=NULL;
        if(SUCCEEDED(coll->v->GetFontFamily(coll,idx,&fam))&&fam){
            dw_font *f=NULL;
            if(SUCCEEDED(fam->v->GetFirstMatchingFont(fam,500,5,style,&f))&&f){
                if(f->v->GetWeight(f)>500)weight=400;
                dw_release(f);
            }
            dw_release(fam);
        }
    }
    dw_release(sys_coll);
    return weight;
}
static uint64_t compute_run_hash(const cp_font_desc *font,int px,const char *text,size_t bytes){
    uint64_t hash=UINT64_C(14695981039346656037);unsigned char ital=font->italic?1:0;
    hash=fnv1a_bytes(hash,&px,sizeof px);hash=fnv1a_bytes(hash,&font->weight,sizeof font->weight);hash=fnv1a_bytes(hash,&ital,1);
    hash=fnv1a_bytes(hash,font->family,strlen(font->family));hash=fnv1a_bytes(hash,text,bytes);
    return hash;
}
static color_run *find_run_readonly(const cp_dw_text *w,const cp_font_desc *font,int px,const char *text,size_t bytes,uint64_t hash){
    for(size_t i=0;i<DW_RUNS;i++){
        const color_run *r=w->runs+i;
        if(r->text&&r->hash==hash&&r->bytes==bytes&&r->px==px&&r->font.weight==font->weight&&r->font.italic==font->italic&&!strcmp(r->font.family,font->family)&&!memcmp(r->text,text,bytes))return (color_run *)r;
    }
    return NULL;
}
static color_run *shape(cp_dw_text *w,const cp_font_desc *font,cp_canvas *c,const char *text,float size){
    if(!w||!font||!c||!text||!*text||!isfinite(size))return NULL;size_t bytes=strlen(text);if(bytes>INT_MAX)return NULL;int px=(int)roundf(clamp(size*c->scale,1,512));
    if(w->font_generation!=cp_font_memory_generation()){cp_dw_text_clear(w);cp_dw_fonts_destroy(w->fonts);w->fonts=NULL;uint64_t generation=0;if(!cp_dw_fonts_create(w->factory,&w->fonts,&generation))return NULL;w->font_generation=generation;}
    uint64_t hash=compute_run_hash(font,px,text,bytes);
    color_run *hit=find_run_readonly(w,font,px,text,bytes,hash);
    if(hit){hit->used=++w->clock;InterlockedIncrement64(&w->hits);return hit;}
    w->misses++;
    bool ascii=true;for(size_t i=0;i<bytes;i++)if((unsigned char)text[i]>=0x80){ascii=false;break;}
    int length=ascii?(int)bytes:MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,text,(int)bytes,NULL,0);if(length<=0||bytes+(size_t)length>DW_UNITS)return NULL;size_t units=bytes+(size_t)length;size_t slot=0;
    for(;;){bool empty=false;for(size_t i=0;i<DW_RUNS;i++){if(!w->runs[i].text){slot=i;empty=true;break;}if(w->runs[i].used<w->runs[slot].used)slot=i;}if(empty&&w->units+units<=DW_UNITS)break;if(empty){slot=0;for(size_t i=1;i<DW_RUNS;i++)if(w->runs[i].text&&(!w->runs[slot].text||w->runs[i].used<w->runs[slot].used))slot=i;}discard(w,w->runs+slot);}
    dw_format *format=NULL;float cached_cap=-1.0f;size_t fslot=0;bool fhit=false;
    for(size_t i=0;i<DW_FMTS;i++){dw_fmt_cache *fe=w->fmts+i;if(fe->format&&fe->px==px&&fe->weight==font->weight&&fe->italic==font->italic&&!strcmp(fe->family,font->family)){fe->used=++w->fmt_clock;format=fe->format;cached_cap=fe->cap_height;fhit=true;break;}if(!fe->format)fslot=i;else if(w->fmts[fslot].format&&fe->used<w->fmts[fslot].used)fslot=i;}
    WCHAR family[128];if(!MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,font->family,-1,family,128))return NULL;
    WCHAR *wide=malloc(((size_t)length+1)*sizeof *wide);char *copy=malloc(bytes+1);if(!wide||!copy){free(wide);free(copy);return NULL;}
    if(ascii)for(size_t i=0;i<bytes;i++)wide[i]=(WCHAR)(unsigned char)text[i];else MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,text,(int)bytes,wide,length);
    wide[length]=0;memcpy(copy,text,bytes+1);
    HRESULT hr=S_OK;
    if(!format){void *custom_coll=cp_dw_fonts_family(w->fonts,family);UINT32 dw_weight=resolve_dw_weight(w,custom_coll,family,font->italic?2:0,(UINT32)font->weight);hr=w->factory->v->CreateTextFormat(w->factory,family,custom_coll,dw_weight,font->italic?2:0,5,(float)px,L"",&format);
        if(SUCCEEDED(hr)&&format){dw_layout *cap_l=NULL;if(SUCCEEDED(w->factory->v->CreateTextLayout(w->factory,L"H",1,format,1024,1024,&cap_l))&&cap_l){cached_cap=probe_cap_height(cap_l);dw_release(cap_l);}else cached_cap=0.0f;
            dw_fmt_cache *fe=w->fmts+fslot;dw_release(fe->format);memset(fe,0,sizeof *fe);memcpy(fe->family,font->family,sizeof fe->family);fe->family[sizeof fe->family-1]=0;fe->weight=font->weight;fe->px=px;fe->italic=font->italic;fe->format=format;fe->cap_height=cached_cap;fe->used=++w->fmt_clock;fhit=true;}}
    dw_layout *layout=NULL;if(SUCCEEDED(hr))hr=w->factory->v->CreateTextLayout(w->factory,wide,(UINT32)length,format,1048576,1048576,&layout);if(!fhit)dw_release(format);
    bool is_rtl=ascii?false:rtl(text,bytes);
    dw_metrics metrics={0};dw_overhang overhang={0};if(SUCCEEDED(hr))hr=layout->v->SetWordWrapping(layout,1);if(SUCCEEDED(hr))hr=layout->v->SetReadingDirection(layout,is_rtl?1:0);if(SUCCEEDED(hr))hr=layout->v->GetMetrics(layout,&metrics);
    if(SUCCEEDED(hr)){layout->v->SetMaxWidth(layout,fmaxf(1,metrics.widthIncludingTrailingWhitespace));layout->v->SetMaxHeight(layout,fmaxf(1,metrics.height));if(is_rtl)hr=layout->v->GetMetrics(layout,&metrics);if(SUCCEEDED(hr))hr=layout->v->GetOverhangMetrics(layout,&overhang);}
    if(FAILED(hr)){dw_release(layout);free(wide);free(copy);return NULL;}color_run *r=w->runs+slot;*r=(color_run){0};r->text=copy;r->wide=wide;r->bytes=bytes;r->length=(size_t)length;r->px=px;r->font=*font;r->hash=hash;r->layout=layout;r->metrics=metrics;r->overhang=overhang;r->used=++w->clock;
    dw_line_metrics lm={0};UINT32 lc=0;if(SUCCEEDED(layout->v->GetLineMetrics(layout,&lm,1,&lc))&&lc>=1)r->baseline=lm.baseline;
    r->cap_height=cached_cap>=0.0f?cached_cap:probe_cap_height(layout);
    w->units+=units;return r;
}
typedef struct {dw_renderer iface;LONG refs;cp_dw_text *context;uint8_t *alpha;uint32_t *pixels,ink;int width,height;HRESULT error;bool colored;uint32_t *glyph_pixels;UINT32 glyph_width,glyph_height,glyph_id;const void *glyph_face;} painter;
static bool promote_to_color(painter *p){
    if(p->colored)return p->pixels!=NULL;
    size_t count=(size_t)p->width*(size_t)p->height;
    uint32_t *pixels=calloc(count,sizeof *pixels);
    if(!pixels)return false;
    if(p->alpha){
        unsigned sa=p->ink>>24;
        if(sa>0){
            unsigned sr=(p->ink>>16)&255u,sg=(p->ink>>8)&255u,sb=p->ink&255u;
            for(size_t i=0;i<count;i++){
                unsigned cov=p->alpha[i];if(!cov)continue;
                unsigned a=(sa==255u)?cov:div255(sa*cov);if(!a)continue;
                pixels[i]=(a<<24)|(div255(sr*a)<<16)|(div255(sg*a)<<8)|div255(sb*a);
            }
        }
        free(p->alpha);p->alpha=NULL;
    }
    p->pixels=pixels;p->colored=true;return true;
}
static HRESULT STDMETHODCALLTYPE query(void *self,REFIID id,void **out){if(!out)return E_POINTER;*out=NULL;if(IsEqualGUID(id,&IID_IUnknown)||IsEqualGUID(id,&renderer_id)||IsEqualGUID(id,&snapping_id)){*out=self;InterlockedIncrement(&((painter *)self)->refs);return S_OK;}return E_NOINTERFACE;}
static ULONG STDMETHODCALLTYPE addref(void *self){return (ULONG)InterlockedIncrement(&((painter *)self)->refs);}
static ULONG STDMETHODCALLTYPE release(void *self){return (ULONG)InterlockedDecrement(&((painter *)self)->refs);}
static HRESULT STDMETHODCALLTYPE snapping(void *self,void *context,BOOL *disabled){(void)self;(void)context;if(!disabled)return E_POINTER;*disabled=FALSE;return S_OK;}
static HRESULT STDMETHODCALLTYPE transform(void *self,void *context,dw_matrix *matrix){(void)self;(void)context;if(!matrix)return E_POINTER;*matrix=(dw_matrix){1,0,0,1,0,0};return S_OK;}
static HRESULT STDMETHODCALLTYPE pixels_per_dip(void *self,void *context,FLOAT *pixels){(void)self;(void)context;if(!pixels)return E_POINTER;*pixels=1;return S_OK;}
static HRESULT paint_outline(painter *p,FLOAT x,FLOAT y,UINT32 mode,const dw_glyph_run *run,uint32_t color){
    if(!(color>>24))return S_OK;cp_dw_text *w=p->context;if(!w->dib_bits)return E_FAIL;
    for(int py=0;py<p->height;py++)memset((unsigned char *)w->dib_bits+(size_t)py*w->dib_stride,0,(size_t)p->width*4);
    RECT rect={0};HRESULT hr=w->bitmap->v->DrawGlyphRun(w->bitmap,x,y,mode,run,w->params,RGB(255,255,255),&rect);if(FAILED(hr))return hr;
    int left=rect.left>0?rect.left:0,top=rect.top>0?rect.top:0,right=rect.right<p->width?rect.right:p->width,bottom=rect.bottom<p->height?rect.bottom:p->height;
    if(!p->colored&&color!=p->ink){if(!promote_to_color(p))return E_OUTOFMEMORY;}
    /* IDWriteBitmapRenderTarget::GetMemoryDC guarantees a 32-bit top-down DIB.
     * GetObject may report a positive biHeight; it is not an orientation oracle. */
    if(!p->colored){
        for(int py=top;py<bottom;py++){const uint32_t *source=(const uint32_t *)((const unsigned char *)w->dib_bits+(size_t)py*w->dib_stride);
            uint8_t *dest=p->alpha+(size_t)py*p->width;
            for(int px=left;px<right;px++){uint32_t s=source[px];unsigned coverage=(((s>>16)&255)+(((s>>8)&255)<<1)+(s&255)+2)>>2;if(!coverage)continue;unsigned prev=dest[px];dest[px]=(uint8_t)(prev==0?coverage:(coverage==255?255:coverage+div255(prev*(255-coverage))));}
        }
        return S_OK;
    }
    for(int py=top;py<bottom;py++){int row=py;const uint32_t *source=(const uint32_t *)((const unsigned char *)w->dib_bits+(size_t)row*w->dib_stride);
        for(int px=left;px<right;px++){uint32_t s=source[px];unsigned coverage=(((s>>16)&255)+(((s>>8)&255)<<1)+(s&255)+2)>>2,a=div255((color>>24)*coverage);if(!a)continue;uint32_t *dest=p->pixels+(size_t)py*p->width+px,out=(a+div255((*dest>>24)*(255-a)))<<24;for(unsigned shift=0;shift<=16;shift+=8){unsigned value=div255(((color>>shift)&255)*a)+div255(((*dest>>shift)&255)*(255-a));out|=(value>255?255:value)<<shift;}*dest=out;}
    }return S_OK;
}
/* Decode only one bounded bitmap at a time; the retained run cache owns the
 * final raster. Keeping the last decoded glyph avoids repeated PNG decoding
 * for repeated emoji in one layout without growing another persistent cache. */
static HRESULT decode_glyph_image(const dw_glyph_image *image,UINT32 format,uint32_t **out,UINT32 *width,UINT32 *height){
    *out=NULL;*width=*height=0;
    if(!image->imageData||!image->imageDataSize)return S_FALSE;
    if(format==DW_IMAGE_BGRA){UINT32 w=image->pixelSize.width,h=image->pixelSize.height;if(!w||!h||(uint64_t)w*h*4>DW_PIXELS||(uint64_t)w*h*4>image->imageDataSize)return E_INVALIDARG;size_t bytes=(size_t)w*h*4;uint32_t *pixels=malloc(bytes);if(!pixels)return E_OUTOFMEMORY;memcpy(pixels,image->imageData,bytes);*out=pixels;*width=w;*height=h;return S_OK;}
    HRESULT init=CoInitializeEx(NULL,COINIT_MULTITHREADED);bool uninit=SUCCEEDED(init);if(FAILED(init)&&init!=RPC_E_CHANGED_MODE)return init;
    IWICImagingFactory *factory=NULL;IWICStream *stream=NULL;IWICBitmapDecoder *decoder=NULL;IWICBitmapFrameDecode *frame=NULL;IWICFormatConverter *convert=NULL;
    HRESULT hr=CoCreateInstance(&CLSID_WICImagingFactory,NULL,CLSCTX_INPROC_SERVER,&IID_IWICImagingFactory,(void **)&factory);
    if(SUCCEEDED(hr))hr=IWICImagingFactory_CreateStream(factory,&stream);
    if(SUCCEEDED(hr))hr=IWICStream_InitializeFromMemory(stream,(BYTE *)image->imageData,image->imageDataSize);
    if(SUCCEEDED(hr))hr=IWICImagingFactory_CreateDecoderFromStream(factory,(IStream *)stream,NULL,WICDecodeMetadataCacheOnLoad,&decoder);
    if(SUCCEEDED(hr))hr=IWICBitmapDecoder_GetFrame(decoder,0,&frame);
    UINT w=0,h=0;if(SUCCEEDED(hr))hr=IWICBitmapFrameDecode_GetSize(frame,&w,&h);
    if(SUCCEEDED(hr)&&(!w||!h||(uint64_t)w*h*4>DW_PIXELS))hr=E_INVALIDARG;
    if(SUCCEEDED(hr))hr=IWICImagingFactory_CreateFormatConverter(factory,&convert);
    if(SUCCEEDED(hr))hr=IWICFormatConverter_Initialize(convert,(IWICBitmapSource *)frame,&GUID_WICPixelFormat32bppPBGRA,WICBitmapDitherTypeNone,NULL,0,WICBitmapPaletteTypeCustom);
    uint32_t *pixels=NULL;size_t bytes=(size_t)w*h*4;if(SUCCEEDED(hr)){pixels=malloc(bytes);if(!pixels)hr=E_OUTOFMEMORY;}
    if(SUCCEEDED(hr))hr=IWICFormatConverter_CopyPixels(convert,NULL,w*4,(UINT)bytes,(BYTE *)pixels);
    if(convert)IWICFormatConverter_Release(convert);if(frame)IWICBitmapFrameDecode_Release(frame);if(decoder)IWICBitmapDecoder_Release(decoder);if(stream)IWICStream_Release(stream);if(factory)IWICImagingFactory_Release(factory);if(uninit)CoUninitialize();
    if(FAILED(hr)){free(pixels);return hr;}*out=pixels;*width=w;*height=h;return S_OK;
}
static uint32_t glyph_pixel(const painter *p,int x,int y){return x>=0&&y>=0&&(UINT32)x<p->glyph_width&&(UINT32)y<p->glyph_height?p->glyph_pixels[(size_t)y*p->glyph_width+x]:0;}
static HRESULT paint_bitmap_glyph(painter *p,dw_face4 *face,const dw_glyph_run *run,UINT32 index,float x,float y){
    UINT32 formats=0;UINT16 glyph=run->glyphIndices[index];HRESULT hr=face->v->GetGlyphImageFormats(face,glyph,0,UINT_MAX,&formats);if(FAILED(hr))return hr;UINT32 format=formats&DW_IMAGE_PNG?DW_IMAGE_PNG:formats&DW_IMAGE_BGRA?DW_IMAGE_BGRA:formats&DW_IMAGE_TIFF?DW_IMAGE_TIFF:formats&DW_IMAGE_JPEG?DW_IMAGE_JPEG:0;if(!format)return S_FALSE;
    dw_glyph_image image={0};void *context=NULL;UINT32 ppem=(UINT32)fmaxf(1,roundf(run->fontEmSize));hr=face->v->GetGlyphImageData(face,glyph,ppem,format,&image,&context);
    if(FAILED(hr))return hr;if(!image.imageData||!image.imageDataSize||!image.pixelsPerEm){if(context)face->v->ReleaseGlyphImageData(face,context);return S_FALSE;}
    if(!p->glyph_pixels||p->glyph_face!=run->fontFace||p->glyph_id!=image.uniqueDataId){uint32_t *pixels=NULL;UINT32 width=0,height=0;hr=decode_glyph_image(&image,format,&pixels,&width,&height);if(hr!=S_OK){if(context)face->v->ReleaseGlyphImageData(face,context);return hr;}free(p->glyph_pixels);p->glyph_pixels=pixels;p->glyph_width=width;p->glyph_height=height;p->glyph_face=run->fontFace;p->glyph_id=image.uniqueDataId;}
    bool rtl=(run->bidiLevel&1)!=0;POINT origin=rtl?image.horizontalRightOrigin:image.horizontalLeftOrigin;float scale=run->fontEmSize/(float)image.pixelsPerEm;
    float dx=run->glyphOffsets?run->glyphOffsets[index].advanceOffset:0,dy=run->glyphOffsets?run->glyphOffsets[index].ascenderOffset:0;
    double left=(double)x+(rtl?-dx:dx)-(double)origin.x*scale,top=(double)y-dy-(double)origin.y*scale;
    if(context)face->v->ReleaseGlyphImageData(face,context);
    if(!isfinite(scale)||scale<=0||!isfinite(left)||!isfinite(top))return E_INVALIDARG;
    double far_x=left+(double)p->glyph_width*scale,far_y=top+(double)p->glyph_height*scale;
    int x0=(int)fmax(0,fmin(p->width,floor(left))),y0=(int)fmax(0,fmin(p->height,floor(top))),x1=(int)fmax(0,fmin(p->width,ceil(far_x))),y1=(int)fmax(0,fmin(p->height,ceil(far_y)));
    if(!promote_to_color(p))return E_OUTOFMEMORY;
    unsigned opacity=p->ink>>24;
    for(int py=y0;py<y1;py++)for(int px=x0;px<x1;px++){double sx=((double)px+.5-left)/scale-.5,sy=((double)py+.5-top)/scale-.5;int ix=(int)floor(sx),iy=(int)floor(sy);double fx=sx-ix,fy=sy-iy;uint32_t q[4]={glyph_pixel(p,ix,iy),glyph_pixel(p,ix+1,iy),glyph_pixel(p,ix,iy+1),glyph_pixel(p,ix+1,iy+1)};unsigned components[4];for(unsigned c=0;c<4;c++){unsigned shift=c*8;double a=(q[0]>>shift&255)*(1-fx)+(q[1]>>shift&255)*fx,b=(q[2]>>shift&255)*(1-fx)+(q[3]>>shift&255)*fx;components[c]=div255((unsigned)floor(a*(1-fy)+b*fy+.5)*opacity);}unsigned alpha=components[3];if(!alpha)continue;uint32_t *dest=p->pixels+(size_t)py*p->width+px,out=(alpha+div255((*dest>>24)*(255-alpha)))<<24;for(unsigned c=0;c<3;c++){unsigned value=(components[c]<alpha?components[c]:alpha)+div255(((*dest>>(c*8))&255)*(255-alpha));out|=(value>255?255:value)<<(c*8);}*dest=out;}
    return S_OK;
}
static HRESULT paint_run(painter *p,FLOAT x,FLOAT y,UINT32 mode,const dw_glyph_run *run,uint32_t color){
    if(!run->isSideways&&run->glyphAdvances&&run->fontFace==p->context->mono_face)return paint_outline(p,x,y,mode,run,color);
    static const GUID face4_id={0x27f2a904,0x4eb8,0x441d,{0x96,0x78,0x05,0x63,0xf5,0x3e,0x3e,0x2f}};
    dw_face4 *face=NULL;if(run->isSideways||!run->glyphAdvances||FAILED(((dw_unknown *)run->fontFace)->v->QueryInterface(run->fontFace,&face4_id,(void **)&face)))return paint_outline(p,x,y,mode,run,color);
    if(!(face->v->GetGlyphImageFormatsAll(face)&(DW_IMAGE_PNG|DW_IMAGE_JPEG|DW_IMAGE_TIFF|DW_IMAGE_BGRA))){p->context->mono_face=run->fontFace;dw_release(face);return paint_outline(p,x,y,mode,run,color);}
    HRESULT hr=S_OK;float pen=x;bool rtl=(run->bidiLevel&1)!=0;
    for(UINT32 i=0;i<run->glyphCount;i++){hr=paint_bitmap_glyph(p,face,run,i,pen,y);if(hr==S_FALSE){dw_glyph_run single=*run;single.glyphCount=1;single.glyphIndices=run->glyphIndices+i;single.glyphAdvances=run->glyphAdvances+i;single.glyphOffsets=run->glyphOffsets?run->glyphOffsets+i:NULL;hr=paint_outline(p,pen,y,mode,&single,color);}if(FAILED(hr))break;pen+=rtl?-run->glyphAdvances[i]:run->glyphAdvances[i];}
    dw_release(face);return hr;
}
static HRESULT STDMETHODCALLTYPE draw_run(void *self,void *context,FLOAT x,FLOAT y,UINT32 mode,const dw_glyph_run *run,const dw_glyph_description *description,void *effect){(void)context;(void)effect;painter *p=self;cp_dw_text *w=p->context;dw_enumerator *layers=NULL;HRESULT hr=w->factory->v->TranslateColorGlyphRun(w->factory,x,y,run,description,mode,NULL,0,&layers);bool any=false;
    if(SUCCEEDED(hr)&&layers){BOOL has=FALSE;while(SUCCEEDED(hr=layers->v->MoveNext(layers,&has))&&has){const dw_color_run *layer=NULL;hr=layers->v->GetCurrentRun(layers,&layer);if(FAILED(hr)||!layer)break;any=true;uint32_t color=p->ink;if(layer->paletteIndex!=0xffff){color=cp_color_argb((cp_color){layer->runColor.r,layer->runColor.g,layer->runColor.b,layer->runColor.a*((p->ink>>24)/255.f)});if(!promote_to_color(p))return p->error=E_OUTOFMEMORY;}hr=paint_run(p,layer->baselineOriginX,layer->baselineOriginY,mode,&layer->glyphRun,color);if(FAILED(hr))break;}dw_release(layers);if(FAILED(hr))return p->error=hr;}
    if(!any)hr=paint_run(p,x,y,mode,run,p->ink);if(FAILED(hr))p->error=hr;return hr;
}
static HRESULT STDMETHODCALLTYPE decoration(void *self,void *context,FLOAT x,FLOAT y,const void *description,void *effect){(void)self;(void)context;(void)x;(void)y;(void)description;(void)effect;return S_OK;}
static HRESULT STDMETHODCALLTYPE inline_object(void *self,void *context,FLOAT x,FLOAT y,void *object,BOOL sideways,BOOL rtl,void *effect){(void)self;(void)context;(void)x;(void)y;(void)object;(void)sideways;(void)rtl;(void)effect;return E_NOTIMPL;}
static HRESULT STDMETHODCALLTYPE probe_draw_run(void *self,void *context,FLOAT x,FLOAT y,UINT32 mode,const dw_glyph_run *run,const dw_glyph_description *description,void *effect){(void)context;(void)x;(void)y;(void)mode;(void)description;(void)effect;
    struct {dw_renderer iface;LONG refs;float cap;} *p=self;
    if(p->cap<=0.0f&&run&&run->fontFace){dw_face *face=run->fontFace;dw_font_metrics fm={0};face->v->GetMetrics(face,&fm);if(fm.designUnitsPerEm>0&&fm.capHeight>0)p->cap=run->fontEmSize*(float)fm.capHeight/(float)fm.designUnitsPerEm;}
    return S_OK;
}
static const dw_renderer_vtable renderer={query,addref,release,snapping,transform,pixels_per_dip,draw_run,decoration,decoration,inline_object};
static const dw_renderer_vtable probe_vtable={query,addref,release,snapping,transform,pixels_per_dip,probe_draw_run,decoration,decoration,inline_object};
static float probe_cap_height(dw_layout *layout){
    typedef struct {dw_renderer iface;LONG refs;float cap;} cap_probe;
    cap_probe probe={{&probe_vtable},1,0.0f};
    if(layout)layout->v->Draw(layout,NULL,&probe.iface,0,0);
    return probe.cap;
}
static bool refresh_dib(cp_dw_text *w){
    w->dib_bits=NULL;w->dib_stride=0;if(!w->bitmap)return false;
    HDC dc=w->bitmap->v->GetMemoryDC(w->bitmap);if(!dc)return false;
    DIBSECTION dib={0};HBITMAP bitmap=(HBITMAP)GetCurrentObject(dc,OBJ_BITMAP);
    if(GetObjectW(bitmap,sizeof dib,&dib)!=sizeof dib||!dib.dsBm.bmBits||dib.dsBm.bmBitsPixel!=32||dib.dsBm.bmWidth<w->width||dib.dsBm.bmHeight<w->height)return false;
    w->dib_bits=dib.dsBm.bmBits;w->dib_stride=dib.dsBm.bmWidthBytes;return true;
}
static bool raster(cp_dw_text *w,color_run *r,int x,int y,int width,int height,uint32_t color){
    if(r->rasterized&&r->x==x&&r->y==y&&r->width==width&&r->height==height&&(!r->colored||r->color==color))return true;
    size_t count=(size_t)width*(size_t)height;if(count>DW_PIXELS)return false;
    uint8_t *alpha=calloc(count,1);if(!alpha)return false;HRESULT hr=S_OK;
    int bw=w->width<width?width:w->width,bh=w->height<height?height:w->height;
    if(!w->bitmap){hr=w->gdi->v->CreateBitmapRenderTarget(w->gdi,NULL,(UINT32)bw,(UINT32)bh,&w->bitmap);if(SUCCEEDED(hr)){w->width=bw;w->height=bh;hr=w->bitmap->v->SetPixelsPerDip(w->bitmap,1);if(SUCCEEDED(hr)&&!refresh_dib(w))hr=E_FAIL;}}
    else if(bw>w->width||bh>w->height){hr=w->bitmap->v->Resize(w->bitmap,(UINT32)bw,(UINT32)bh);if(SUCCEEDED(hr)){w->width=bw;w->height=bh;hr=w->bitmap->v->SetPixelsPerDip(w->bitmap,1);if(SUCCEEDED(hr)&&!refresh_dib(w))hr=E_FAIL;}}
    else if(!w->dib_bits&&!refresh_dib(w))hr=E_FAIL;
    painter p={0};p.iface.v=&renderer;p.refs=1;p.context=w;p.alpha=alpha;p.ink=color;p.width=width;p.height=height;
    if(SUCCEEDED(hr))hr=r->layout->v->Draw(r->layout,NULL,&p.iface,(FLOAT)-x,(FLOAT)-y);if(SUCCEEDED(hr))hr=p.error;free(p.glyph_pixels);
    if(FAILED(hr)){free(p.alpha);free(p.pixels);return false;}
    size_t bytes=p.colored?(count*4):count;
    if(bytes>DW_PIXELS){free(p.alpha);free(p.pixels);return false;}
    size_t existing=run_bytes(r);
    while(w->pixels-existing+bytes>DW_PIXELS){
        color_run *old=NULL;
        for(size_t i=0;i<DW_RUNS;i++)if(run_bytes(w->runs+i)>0&&w->runs+i!=r&&(!old||w->runs[i].used<old->used))old=w->runs+i;
        if(!old){free(p.alpha);free(p.pixels);return false;}
        w->pixels-=run_bytes(old);free(old->alpha);free(old->pixels);old->alpha=NULL;old->pixels=NULL;old->rasterized=false;old->colored=false;
    }
    w->pixels-=existing;free(r->alpha);free(r->pixels);
    r->alpha=p.alpha;r->pixels=p.pixels;r->colored=p.colored;r->color=p.colored?color:0;
    r->x=x;r->y=y;r->width=width;r->height=height;r->rasterized=true;w->pixels+=bytes;return true;
}
static void blit_alpha_mask(cp_canvas *c,int x0,int y0,const uint8_t *mask,int w,int h,uint32_t color){
    unsigned sa=color>>24;if(!sa||!mask)return;
    int vx0=x0>c->clip.x0?x0:c->clip.x0,vy0=y0>c->clip.y0?y0:c->clip.y0;
    int vx1=x0+w<c->clip.x1?x0+w:c->clip.x1,vy1=y0+h<c->clip.y1?y0+h:c->clip.y1;
    if(vx0>=vx1||vy0>=vy1)return;
    uint32_t rgb=color&0x00ffffffu,rb_src=color&0x00ff00ffu,g_src=(color>>8)&255u;
    for(int y=vy0;y<vy1;y++){
        const uint8_t *srow=mask+(size_t)(y-y0)*w;
        uint32_t *drow=c->pixels+(size_t)(y-c->origin_y)*c->stride;
        for(int x=vx0;x<vx1;x++){
            unsigned cov=srow[x-x0];if(!cov)continue;
            unsigned a=(sa==255u)?cov:div255(sa*cov);if(!a)continue;
            uint32_t *dst=drow+(x-c->origin_x);
            if(a>=255u){*dst=0xff000000u|rgb;continue;}
            uint32_t d=*dst,da=255u-a;
            uint32_t rb=rb_src*a+(d&0x00ff00ffu)*da+0x00800080u;
            rb=((rb+((rb>>8)&0x00ff00ffu))>>8)&0x00ff00ffu;
            uint32_t g=div255(g_src*a+((d>>8)&255u)*da);
            *dst=0xff000000u|rb|(g<<8);
        }
    }
}
static void blit_color_pixels(cp_canvas *c,int x0,int y0,const uint32_t *src,int w,int h){
    if(!src)return;
    int vx0=x0>c->clip.x0?x0:c->clip.x0,vy0=y0>c->clip.y0?y0:c->clip.y0;
    int vx1=x0+w<c->clip.x1?x0+w:c->clip.x1,vy1=y0+h<c->clip.y1?y0+h:c->clip.y1;
    if(vx0>=vx1||vy0>=vy1)return;
    for(int y=vy0;y<vy1;y++){
        const uint32_t *srow=src+(size_t)(y-y0)*w;
        uint32_t *drow=c->pixels+(size_t)(y-c->origin_y)*c->stride;
        for(int x=vx0;x<vx1;x++){
            uint32_t s=srow[x-x0];if(!s)continue;
            unsigned a=s>>24;uint32_t *dst=drow+(x-c->origin_x);
            if(a==255u){*dst=s|0xff000000u;continue;}
            uint32_t d=*dst,out=0xff000000u;
            for(unsigned shift=0;shift<=16;shift+=8){
                unsigned sv=(s>>shift)&255u,dv=(d>>shift)&255u;
                unsigned val=div255(sv*255u+dv*(255u-a));
                out|=(val>255u?255u:val)<<shift;
            }
            *dst=out;
        }
    }
}
static bool draw_direct(cp_dw_text *w,const cp_font_desc *font,cp_canvas *c,cp_rect rect,const char *text,float size,uint32_t color,bool draw,float *advance){
    if(!text||!*text){if(advance)*advance=0;return true;}color_run *r=shape(w,font,c,text,size);if(!r)return false;if(advance)*advance=r->metrics.widthIncludingTrailingWhitespace/c->scale;if(!draw||!(color>>24))return true;
    double ax=round((double)rect.x*c->scale);
    double ay=(r->cap_height>0.0f&&r->baseline>0.0f)?round(((double)rect.y+rect.h*.5)*c->scale+r->cap_height*.5-r->baseline):round(((double)rect.y+rect.h*.5)*c->scale-r->metrics.height*.5);
    if(!isfinite(ax)||!isfinite(ay)||fabs(ax)>16777216||fabs(ay)>16777216)return false;
    int origin_x=(int)ax,origin_y=(int)ay,full_left=origin_x-(int)ceilf(fmaxf(r->overhang.left,0)),full_top=origin_y-(int)ceilf(fmaxf(r->overhang.top,0)),full_right=origin_x+(int)ceilf(r->metrics.widthIncludingTrailingWhitespace+fmaxf(r->overhang.right,0)),full_bottom=origin_y+(int)ceilf(r->metrics.height+fmaxf(r->overhang.bottom,0));
    int full_w=full_right-full_left,full_h=full_bottom-full_top;
    cp_irect previous=cp_clip_push(c,rect);
    int left=full_left<c->clip.x0?c->clip.x0:full_left,top=full_top<c->clip.y0?c->clip.y0:full_top,right=full_right>c->clip.x1?c->clip.x1:full_right,bottom=full_bottom>c->clip.y1?c->clip.y1:full_bottom;
    int width=right-left,height=bottom-top;
    if(width<=0||height<=0){cp_clip_pop(c,previous);return true;}
    bool full_ok=full_w>0&&full_h>0&&(uint64_t)full_w*(uint64_t)full_h*4<=512u*1024u;
    int rx=full_ok?full_left:left,ry=full_ok?full_top:top,rw=full_ok?full_w:width,rh=full_ok?full_h:height;
    bool ok=raster(w,r,rx-origin_x,ry-origin_y,rw,rh,color);
    if(ok){if(r->colored)blit_color_pixels(c,origin_x+r->x,origin_y+r->y,r->pixels,r->width,r->height);else blit_alpha_mask(c,origin_x+r->x,origin_y+r->y,r->alpha,r->width,r->height,color);}
    cp_clip_pop(c,previous);return ok;
}
typedef struct {
    cp_rect rect;
    cp_font_desc font;
    float size;
    uint32_t color;
    uint64_t font_generation;
    size_t bytes;
} dw_text_cmd;
static bool dw_text_shift_equal(const void *old,size_t old_bytes,const void *now,size_t bytes,int dx,int dy,float scale,cp_irect overlap){
    (void)overlap;
    if(old_bytes<sizeof(dw_text_cmd)||bytes<sizeof(dw_text_cmd))return false;
    const dw_text_cmd *a=old,*b=now;
    if(a->size!=b->size||a->color!=b->color||a->font_generation!=b->font_generation||a->bytes!=b->bytes)return false;
    if(old_bytes!=sizeof *a+a->bytes||bytes!=sizeof *b+b->bytes)return false;
    if(a->font.weight!=b->font.weight||a->font.italic!=b->font.italic||strcmp(a->font.family,b->font.family)!=0)return false;
    if(fabsf(a->rect.h-b->rect.h)>1e-4f)return false;
    if(fabs(((double)a->rect.x*scale+dx)-(double)b->rect.x*scale)>1e-3||fabs(((double)a->rect.y*scale+dy)-(double)b->rect.y*scale)>1e-3)return false;
    return memcmp((const unsigned char *)old+sizeof *a,(const unsigned char *)now+sizeof *b,a->bytes)==0;
}
static void replay_dw_text(cp_canvas *c,void *user,const void *payload,size_t bytes){
    cp_dw_text *w=user;const dw_text_cmd *cmd=payload;
    if(!w||!cmd||bytes<sizeof *cmd||bytes!=sizeof *cmd+cmd->bytes)return;
    char local[256],*buf=cmd->bytes<sizeof local?local:malloc(cmd->bytes+1);
    if(!buf)return;
    memcpy(buf,(const unsigned char *)payload+sizeof *cmd,cmd->bytes);buf[cmd->bytes]=0;
    int px=(int)roundf(clamp(cmd->size*c->scale,1,512));
    uint64_t hash=compute_run_hash(&cmd->font,px,buf,cmd->bytes);
    AcquireSRWLockShared(&w->lock);
    if(w->font_generation==cp_font_memory_generation()){
        color_run *r=find_run_readonly(w,&cmd->font,px,buf,cmd->bytes,hash);
        if(r&&r->rasterized&&(!r->colored||r->color==cmd->color)){
            double ax=round((double)cmd->rect.x*c->scale);
            double ay=(r->cap_height>0.0f&&r->baseline>0.0f)?round(((double)cmd->rect.y+cmd->rect.h*.5)*c->scale+r->cap_height*.5-r->baseline):round(((double)cmd->rect.y+cmd->rect.h*.5)*c->scale-r->metrics.height*.5);
            if(isfinite(ax)&&isfinite(ay)&&fabs(ax)<=16777216&&fabs(ay)<=16777216){
                int origin_x=(int)ax,origin_y=(int)ay,full_left=origin_x-(int)ceilf(fmaxf(r->overhang.left,0)),full_top=origin_y-(int)ceilf(fmaxf(r->overhang.top,0)),full_right=origin_x+(int)ceilf(r->metrics.widthIncludingTrailingWhitespace+fmaxf(r->overhang.right,0)),full_bottom=origin_y+(int)ceilf(r->metrics.height+fmaxf(r->overhang.bottom,0));
                cp_irect prev=cp_clip_push(c,cmd->rect);
                int left=full_left<c->clip.x0?c->clip.x0:full_left,top=full_top<c->clip.y0?c->clip.y0:full_top,right=full_right>c->clip.x1?c->clip.x1:full_right,bottom=full_bottom>c->clip.y1?c->clip.y1:full_bottom;
                if(left>=right||top>=bottom){
                    cp_clip_pop(c,prev);InterlockedIncrement64(&w->hits);ReleaseSRWLockShared(&w->lock);
                    if(buf!=local)free(buf);return;
                }
                int rx0=origin_x+r->x,ry0=origin_y+r->y,rx1=rx0+r->width,ry1=ry0+r->height;
                if(rx0<=left&&ry0<=top&&rx1>=right&&ry1>=bottom){
                    if(r->colored)blit_color_pixels(c,rx0,ry0,r->pixels,r->width,r->height);
                    else blit_alpha_mask(c,rx0,ry0,r->alpha,r->width,r->height,cmd->color);
                    cp_clip_pop(c,prev);InterlockedIncrement64(&w->hits);ReleaseSRWLockShared(&w->lock);
                    if(buf!=local)free(buf);return;
                }
                cp_clip_pop(c,prev);
            }
        }
    }
    ReleaseSRWLockShared(&w->lock);
    AcquireSRWLockExclusive(&w->lock);
    draw_direct(w,&cmd->font,c,cmd->rect,buf,cmd->size,cmd->color,true,NULL);
    ReleaseSRWLockExclusive(&w->lock);
    if(buf!=local)free(buf);
}
bool cp_dw_text_draw(cp_dw_text *w,const cp_font_desc *font,cp_canvas *c,cp_rect rect,const char *text,float size,uint32_t color,bool draw,float *advance){
    if(!text||!*text){if(advance)*advance=0;return true;}
    if(c&&c->recorder&&draw&&(color>>24)){
        if(!w||!font||!isfinite(size)||!isfinite(rect.x)||!isfinite(rect.y)||!isfinite(rect.w)||!isfinite(rect.h)||rect.w<=0||rect.h<=0)return false;
        size_t bytes=strlen(text);if(bytes>INT_MAX)return false;
        if(advance){
            int px=(int)roundf(clamp(size*c->scale,1,512));
            uint64_t hash=compute_run_hash(font,px,text,bytes);
            bool hit_ok=false;
            AcquireSRWLockShared(&w->lock);
            if(w->font_generation==cp_font_memory_generation()){
                const color_run *r=find_run_readonly(w,font,px,text,bytes,hash);
                if(r){*advance=r->metrics.widthIncludingTrailingWhitespace/c->scale;InterlockedIncrement64(&w->hits);hit_ok=true;}
            }
            ReleaseSRWLockShared(&w->lock);
            if(!hit_ok){
                AcquireSRWLockExclusive(&w->lock);
                color_run *r=shape(w,font,c,text,size);
                *advance=r?r->metrics.widthIncludingTrailingWhitespace/c->scale:0.0f;
                ReleaseSRWLockExclusive(&w->lock);
                if(!r)return false;
            }
        }
        double fx0=floor((double)rect.x*c->scale),fy0=floor((double)rect.y*c->scale),fx1=ceil(((double)rect.x+rect.w)*c->scale),fy1=ceil(((double)rect.y+rect.h)*c->scale);
        if(!isfinite(fx0)||!isfinite(fy0)||!isfinite(fx1)||!isfinite(fy1)||fabs(fx0)>16777216||fabs(fy0)>16777216||fabs(fx1)>16777216||fabs(fy1)>16777216)return false;
        int x0=(int)fx0,y0=(int)fy0,x1=(int)fx1,y1=(int)fy1;
        if(x0<c->clip.x0)x0=c->clip.x0;if(y0<c->clip.y0)y0=c->clip.y0;
        if(x1>c->clip.x1)x1=c->clip.x1;if(y1>c->clip.y1)y1=c->clip.y1;
        if(x0>=x1||y0>=y1)return true;
        dw_text_cmd cmd;memset(&cmd,0,sizeof cmd);
        size_t fl=strlen(font->family);if(fl>=sizeof cmd.font.family)fl=sizeof cmd.font.family-1;
        memcpy(cmd.font.family,font->family,fl);
        cmd.font.weight=font->weight;cmd.font.italic=font->italic;
        cmd.rect=rect;cmd.size=size;cmd.color=color;
        cmd.font_generation=cp_font_memory_generation();
        cmd.bytes=bytes;
        if(cp_scene_record_builtin(c,replay_dw_text,w,(cp_irect){x0,y0,x1,y1},false,&cmd,sizeof cmd,text,bytes,dw_text_shift_equal,NULL))return true;
    }
    AcquireSRWLockExclusive(&w->lock);
    bool ok=draw_direct(w,font,c,rect,text,size,color,draw,advance);
    ReleaseSRWLockExclusive(&w->lock);
    return ok;
}
static UINT32 units(const color_run *r,size_t byte){if(byte>r->bytes)byte=r->bytes;return byte?(UINT32)MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,r->text,(int)byte,NULL,0):0;}
float cp_dw_text_caret(cp_dw_text *w,const cp_font_desc *font,cp_canvas *c,const char *text,size_t byte,float size,bool before){color_run *r=shape(w,font,c,text,size);if(!r)return 0;UINT32 at=units(r,byte);BOOL trailing=FALSE;if(before&&at){at--;if(at&&r->wide[at]>=0xdc00&&r->wide[at]<=0xdfff)at--;trailing=TRUE;}FLOAT x=0,y=0;dw_hit hit={0};r->layout->v->HitTestTextPosition(r->layout,at,trailing,&x,&y,&hit);return x/c->scale;}
size_t cp_dw_text_hit(cp_dw_text *w,const cp_font_desc *font,cp_canvas *c,const char *text,float x,float size,bool *before){color_run *r=shape(w,font,c,text,size);if(!r){if(before)*before=true;return 0;}BOOL trailing=FALSE,inside=FALSE;dw_hit hit={0};if(FAILED(r->layout->v->HitTestPoint(r->layout,x*c->scale,0,&trailing,&inside,&hit)))return 0;UINT32 at=hit.textPosition+(trailing?hit.length:0);if(at>r->length)at=(UINT32)r->length;if(before)*before=trailing!=FALSE;int bytes=at?WideCharToMultiByte(CP_UTF8,WC_ERR_INVALID_CHARS,r->wide,(int)at,NULL,0,NULL,NULL):0;return bytes>0?(size_t)bytes:0;}
bool cp_dw_text_selection(cp_dw_text *w,const cp_font_desc *font,cp_canvas *c,cp_rect rect,const char *text,size_t from,size_t to,float size,uint32_t color){color_run *r=shape(w,font,c,text,size);if(!r)return false;UINT32 a=units(r,from),b=units(r,to),count=0;if(b<a){UINT32 temp=a;a=b;b=temp;}if(a==b)return true;
    r->layout->v->HitTestTextRange(r->layout,a,b-a,0,0,NULL,0,&count);if(!count)return true;dw_hit local[16],*hits=count<=16?local:malloc((size_t)count*sizeof *hits);if(!hits)return false;HRESULT hr=r->layout->v->HitTestTextRange(r->layout,a,b-a,0,0,hits,count,&count);if(SUCCEEDED(hr))for(UINT32 i=0;i<count;i++)cp_fill_rect(c,(cp_rect){rect.x+hits[i].left/c->scale,rect.y,hits[i].width/c->scale,rect.h},color);if(hits!=local)free(hits);return SUCCEEDED(hr);
}
cp_text_cache_stats cp_dw_text_stats(const cp_dw_text *w){cp_text_cache_stats s={0};if(w){s.hits=(uint64_t)InterlockedCompareExchange64((volatile LONG64 *)&w->hits,0,0);s.misses=w->misses;s.units=w->units;s.glyph_bytes=w->pixels;for(size_t i=0;i<DW_RUNS;i++)if(w->runs[i].text)s.entries++;}return s;}

bool cp_dw_text_private_family(cp_dw_text *w,const char *family){if(!w||!family)return false;WCHAR wide[128];if(!MultiByteToWideChar(CP_UTF8,MB_ERR_INVALID_CHARS,family,-1,wide,128))return false;return cp_dw_fonts_family(w->fonts,wide)!=NULL;}

static bool visual_point(void *user,size_t unit,bool before,float *x,float *other){color_run *r=user;if(unit>r->length)unit=r->length;BOOL trailing=FALSE;if((before&&unit)||unit==r->length){unit--;if(unit&&r->wide[unit]>=0xdc00&&r->wide[unit]<=0xdfff)unit--;trailing=TRUE;}FLOAT y=0;dw_hit h={0};HRESULT a=r->layout->v->HitTestTextPosition(r->layout,(UINT32)unit,trailing,x,&y,&h),b=r->layout->v->HitTestTextPosition(r->layout,(UINT32)unit,!trailing,other,&y,&h);return SUCCEEDED(a)&&SUCCEEDED(b);}
cp_text_position cp_dw_text_move(cp_dw_text *w,const cp_font_desc *font,cp_canvas *c,const char *text,cp_text_position from,int direction,bool word,float size){color_run *r=shape(w,font,c,text,size);return r?cp_visual_neighbor(text,from,direction,word,visual_point,r):(cp_text_position){SIZE_MAX,true};}
