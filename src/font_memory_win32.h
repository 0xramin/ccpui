#ifndef CP_FONT_MEMORY_WIN32_H
#define CP_FONT_MEMORY_WIN32_H
#include "c_port.h"
uint64_t cp_font_memory_generation(void);
bool cp_font_memory_snapshot(cp_font_resource ***items,size_t *count,uint64_t *generation);
void cp_font_memory_retain(cp_font_resource *);
void cp_font_memory_release(cp_font_resource *);
const void *cp_font_memory_data(const cp_font_resource *,size_t *bytes);
#endif
