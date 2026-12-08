#ifndef CP_TOUCHPAD_WIN32_H
#define CP_TOUCHPAD_WIN32_H
#include <stdbool.h>
#include <stdint.h>
typedef struct cp_touchpad cp_touchpad;
typedef struct {
    float pan_x,pan_y;
    float zoom;
    bool began;
} cp_touchpad_motion;
typedef struct {
    float from_scale,from_x,from_y;
    int gesture; /* 0=none, 1=pan, 2=pinch */
    cp_touchpad_motion motion;
    bool away;
} cp_touchpad_tracker;
void cp_touchpad_tracker_init(cp_touchpad_tracker *t);
void cp_touchpad_tracker_begin(cp_touchpad_tracker *t);
void cp_touchpad_tracker_content(cp_touchpad_tracker *t,float scale,float x,float y);
bool cp_touchpad_tracker_end(cp_touchpad_tracker *t);
bool cp_touchpad_tracker_take(cp_touchpad_tracker *t,cp_touchpad_motion *out);
typedef void (*cp_touchpad_wake_fn)(void *user);
cp_touchpad *cp_touchpad_attach(void *hwnd,cp_touchpad_wake_fn wake,void *wake_user);
void cp_touchpad_destroy(cp_touchpad *tp);
bool cp_touchpad_contact(cp_touchpad *tp,uint32_t pointer_id);
bool cp_touchpad_running(const cp_touchpad *tp);
bool cp_touchpad_poll(cp_touchpad *tp,cp_touchpad_motion *out);
#endif
