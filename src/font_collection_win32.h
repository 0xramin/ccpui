#ifndef CP_FONT_COLLECTION_WIN32_H
#define CP_FONT_COLLECTION_WIN32_H
#include "c_port.h"
#include "dwrite_abi.h"
typedef struct cp_dw_fonts cp_dw_fonts;
bool cp_dw_fonts_create(dw_factory *,cp_dw_fonts **out,uint64_t *generation);
void cp_dw_fonts_destroy(cp_dw_fonts *);
void *cp_dw_fonts_family(cp_dw_fonts *,const WCHAR *);
#endif
