/* Minimal C declarations of the Windows SDK DirectWrite COM ABI. Interface
 * slots/types follow dwrite.h and dwrite_2.h; no C++ or third-party header code. */
#ifndef CP_DWRITE_ABI_H
#define CP_DWRITE_ABI_H
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <unknwn.h>
#include <stddef.h>
#define DW_UNKNOWN HRESULT (STDMETHODCALLTYPE *QueryInterface)(void *,REFIID,void **);ULONG (STDMETHODCALLTYPE *AddRef)(void *);ULONG (STDMETHODCALLTYPE *Release)(void *)
#define DW_UNUSED(name,count) void (STDMETHODCALLTYPE *name[count])(void)
typedef struct {float m11,m12,m21,m22,dx,dy;} dw_matrix;
typedef struct {float advanceOffset,ascenderOffset;} dw_glyph_offset;
typedef struct {void *fontFace;FLOAT fontEmSize;UINT32 glyphCount;const UINT16 *glyphIndices;const FLOAT *glyphAdvances;const dw_glyph_offset *glyphOffsets;BOOL isSideways;UINT32 bidiLevel;} dw_glyph_run;
typedef struct {const WCHAR *localeName,*string;UINT32 stringLength;const UINT16 *clusterMap;UINT32 textPosition;} dw_glyph_description;
typedef struct {float r,g,b,a;} dw_color;
typedef struct {dw_glyph_run glyphRun;dw_glyph_description *glyphRunDescription;float baselineOriginX,baselineOriginY;dw_color runColor;UINT16 paletteIndex;} dw_color_run;
typedef struct {float left,top,width,widthIncludingTrailingWhitespace,height,layoutWidth,layoutHeight;UINT32 maxBidiReorderingDepth,lineCount;} dw_metrics;
typedef struct {UINT32 length,trailingWhitespaceLength,newlineLength;FLOAT height,baseline;BOOL isTrimmed;} dw_line_metrics;
typedef struct {UINT16 designUnitsPerEm,ascent,descent;INT16 lineGap;UINT16 capHeight,xHeight;INT16 underlinePosition;UINT16 underlineThickness;INT16 strikethroughPosition;UINT16 strikethroughThickness;} dw_font_metrics;
typedef struct {FLOAT left,top,right,bottom;} dw_overhang;
typedef struct {UINT32 textPosition,length;FLOAT left,top,width,height;UINT32 bidiLevel;BOOL isText,isTrimmed;} dw_hit;
typedef struct dw_factory dw_factory;
typedef struct dw_format dw_format;
typedef struct dw_layout dw_layout;
typedef struct dw_gdi dw_gdi;
typedef struct dw_bitmap dw_bitmap;
typedef struct dw_enumerator dw_enumerator;
typedef struct dw_renderer dw_renderer;
typedef struct {DW_UNKNOWN;} dw_unknown_vtable;
typedef struct {const dw_unknown_vtable *v;} dw_unknown;
static void dw_release(void *object){if(object)((dw_unknown *)object)->v->Release(object);}
typedef struct {
    DW_UNKNOWN;
    HRESULT (STDMETHODCALLTYPE *GetSystemFontCollection)(void *,void **,BOOL);
    HRESULT (STDMETHODCALLTYPE *CreateCustomFontCollection)(void *,void *,const void *,UINT32,void **);
    HRESULT (STDMETHODCALLTYPE *RegisterFontCollectionLoader)(void *,void *);
    HRESULT (STDMETHODCALLTYPE *UnregisterFontCollectionLoader)(void *,void *);
    DW_UNUSED(slot7,1);
    HRESULT (STDMETHODCALLTYPE *CreateCustomFontFileReference)(void *,const void *,UINT32,void *,void **);
    DW_UNUSED(slot9,1);
    HRESULT (STDMETHODCALLTYPE *CreateRenderingParams)(void *,void **);
    DW_UNUSED(slot11,1);
    HRESULT (STDMETHODCALLTYPE *CreateCustomRenderingParams)(void *,FLOAT,FLOAT,FLOAT,UINT32,UINT32,void **);
    HRESULT (STDMETHODCALLTYPE *RegisterFontFileLoader)(void *,void *);
    HRESULT (STDMETHODCALLTYPE *UnregisterFontFileLoader)(void *,void *);
    HRESULT (STDMETHODCALLTYPE *CreateTextFormat)(void *,const WCHAR *,void *,UINT32,UINT32,UINT32,FLOAT,const WCHAR *,dw_format **);
    DW_UNUSED(slot16,1);
    HRESULT (STDMETHODCALLTYPE *GetGdiInterop)(void *,dw_gdi **);
    HRESULT (STDMETHODCALLTYPE *CreateTextLayout)(void *,const WCHAR *,UINT32,dw_format *,FLOAT,FLOAT,dw_layout **);
    DW_UNUSED(slot19_27,9);
    HRESULT (STDMETHODCALLTYPE *TranslateColorGlyphRun)(void *,FLOAT,FLOAT,const dw_glyph_run *,const dw_glyph_description *,UINT32,const dw_matrix *,UINT32,dw_enumerator **);
} dw_factory_vtable;
struct dw_factory {const dw_factory_vtable *v;};
typedef struct {
    DW_UNKNOWN;
    HRESULT (STDMETHODCALLTYPE *SetTextAlignment)(void *,UINT32);
    HRESULT (STDMETHODCALLTYPE *SetParagraphAlignment)(void *,UINT32);
    HRESULT (STDMETHODCALLTYPE *SetWordWrapping)(void *,UINT32);
    HRESULT (STDMETHODCALLTYPE *SetReadingDirection)(void *,UINT32);
} dw_format_vtable;
struct dw_format {const dw_format_vtable *v;};
typedef struct {
    DW_UNKNOWN;
    HRESULT (STDMETHODCALLTYPE *SetTextAlignment)(void *,UINT32);
    HRESULT (STDMETHODCALLTYPE *SetParagraphAlignment)(void *,UINT32);
    HRESULT (STDMETHODCALLTYPE *SetWordWrapping)(void *,UINT32);
    HRESULT (STDMETHODCALLTYPE *SetReadingDirection)(void *,UINT32);
    DW_UNUSED(slot7_27,21);
    HRESULT (STDMETHODCALLTYPE *SetMaxWidth)(void *,FLOAT);
    HRESULT (STDMETHODCALLTYPE *SetMaxHeight)(void *,FLOAT);
    DW_UNUSED(slot30_57,28);
    HRESULT (STDMETHODCALLTYPE *Draw)(void *,void *,dw_renderer *,FLOAT,FLOAT);
    HRESULT (STDMETHODCALLTYPE *GetLineMetrics)(void *,dw_line_metrics *,UINT32,UINT32 *);
    HRESULT (STDMETHODCALLTYPE *GetMetrics)(void *,dw_metrics *);
    HRESULT (STDMETHODCALLTYPE *GetOverhangMetrics)(void *,dw_overhang *);
    DW_UNUSED(slot62_63,2);
    HRESULT (STDMETHODCALLTYPE *HitTestPoint)(void *,FLOAT,FLOAT,BOOL *,BOOL *,dw_hit *);
    HRESULT (STDMETHODCALLTYPE *HitTestTextPosition)(void *,UINT32,BOOL,FLOAT *,FLOAT *,dw_hit *);
    HRESULT (STDMETHODCALLTYPE *HitTestTextRange)(void *,UINT32,UINT32,FLOAT,FLOAT,dw_hit *,UINT32,UINT32 *);
} dw_layout_vtable;
struct dw_layout {const dw_layout_vtable *v;};
_Static_assert(offsetof(dw_layout_vtable,GetLineMetrics)/sizeof(void *)==59,"DirectWrite TextLayout GetLineMetrics slot");
typedef struct {DW_UNKNOWN;DW_UNUSED(slot3_7,5);void (STDMETHODCALLTYPE *GetMetrics)(void *,dw_font_metrics *);} dw_face_vtable;
typedef struct {const dw_face_vtable *v;} dw_face;
_Static_assert(offsetof(dw_face_vtable,GetMetrics)/sizeof(void *)==8,"DirectWrite FontFace GetMetrics slot");
typedef struct {DW_UNKNOWN;HRESULT (STDMETHODCALLTYPE *CreateFontFromLOGFONT)(void *,const LOGFONTW *,void **);DW_UNUSED(slot4_6,3);HRESULT (STDMETHODCALLTYPE *CreateBitmapRenderTarget)(void *,HDC,UINT32,UINT32,dw_bitmap **);} dw_gdi_vtable;
struct dw_gdi {const dw_gdi_vtable *v;};
typedef struct {
    DW_UNKNOWN;
    HRESULT (STDMETHODCALLTYPE *DrawGlyphRun)(void *,FLOAT,FLOAT,UINT32,const dw_glyph_run *,void *,COLORREF,RECT *);
    HDC (STDMETHODCALLTYPE *GetMemoryDC)(void *);
    FLOAT (STDMETHODCALLTYPE *GetPixelsPerDip)(void *);
    HRESULT (STDMETHODCALLTYPE *SetPixelsPerDip)(void *,FLOAT);
    HRESULT (STDMETHODCALLTYPE *GetCurrentTransform)(void *,dw_matrix *);
    HRESULT (STDMETHODCALLTYPE *SetCurrentTransform)(void *,const dw_matrix *);
    HRESULT (STDMETHODCALLTYPE *GetSize)(void *,SIZE *);
    HRESULT (STDMETHODCALLTYPE *Resize)(void *,UINT32,UINT32);
} dw_bitmap_vtable;
struct dw_bitmap {const dw_bitmap_vtable *v;};
typedef struct {DW_UNKNOWN;HRESULT (STDMETHODCALLTYPE *MoveNext)(void *,BOOL *);HRESULT (STDMETHODCALLTYPE *GetCurrentRun)(void *,const dw_color_run **);} dw_enumerator_vtable;
struct dw_enumerator {const dw_enumerator_vtable *v;};
typedef struct {
    DW_UNKNOWN;
    HRESULT (STDMETHODCALLTYPE *IsPixelSnappingDisabled)(void *,void *,BOOL *);
    HRESULT (STDMETHODCALLTYPE *GetCurrentTransform)(void *,void *,dw_matrix *);
    HRESULT (STDMETHODCALLTYPE *GetPixelsPerDip)(void *,void *,FLOAT *);
    HRESULT (STDMETHODCALLTYPE *DrawGlyphRun)(void *,void *,FLOAT,FLOAT,UINT32,const dw_glyph_run *,const dw_glyph_description *,void *);
    HRESULT (STDMETHODCALLTYPE *DrawUnderline)(void *,void *,FLOAT,FLOAT,const void *,void *);
    HRESULT (STDMETHODCALLTYPE *DrawStrikethrough)(void *,void *,FLOAT,FLOAT,const void *,void *);
    HRESULT (STDMETHODCALLTYPE *DrawInlineObject)(void *,void *,FLOAT,FLOAT,void *,BOOL,BOOL,void *);
} dw_renderer_vtable;
struct dw_renderer {const dw_renderer_vtable *v;};
/* IDWriteFontFace4 slots follow the inherited FontFace/1/2/3 SDK ABI. */
enum {DW_IMAGE_PNG=0x10,DW_IMAGE_JPEG=0x20,DW_IMAGE_TIFF=0x40,DW_IMAGE_BGRA=0x80};
typedef struct {const void *imageData;UINT32 imageDataSize,uniqueDataId,pixelsPerEm;struct {UINT32 width,height;} pixelSize;POINT horizontalLeftOrigin,horizontalRightOrigin,verticalTopOrigin,verticalBottomOrigin;} dw_glyph_image;
typedef struct {DW_UNKNOWN;DW_UNUSED(slot3_48,46);HRESULT (STDMETHODCALLTYPE *GetGlyphImageFormats)(void *,UINT16,UINT32,UINT32,UINT32 *);UINT32 (STDMETHODCALLTYPE *GetGlyphImageFormatsAll)(void *);HRESULT (STDMETHODCALLTYPE *GetGlyphImageData)(void *,UINT16,UINT32,UINT32,dw_glyph_image *,void **);void (STDMETHODCALLTYPE *ReleaseGlyphImageData)(void *,void *);} dw_face4_vtable;
typedef struct {const dw_face4_vtable *v;} dw_face4;
/* MSVC places the two same-class overloads in reverse textual order. Verified
 * with a Windows SDK C++ call-site assembly probe; app declarations stay C. */
