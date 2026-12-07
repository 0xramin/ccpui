/* Gesture timing/slop semantics adapted from CPUI app/touch.rs, Apache-2.0. */
#include "c_port_touch.h"
#include <math.h>
static void position(cp_touch *t,cp_input *in,float x,float y){
    in->touch=true;in->touch_id=t->id;in->touch_start_x=t->start_x;in->touch_start_y=t->start_y;
    in->mouse_x=x;in->mouse_y=y;t->last_x=x;t->last_y=y;
}
bool cp_touch_start(cp_touch *t,cp_input *in,uint64_t id,float x,float y,double now,bool grabbed,bool caught){
    if(!t||!in||t->active||!isfinite(x)||!isfinite(y)||!isfinite(now))return false;
    *t=(cp_touch){0};t->id=id;t->start_x=t->last_x=x;t->start_y=t->last_y=y;t->since=now;t->active=true;t->grabbed=grabbed;t->caught=caught;
    position(t,in,x,y);in->touch_started=true;in->touch_caught=caught;in->down=true;
    if(grabbed)in->pressed=true;return true;
}
bool cp_touch_move(cp_touch *t,cp_input *in,uint64_t id,float x,float y){
    if(!t||!in||!t->active||t->id!=id||!isfinite(x)||!isfinite(y))return false;
    float travelled=hypotf(x-t->start_x,y-t->start_y);
    if(!t->dragging&&!t->grabbed&&!t->held&&travelled>8){t->dragging=true;t->shown=false;in->cancel=true;}
    if(t->grabbed&&travelled>8)t->caught=false;
    if(t->dragging){in->touch_scroll_x+=t->last_x-x;in->touch_scroll_y+=t->last_y-y;in->touch_scroll=true;}
    position(t,in,x,y);in->touch_dragging=t->dragging;return true;
}
bool cp_touch_end(cp_touch *t,cp_input *in,uint64_t id,float x,float y,bool cancelled,double now){
    if(!t||!in||!t->active||t->id!=id||!isfinite(x)||!isfinite(y)||!isfinite(now))return false;
    if(!cancelled)cp_touch_move(t,in,id,x,y);else position(t,in,x,y);
    bool tap=!(cancelled||t->dragging||t->held||t->caught);
    if(tap&&!t->grabbed)in->pressed=true;
    in->touch_ended=true;in->touch_cancelled=cancelled;in->touch_caught=t->caught;in->cancel|=!tap;in->released=true;in->down=false;
    t->active=false;t->shown=false;t->tapped_until=tap?now+.1:0;in->touch_visual_pressed=tap;return true;
}
float cp_touch_poll(cp_touch *t,cp_input *in,double now){
    if(!t||!in||!isfinite(now))return INFINITY;double next=INFINITY;
    in->touch_visual_pressed=false;
    if(t->tapped_until>now){in->touch=true;in->touch_visual_pressed=true;next=t->tapped_until-now;}
    else t->tapped_until=0;
    if(!t->active)return (float)next;
    position(t,in,t->last_x,t->last_y);in->touch_dragging=t->dragging;in->touch_caught=t->caught;
    if(t->dragging||t->grabbed||t->held||t->caught)return (float)next;
    double rest=t->since+.1,due=t->since+.5;
    if(now<rest){if(rest-now<next)next=rest-now;}else{t->shown=true;in->touch_visual_pressed=true;}
    if(now<due){if(due-now<next)next=due-now;}
    else{t->held=true;t->shown=false;in->touch_visual_pressed=false;in->touch_long_pressed=true;in->secondary_pressed=true;in->secondary_released=true;in->cancel=true;}
    return (float)next;
}
void cp_touch_cancel(cp_touch *t,cp_input *in,double now){
    if(!t||!in)return;if(t->active)cp_touch_end(t,in,t->id,t->last_x,t->last_y,true,now);
    t->active=false;t->tapped_until=0;t->shown=false;in->touch_visual_pressed=false;
}
