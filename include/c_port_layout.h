#ifndef C_PORT_LAYOUT_H
#define C_PORT_LAYOUT_H
#include "c_port.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef enum {CP_FIT,CP_GROW,CP_FIXED,CP_PERCENT} cp_sizing_kind;
typedef struct {cp_sizing_kind kind;float value;} cp_sizing;
typedef enum {CP_ROW,CP_COLUMN,CP_STACK} cp_direction;
typedef enum {CP_START,CP_CENTER,CP_END,CP_BETWEEN,CP_STRETCH,CP_BASELINE,CP_AROUND,CP_EVENLY} cp_align;

typedef struct {float left,right,top,bottom;} cp_edges;
typedef enum {CP_IN_FLOW,CP_AT,CP_WINDOW_CENTER,CP_WINDOW_FILL,CP_WINDOW_EDGE,CP_ANCHORED,CP_PIN_RIGHT,CP_PIN_BOTTOM} cp_place_kind;
typedef struct {cp_place_kind kind;cp_rect anchor;cp_side side;cp_align align;float x,y;} cp_place;
typedef struct {
    cp_direction direction;
    cp_sizing width,height;
    float min_width,max_width,min_height,max_height;
    cp_edges padding;
    float gap,gap_x,gap_y;
    cp_align main,cross,align_self,justify_self;
    bool has_align_self,has_justify_self,wrap,clip;
    float column_min,aspect_ratio,layout_priority,offset_x,offset_y;
    unsigned columns,col_span;
    cp_place place;
} cp_box_style;
typedef struct {
    cp_box_style style;
    cp_rect rect,clip;
    float content_w,content_h,min_content,min_w,baseline,scroll;
    uint32_t parent,first,last,next,line;
    bool shrink,frozen;
} cp_box_node;
typedef struct {
    cp_box_node *nodes;
    size_t count,capacity;
    uint32_t stack[128];
    unsigned depth;
    bool failed;
} cp_boxes;
#define CP_BOX_NONE UINT32_MAX
cp_box_style cp_style(cp_direction);
cp_sizing cp_fixed(float);
cp_sizing cp_grow(float);
cp_sizing cp_percent(float);
bool cp_boxes_init(cp_boxes *,size_t reserve);
void cp_boxes_dispose(cp_boxes *);
bool cp_boxes_begin(cp_boxes *,cp_rect bounds);
uint32_t cp_box_open(cp_boxes *,cp_box_style);
bool cp_box_close(cp_boxes *);
uint32_t cp_box_leaf(cp_boxes *,cp_box_style,float width,float height);
/* A shrinkable leaf with an intrinsic minimum width and optional baseline. */
uint32_t cp_box_text(cp_boxes *,cp_box_style,float width,float height,float minimum,float baseline);
bool cp_boxes_widths(cp_boxes *);
bool cp_boxes_finish(cp_boxes *); /* fit heights, distribute, place */
bool cp_boxes_layout(cp_boxes *);
const cp_box_node *cp_box_get(const cp_boxes *,uint32_t);
/* The next stage can update leaf content_h after text wrapping following widths(). */
bool cp_box_content_height(cp_boxes *,uint32_t,float);
cp_boxes *cp_ui_boxes(cp_ui *);
void cp_ui_boxes_dispose(cp_ui *);
bool cp_ui_boxes_begin(cp_ui *,cp_rect bounds);
uint32_t cp_ui_box_open(cp_ui *,cp_box_style);
bool cp_ui_box_close(cp_ui *);
uint32_t cp_ui_box_leaf(cp_ui *,cp_box_style,float width,float height);
uint32_t cp_ui_box_text(cp_ui *,cp_box_style,const char *utf8,float font_size,float line_height);
bool cp_ui_boxes_layout(cp_ui *);
cp_rect cp_ui_box_rect(const cp_ui *,uint32_t);
cp_rect cp_ui_box_clip(const cp_ui *,uint32_t);
#ifdef __cplusplus
}
#endif
#endif
