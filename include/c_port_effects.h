#ifndef C_PORT_EFFECTS_H
#define C_PORT_EFFECTS_H
#include "c_port.h"
#ifdef __cplusplus
extern "C" {
#endif
/* Owned premultiplied AARRGGBB. Initialize to zero and dispose once. */
typedef struct cp_layer {uint32_t *pixels,*scratch;size_t capacity,scratch_capacity;int width,height;float scale;void *render_state;} cp_layer;
typedef void (*cp_layer_paint)(cp_canvas *,void *user);
void cp_layer_dispose(cp_layer *);
/* Calls paint once, records its commands and replays over black/white to
 * recover alpha with CPUI's integer unblend rule. Paint uses canvas primitives
 * or recording-aware callbacks; direct readback/scroll-copy is rejected. */
bool cp_layer_render(cp_layer *,int physical_width,int physical_height,float scale,cp_layer_paint,void *user);
bool cp_layer_draw(cp_canvas *,cp_rect,const cp_layer *,float opacity);
/* Separable box passes; radius is logical. Linear cost independent of radius.
 * Edge pixels are extended. Alpha and premultiplied channels blur together. */
bool cp_layer_blur(cp_layer *,float radius,unsigned passes);
/* Caller supplies reusable workspace. Captures surrounding pixels for blur
 * sampling, then writes only rect intersected with the current canvas clip. */
bool cp_backdrop_blur(cp_canvas *,cp_rect,float radius,unsigned passes,uint32_t tint,cp_layer *workspace);
#ifdef __cplusplus
}
#endif
#endif
