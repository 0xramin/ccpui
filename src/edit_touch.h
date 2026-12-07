#ifndef CP_EDIT_TOUCH_H
#define CP_EDIT_TOUCH_H
#include "c_port.h"
typedef struct {float x,top,bottom;bool visible;} cp_edit_touch_end;
void cp_edit_touch_begin(cp_ui *);
void cp_edit_touch_finish(cp_ui *);
void cp_edit_touch_dispose(cp_ui *);
void cp_edit_touch_open(cp_ui *,uint64_t owner);
void cp_edit_touch_close(cp_ui *,uint64_t owner);
bool cp_edit_touch_drag(cp_ui *,uint64_t owner,unsigned *end,float *x,float *y);
unsigned cp_edit_touch_command(cp_ui *,uint64_t owner);
void cp_edit_touch_write(cp_ui *,uint64_t owner,cp_edit_touch_end first,cp_edit_touch_end last,bool readonly,bool password,bool collapsed);
#endif
