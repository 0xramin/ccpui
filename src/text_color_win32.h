#ifndef CP_TEXT_COLOR_WIN32_H
#define CP_TEXT_COLOR_WIN32_H
#include "c_port.h"
typedef struct cp_dw_text cp_dw_text;
cp_dw_text *cp_dw_text_create(void);
void cp_dw_text_destroy(cp_dw_text *);
bool cp_dw_text_draw(cp_dw_text *,const cp_font_desc *,cp_canvas *,cp_rect,const char *,float,uint32_t,bool,float *advance);
float cp_dw_text_caret(cp_dw_text *,const cp_font_desc *,cp_canvas *,const char *,size_t,float,bool before);
size_t cp_dw_text_hit(cp_dw_text *,const cp_font_desc *,cp_canvas *,const char *,float,float,bool *before);
bool cp_dw_text_selection(cp_dw_text *,const cp_font_desc *,cp_canvas *,cp_rect,const char *,size_t,size_t,float,uint32_t);
cp_text_cache_stats cp_dw_text_stats(const cp_dw_text *);
cp_text_position cp_dw_text_move(cp_dw_text *,const cp_font_desc *,cp_canvas *,const char *,cp_text_position,int,bool,float);
void cp_dw_text_clear(cp_dw_text *);
bool cp_dw_text_private_family(cp_dw_text *,const char *family);
#endif
