#ifndef C_PORT_INTL_H
#define C_PORT_INTL_H
#include "c_port.h"
#ifdef __cplusplus
extern "C" {
#endif
/* Optional dictionary breaking for Thai/Lao/Khmer/Myanmar, backed by Windows
 * ICU. Default is off. ICU dictionary versions may differ from ICU4X in CPUI. */
bool cp_ui_word_break(cp_ui *,bool enabled);
size_t cp_line_break_next_for(cp_ui *,const char *,size_t length,size_t at);
typedef struct {uint64_t hits,misses;size_t entries,bytes;} cp_word_break_stats;
cp_word_break_stats cp_ui_word_break_stats(const cp_ui *);
void cp_word_break_dispose(cp_ui *);
#ifdef __cplusplus
}
#endif
#endif
