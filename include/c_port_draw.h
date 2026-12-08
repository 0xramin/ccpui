#ifndef C_PORT_DRAW_H
#define C_PORT_DRAW_H
#include "c_port.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef enum {CP_STROKE_LINE,CP_STROKE_CIRCLE,CP_STROKE_ARC} cp_stroke_kind;
/* Line: x,y to a,b. Circle: center x,y radius a. Arc: center x,y,
 * radius a, start b/end c in radians; positive angles clockwise. */
typedef struct {cp_stroke_kind kind;float x,y,a,b,c;} cp_stroke;
bool cp_stroke_draw(cp_canvas *,const cp_stroke *,size_t count,float width,uint32_t color);
void cp_stroke_rounded(cp_rect,float radius,cp_stroke out[8]);
bool cp_polygon(cp_canvas *,const cp_point *,size_t count,uint32_t color);
void cp_shadow(cp_canvas *,cp_rect,float radius,float blur,uint32_t color);
void cp_round_corners(cp_canvas *,cp_rect,float radius,uint32_t color);
bool cp_move_rect(cp_canvas *,cp_rect,int dx,int dy);
/* Physical-pixel grayscale coverage, for font/image-mask backends. */
bool cp_mask(cp_canvas *,int x,int y,int width,int height,const uint8_t *,int stride,uint32_t color);
/* Initialize to zero. Capture owns its pixels; dispose once. Captures retain
 * capacity for reuse, and are invalid for restore after the DPI scale changes. */
typedef struct {cp_irect area;uint32_t *pixels;size_t capacity;float scale;} cp_capture;
bool cp_capture_into(cp_canvas *,cp_rect,cp_capture *);
bool cp_capture_covers(const cp_capture *,cp_rect,float scale);
void cp_capture_dispose(cp_capture *);
void cp_capture_restore(cp_canvas *,const cp_capture *,uint32_t tint);
/* Bilinear sampling and one group-opacity blend; clipped to the original area
 * like CPUI's capture transition. radius is logical; scale is about the center. */
bool cp_capture_blend(cp_canvas *,const cp_capture *,float radius,float opacity,float scale);
void cp_checker(cp_canvas *,cp_rect,float cell,uint32_t first,uint32_t second);
typedef struct {const char *name,*category,*keywords;const cp_stroke *shapes;size_t count;} cp_icon;
size_t cp_icon_count(void);
const cp_icon *cp_icon_at(size_t);
const cp_icon *cp_icon_find(const char *name);
bool cp_icon_draw(cp_canvas *,const cp_icon *,cp_rect,uint32_t color);
bool cp_icon_draw_snapped(cp_canvas *,const cp_icon *,cp_rect,uint32_t color);
/* Returns required bytes including NUL. Writes a full SVG only if capacity fits. */
size_t cp_icon_svg(const cp_icon *,char *destination,size_t capacity);
typedef enum {CP_GRADIENT_LINEAR,CP_GRADIENT_RADIAL} cp_gradient_kind;
typedef struct {float offset;uint32_t color;} cp_color_stop;
typedef struct {
    cp_gradient_kind kind;
    cp_point start,end;
    const cp_color_stop *stops;
    size_t stop_count;
} cp_gradient;
void cp_fill_gradient(cp_canvas *,cp_rect,const float radii[4],const cp_gradient *);
typedef enum {CP_BORDER_SOLID,CP_BORDER_DASHED,CP_BORDER_DOTTED} cp_border_style;
void cp_border_styled(cp_canvas *,cp_rect,const float radii[4],float width,uint32_t color,cp_border_style,float dash,float gap);
#ifdef __cplusplus
}
#endif
#endif
