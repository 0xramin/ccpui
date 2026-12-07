#ifndef C_PORT_RICH_H
#define C_PORT_RICH_H
#include "c_port.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef enum {CP_RICH_TEXT,CP_RICH_CODE,CP_RICH_LINK,CP_RICH_TAG} cp_rich_kind;
enum {CP_RICH_BOLD=1,CP_RICH_ITALIC=2,CP_RICH_UNDERLINE=4,CP_RICH_STRIKE=8,CP_RICH_MUTED=16};
/* color=0 inherits theme; interactive links/tags use a nonzero application key. */
typedef struct {const char *text;cp_rich_kind kind;unsigned flags;uint32_t color;uint64_t key;
    int font_weight; /* 0 inherits; 1..1000 selects a weight. */
    bool mono; /* Monospaced without adding a code background. */
    uint32_t background;bool has_background,has_color; /* Presence permits transparent zero. */
} cp_rich_run;
typedef enum {CP_TEXT_START,CP_TEXT_CENTER,CP_TEXT_END} cp_text_align;
typedef struct {bool wrap,selectable;float size,line_height;size_t line_clamp;cp_text_align align;
    bool truncate; /* One line with ellipsis; line_clamp also adds an ellipsis. */
    uint32_t color;bool has_color; /* Paragraph color; zero without presence inherits. */
} cp_rich_options;
typedef struct {uint64_t clicked_key;size_t lines;float height,width;bool selection_changed;} cp_rich_result;
cp_rich_result cp_rich_text(cp_ui *,uint64_t id,cp_rect,const cp_rich_run *,size_t,cp_rich_options);
/* Selection is logical UTF-8 plain text across all runs. Returns required bytes
 * including NUL and writes only when capacity fits. No clipboard write occurs. */
size_t cp_rich_selection(cp_ui *,uint64_t id,char *out,size_t capacity);
#ifdef __cplusplus
}
#endif
#endif
