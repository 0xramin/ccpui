/* Apache-2.0. Semantic C adaptations of CPUI date/motion/inertia/color/id. */
#ifndef C_PORT_CORE_H
#define C_PORT_CORE_H
#include "c_port.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct {int year,month,day;} cp_date;
bool cp_date_make(int year,int month,int day,cp_date *out);
int cp_date_month_days(int year,int month);
int64_t cp_date_days(cp_date);
cp_date cp_date_from_days(int64_t);
cp_date cp_date_add_days(cp_date,int64_t);
cp_date cp_date_add_months(cp_date,int32_t);
int cp_date_weekday(cp_date); /* Monday=0 */
int64_t cp_date_days_until(cp_date from,cp_date to);
cp_date cp_date_today(void);
bool cp_date_parse(const char *iso,cp_date *out);
void cp_date_format(cp_date,char out[11]);

typedef enum {CP_LINEAR,CP_EASE_IN,CP_EASE_OUT,CP_EASE_IN_OUT,CP_CUBIC_BEZIER} cp_easing_kind;
typedef struct {cp_easing_kind kind;float x1,y1,x2,y2;} cp_easing;
typedef struct {float seconds;cp_easing easing;} cp_motion;
typedef struct {float from,target,elapsed,duration;cp_easing easing;bool active;} cp_transition;
float cp_easing_at(cp_easing,float t);
cp_motion cp_motion_make(float seconds);
void cp_transition_start(cp_transition *,float current,float target,cp_motion);
float cp_transition_step(cp_transition *,float dt);

typedef struct {double time;float total;} cp_drag_sample;
typedef struct {
    uint64_t drag_id,fling_id;
    cp_drag_sample samples[8];
    uint64_t count;
    float total,speed;
} cp_inertia;
void cp_inertia_drag(cp_inertia *,uint64_t id,float delta,double now);
void cp_inertia_release(cp_inertia *,double now);
bool cp_inertia_catch(cp_inertia *);
void cp_inertia_stop(cp_inertia *,uint64_t id);
bool cp_inertia_step(cp_inertia *,float dt,uint64_t *id,float *delta);
typedef struct {float r,g,b,a;} cp_color;
cp_color cp_color_hex(uint32_t rgb);
cp_color cp_color_mix(cp_color,cp_color,float t);
cp_color cp_color_alpha(cp_color,float);
uint32_t cp_color_argb(cp_color);
uint64_t cp_id_u64(uint64_t parent,uint64_t key);
uint64_t cp_id_bytes(uint64_t parent,const void *,size_t);
#ifdef __cplusplus
}
#endif
#endif
