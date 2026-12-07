#ifndef CP_TEXT_VISUAL_H
#define CP_TEXT_VISUAL_H
#include "c_port.h"
/* Position and the opposite edge of the adjacent Unicode scalar, in the same
 * physical coordinate space. before=true means against the preceding scalar. */
typedef bool (*cp_visual_point)(void *,size_t utf16,bool before,float *x,float *other);
cp_text_position cp_visual_neighbor(const char *utf8,cp_text_position,int direction,bool word,cp_visual_point,void *);
#endif
