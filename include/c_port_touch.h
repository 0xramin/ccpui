#ifndef C_PORT_TOUCH_H
#define C_PORT_TOUCH_H
#include "c_port.h"
#ifdef __cplusplus
extern "C" {
#endif
/* First-finger recognizer. Zero initialize. Coordinates are logical pixels and
 * time is monotonic seconds. A normal tap presses only on lift, so starting a
 * scroll over an input does not focus or click it. Drag-grabbing controls pass
 * grabbed=true and receive their press on touch down. */
typedef struct {
    uint64_t id;
    float start_x,start_y,last_x,last_y;
    double since,tapped_until;
    bool active,dragging,grabbed,held,caught,shown;
} cp_touch;
bool cp_touch_start(cp_touch *,cp_input *,uint64_t id,float x,float y,double now,bool grabbed,bool caught_fling);
bool cp_touch_move(cp_touch *,cp_input *,uint64_t id,float x,float y);
bool cp_touch_end(cp_touch *,cp_input *,uint64_t id,float x,float y,bool cancelled,double now);
/* Writes resting/long-press feedback and returns seconds until its next change,
 * or INFINITY when no timer is needed. It never advances an application's time. */
float cp_touch_poll(cp_touch *,cp_input *,double now);
void cp_touch_cancel(cp_touch *,cp_input *,double now);
/* Stops the current UI scroll fling; use the return value as caught_fling when
 * feeding an offscreen/custom native adapter. Windows does this automatically. */
bool cp_scroll_touch_catch(cp_ui *);
void cp_scroll_prepare(cp_ui *); /* internal frame-start hook */
#ifdef __cplusplus
}
#endif
#endif
