/* CPUI design tokens and theme transforms adapted to packed C canvas colors. */
#ifndef C_PORT_THEME_H
#define C_PORT_THEME_H
#include "c_port.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef enum {CP_BASE_NEUTRAL,CP_BASE_STONE,CP_BASE_ZINC,CP_BASE_GRAY,CP_BASE_SLATE} cp_base_color;
bool cp_theme_is_dark(cp_theme);
cp_theme cp_theme_base(cp_theme,cp_base_color);
cp_theme cp_theme_accent(cp_theme,uint32_t argb);
cp_theme cp_theme_font_size(cp_theme,float);
cp_theme cp_theme_text_scale(cp_theme,float);
cp_theme cp_theme_radius(cp_theme,float);
cp_theme cp_theme_compact(cp_theme);
cp_theme cp_theme_blend(cp_theme from,cp_theme to,float t);
float cp_theme_text_size(cp_theme,float size);
float cp_theme_taller(cp_theme,float height);
float cp_theme_taller_rows(cp_theme,float height);
float cp_theme_wider(cp_theme,float width);
#ifdef __cplusplus
}
#endif
#endif
