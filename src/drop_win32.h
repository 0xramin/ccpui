#ifndef CP_DROP_WIN32_H
#define CP_DROP_WIN32_H
#include "c_port.h"
typedef struct cp_drop_store cp_drop_store;
bool cp_drop_push(cp_drop_store **,void *hdrop);
void cp_drop_begin(cp_drop_store *,cp_input *);
bool cp_drop_pending(const cp_drop_store *);
void cp_drop_dispose(cp_drop_store *);
#endif
