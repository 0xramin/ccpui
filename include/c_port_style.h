#ifndef C_PORT_STYLE_H
#define C_PORT_STYLE_H
#include "c_port_widgets.h"
#ifdef __cplusplus
extern "C" {
#endif
/* Starts at the target on first use; subsequent target changes start at the
 * currently shown value. Theme motion=0 disables these transitions. */
float cp_animate_value(cp_ui *,uint64_t id,float target,cp_motion);
float cp_animate_length(cp_ui *,uint64_t id,float target,float duration_factor);
void cp_repaint_after(cp_ui *,float seconds);
/* Scoped theme/font/locale/enabled/invalid settings. Pop in reverse order,
 * during the same frame. Rendered children and their state remain intact. */
typedef struct {cp_theme theme;cp_font_desc font;cp_locale locale;bool disabled,invalid;uint64_t frame,translation_revision;} cp_style_token;
cp_style_token cp_style_push(const cp_ui *);
bool cp_style_pop(cp_ui *,cp_style_token);
/* Animates colors; sizing takes the target immediately, like Theme::blend. */
cp_theme cp_animate_theme(cp_ui *,uint64_t id,cp_theme target,float seconds);
typedef enum {CP_BUTTON_SECONDARY,CP_BUTTON_PRIMARY,CP_BUTTON_OUTLINE,CP_BUTTON_GHOST,CP_BUTTON_DANGER,CP_BUTTON_LINK} cp_button_variant;
typedef enum {CP_SIZE_MEDIUM,CP_SIZE_SMALL,CP_SIZE_LARGE} cp_control_size;
typedef struct {cp_button_variant variant;cp_control_size size;const char *icon,*icon_end;bool icon_only,loading,disabled;} cp_button_options;
float cp_control_height(cp_theme,cp_control_size);
bool cp_button_ex(cp_ui *,uint64_t id,cp_rect,const char *,cp_button_options);
cp_size cp_button_size(cp_ui *,const char *,cp_button_options);
#ifdef __cplusplus
}
#endif
#endif
