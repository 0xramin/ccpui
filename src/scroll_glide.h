#ifndef C_PORT_SCROLL_GLIDE_H
#define C_PORT_SCROLL_GLIDE_H
#include "c_port_widgets.h"
typedef struct {
    float dist,dur,elapsed,start,since,carried,last_notch_time;
    int last_notch_dir;
    bool active,has_since,has_notch;
} cp_wheel_glide;
void cp_wheel_glide_stop(cp_wheel_glide *g);
void cp_wheel_glide_settle(cp_wheel_glide *g);
void cp_wheel_glide_notch(cp_wheel_glide *g,float delta,float at,float now,float dt);
float cp_wheel_glide_step(cp_wheel_glide *g,float dt);
bool cp_wheel_glide_advance(cp_wheel_glide *g,cp_ui *u,float *offset,float maximum);
bool cp_wheel_is_notch(float wheel);
bool cp_wheel_should_settle(const cp_ui *u);
float cp_wheel_step_px(cp_ui *u,float viewport,bool horizontal,bool smooth_wheel);
#endif