_Static_assert(offsetof(dw_face4_vtable,GetGlyphImageFormats)/sizeof(void *)==49,"DirectWrite FontFace4 per-glyph formats slot");
_Static_assert(offsetof(dw_face4_vtable,GetGlyphImageFormatsAll)/sizeof(void *)==50,"DirectWrite FontFace4 all formats slot");
_Static_assert(offsetof(dw_face4_vtable,GetGlyphImageData)/sizeof(void *)==51,"DirectWrite FontFace4 image data slot");
_Static_assert(offsetof(dw_face4_vtable,ReleaseGlyphImageData)/sizeof(void *)==52,"DirectWrite FontFace4 image release slot");

typedef struct {DW_UNKNOWN;HRESULT (STDMETHODCALLTYPE *CreateStreamFromKey)(void *,const void *,UINT32,void **);} dw_file_loader_vtable;
typedef struct {const dw_file_loader_vtable *v;} dw_file_loader;
typedef struct {DW_UNKNOWN;HRESULT (STDMETHODCALLTYPE *ReadFileFragment)(void *,const void **,UINT64,UINT64,void **);void (STDMETHODCALLTYPE *ReleaseFileFragment)(void *,void *);HRESULT (STDMETHODCALLTYPE *GetFileSize)(void *,UINT64 *);HRESULT (STDMETHODCALLTYPE *GetLastWriteTime)(void *,UINT64 *);} dw_stream_vtable;
typedef struct {const dw_stream_vtable *v;} dw_stream;
typedef struct {DW_UNKNOWN;HRESULT (STDMETHODCALLTYPE *CreateEnumeratorFromKey)(void *,dw_factory *,const void *,UINT32,void **);} dw_collection_loader_vtable;
typedef struct {const dw_collection_loader_vtable *v;} dw_collection_loader;
typedef struct {DW_UNKNOWN;HRESULT (STDMETHODCALLTYPE *MoveNext)(void *,BOOL *);HRESULT (STDMETHODCALLTYPE *GetCurrentFontFile)(void *,void **);} dw_files_vtable;
typedef struct {const dw_files_vtable *v;} dw_files;
typedef struct {DW_UNKNOWN;HRESULT (STDMETHODCALLTYPE *GetFontFamily)(void *,void **);UINT32 (STDMETHODCALLTYPE *GetWeight)(void *);} dw_font_vtable;
typedef struct {const dw_font_vtable *v;} dw_font;
typedef struct {DW_UNKNOWN;DW_UNUSED(list_slots,3);HRESULT (STDMETHODCALLTYPE *GetFamilyNames)(void *,void **);HRESULT (STDMETHODCALLTYPE *GetFirstMatchingFont)(void *,UINT32,UINT32,UINT32,dw_font **);} dw_font_family_vtable;
typedef struct {const dw_font_family_vtable *v;} dw_font_family;
typedef struct {DW_UNKNOWN;UINT32 (STDMETHODCALLTYPE *GetFontFamilyCount)(void *);HRESULT (STDMETHODCALLTYPE *GetFontFamily)(void *,UINT32,dw_font_family **);HRESULT (STDMETHODCALLTYPE *FindFamilyName)(void *,const WCHAR *,UINT32 *,BOOL *);} dw_collection_vtable;
typedef struct {const dw_collection_vtable *v;} dw_collection;
_Static_assert(offsetof(dw_factory_vtable,GetSystemFontCollection)/sizeof(void *)==3,"DirectWrite factory system font collection slot");
_Static_assert(offsetof(dw_collection_vtable,GetFontFamily)/sizeof(void *)==4,"DirectWrite font collection family slot");
_Static_assert(offsetof(dw_collection_vtable,FindFamilyName)/sizeof(void *)==5,"DirectWrite font collection find family slot");
_Static_assert(offsetof(dw_font_family_vtable,GetFirstMatchingFont)/sizeof(void *)==7,"DirectWrite font family match slot");
_Static_assert(offsetof(dw_font_vtable,GetWeight)/sizeof(void *)==4,"DirectWrite font get weight slot");
_Static_assert(offsetof(dw_factory_vtable,CreateTextLayout)/sizeof(void *)==18,"DirectWrite factory slot");
_Static_assert(offsetof(dw_factory_vtable,TranslateColorGlyphRun)/sizeof(void *)==28,"DirectWrite factory2 slot");
_Static_assert(offsetof(dw_layout_vtable,Draw)/sizeof(void *)==58,"DirectWrite layout draw slot");
_Static_assert(offsetof(dw_layout_vtable,HitTestTextRange)/sizeof(void *)==66,"DirectWrite layout hit slot");
_Static_assert(offsetof(dw_gdi_vtable,CreateBitmapRenderTarget)/sizeof(void *)==7,"DirectWrite GDI slot");
#undef DW_UNKNOWN
#undef DW_UNUSED
#endif
