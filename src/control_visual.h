#ifndef CP_CONTROL_VISUAL_H
#define CP_CONTROL_VISUAL_H
#include "c_port.h"
typedef void (*cp_control_painter)(cp_ui *,cp_canvas *,cp_rect,void *);
/* Calls paint once. The supplied rect has local coordinates on an alpha layer
 * when opacity < 1. Interaction/accessibility must be registered before this. */
void cp_control_visual(cp_ui *,uint64_t id,cp_rect,float opacity,cp_control_painter,void *);
/* Like upstream fade: a new hovered/pressed control fades in from zero. */
float cp_control_fade(cp_ui *,uint64_t id,bool on);
uint32_t cp_control_mix(uint32_t,uint32_t,float);
uint32_t cp_control_alpha(uint32_t,float);
void cp_control_text(cp_ui *,cp_canvas *,cp_rect,const char *,float size,uint32_t);
void cp_control_stroke(cp_canvas *,cp_rect,float radius,float width,uint32_t);
#endif
