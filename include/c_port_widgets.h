/* Stateful immediate-mode C controls. Caller-owned strings/arrays stay valid
 * for each call. Every interactive control needs a stable nonzero ID. */
#ifndef C_PORT_WIDGETS_H
#define C_PORT_WIDGETS_H
#include "c_port.h"
#include "c_port_core.h"
#include "c_port_action.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef bool (*cp_local_init)(void *data,void *user);
typedef void (*cp_local_drop)(void *data,void *user);
typedef struct {size_t entries,bytes;uint64_t allocations,frees;} cp_state_stats;
/* Stable, max_align_t-aligned storage. init/drop run once per lifetime.
 * Undeclared state expires after two full absent frames. drop must not re-enter
 * the UI/store. A size mismatch or allocation failure returns NULL and sets failed. */
void *cp_local(cp_ui *,uint64_t id,size_t bytes,cp_local_init,cp_local_drop,void *user);
cp_state_stats cp_ui_state_stats(const cp_ui *);
uint64_t cp_ui_id(const cp_ui *,uint64_t key);
bool cp_key_begin(cp_ui *,uint64_t key);
void cp_key_end(cp_ui *);
bool cp_ui_set_enabled(cp_ui *,bool enabled); /* returns previous enabled state */
typedef struct {
    uint64_t id;cp_rect rect;
    bool hovered,pressed,clicked,focused,lost_focus,released;
} cp_response;
cp_response cp_respond(cp_ui *,uint64_t id,cp_rect);
cp_response cp_respond_ex(cp_ui *,uint64_t id,cp_rect,bool tab_stop);
bool cp_hit(cp_ui *,cp_rect);
void cp_control_box(cp_ui *,cp_response,cp_rect);
typedef enum {CP_NEUTRAL,CP_ACCENT,CP_SUCCESS,CP_WARNING,CP_DANGER} cp_tone;
uint32_t cp_tone_color(const cp_ui *,cp_tone);
bool cp_radio(cp_ui *,uint64_t id,cp_rect,const char *,int *selected,int value);
bool cp_switch(cp_ui *,uint64_t id,cp_rect,const char *,bool *);
bool cp_toggle(cp_ui *,uint64_t id,cp_rect,const char *,bool *);
bool cp_range_slider(cp_ui *,uint64_t id,cp_rect,float *low,float *high,float min,float max);
bool cp_number_input(cp_ui *,uint64_t id,cp_rect,double *value,double min,double max,double step);
bool cp_color_picker(cp_ui *,uint64_t id,cp_rect,cp_color *);
bool cp_color_picker_button(cp_ui *,uint64_t id,cp_rect,cp_color *,bool *open,bool alpha);
typedef struct {bool closable;const bool *disabled;} cp_tabs_options;
typedef struct {bool changed;size_t closed;} cp_tabs_result;
cp_tabs_result cp_tabs_ex(cp_ui *,uint64_t id,cp_rect,const char *const *labels,size_t count,size_t *selected,cp_tabs_options);
bool cp_tabs(cp_ui *,uint64_t id,cp_rect,const char *const *labels,size_t count,size_t *selected);
bool cp_toggle_group(cp_ui *,uint64_t id,cp_rect,const char *const *,size_t,bool *selected);
bool cp_collapsible(cp_ui *,uint64_t id,cp_rect header,const char *,bool *open);
bool cp_accordion(cp_ui *,uint64_t id,cp_rect,const char *const *,size_t,int *open_item);
bool cp_accordion_ex(cp_ui *,uint64_t id,cp_rect,const char *const *labels,const char *const *bodies,size_t,int *open_item);
void cp_badge(cp_ui *,cp_rect,const char *,cp_tone);
void cp_alert(cp_ui *,cp_rect,const char *title,const char *body,cp_tone);
void cp_kbd(cp_ui *,cp_rect,const char *);
cp_size cp_text_size(cp_ui *,const char *utf8,float font_size,int weight);
cp_size cp_badge_size(cp_ui *,const char *label);
cp_size cp_kbd_size(cp_ui *,const char *label);
cp_size cp_switch_size(cp_ui *,const char *label);
cp_size cp_checkbox_size(cp_ui *,const char *label);
cp_size cp_radio_size(cp_ui *,const char *label);
cp_size cp_color_picker_size(cp_ui *,bool alpha);
void cp_empty(cp_ui *,cp_rect,const char *title,const char *description);
void cp_spinner(cp_ui *,cp_rect,cp_tone);
void cp_skeleton(cp_ui *,cp_rect);
void cp_separator(cp_ui *,cp_rect);
void cp_vertical_separator(cp_ui *,cp_rect);
bool cp_sidebar_item(cp_ui *,uint64_t id,cp_rect,const char *,bool selected);
void cp_avatar(cp_ui *,cp_rect,const char *initials,uint32_t background);
typedef bool (*cp_date_disabled_fn)(cp_date date,void *user);
typedef struct {
    bool has_min,has_max;cp_date min,max;
    uint8_t disabled_weekdays;
    const cp_date *disabled_dates;size_t disabled_date_count;
    cp_date_disabled_fn is_disabled;void *disabled_user;
} cp_calendar_options;
bool cp_calendar(cp_ui *,uint64_t id,cp_rect,cp_date *visible_month,cp_date *selected);
bool cp_calendar_ex(cp_ui *,uint64_t id,cp_rect,cp_date *visible_month,cp_date *selected,cp_calendar_options);
bool cp_calendar_range(cp_ui *,uint64_t id,cp_rect,cp_date *visible_month,cp_date *start,cp_date *end,bool *choosing_end);
bool cp_calendar_range_ex(cp_ui *,uint64_t id,cp_rect,cp_date *visible_month,cp_date *start,cp_date *end,bool *choosing_end,cp_calendar_options);

typedef struct {cp_irect previous_clip;float offset;bool open;void *cache_token;cp_rect bar_rect;uint32_t bar_color;float bar_radius;bool draw_bar;} cp_scroll_token;
typedef struct {bool horizontal,sticky,hide_bar,smooth_wheel,gutter,overlay_bar;} cp_scroll_options;
cp_scroll_token cp_scroll_begin_ex(cp_ui *,uint64_t id,cp_rect,float content_extent,float *offset,cp_scroll_options);
bool cp_scroll_at_end(cp_ui *,uint64_t id);
void cp_scroll_to_end(cp_ui *,uint64_t id);
void cp_scroll_reveal(cp_ui *,uint64_t id,float from,float to);
cp_scroll_token cp_scroll_begin(cp_ui *,uint64_t id,cp_rect,float content_height,float *offset);
void cp_scroll_end(cp_ui *,cp_scroll_token);
typedef void (*cp_row_callback)(cp_ui *,size_t index,cp_rect,void *user);
void cp_virtual_list(cp_ui *,uint64_t id,cp_rect,size_t count,float row_height,float *offset,cp_row_callback,void *user);
typedef enum {CP_SORT_NONE,CP_SORT_ASCENDING,CP_SORT_DESCENDING} cp_sort_direction;
typedef struct {size_t column;cp_sort_direction direction;} cp_sort;
typedef enum {CP_CELL_START,CP_CELL_CENTER,CP_CELL_END} cp_cell_align;
typedef struct {const char *label;float width;bool sortable,resizable;cp_cell_align align;float min_width,max_width;} cp_table_column;
typedef void (*cp_cell_callback)(cp_ui *,size_t row,size_t column,cp_rect,void *user);
bool cp_table(cp_ui *,uint64_t id,cp_rect,const cp_table_column *,size_t columns,size_t rows,float row_height,float *offset,cp_sort *,cp_cell_callback,void *user);
typedef struct {uint64_t key;const char *label;unsigned depth;bool branch,open,selected;const char *icon;} cp_tree_item;
bool cp_tree(cp_ui *,uint64_t id,cp_rect,cp_tree_item *,size_t,float row_height,float *offset);

/* Popups must be declared after underlying content. Their children are clipped
 * to rect and restore the prior clip/scope on end. Modal state is retained by ID. */
typedef struct {cp_irect previous_clip;uint64_t previous_scope;bool open;} cp_popup_token;
cp_popup_token cp_popup_begin(cp_ui *,uint64_t id,cp_rect,bool *open,bool modal);
void cp_popup_end(cp_ui *,cp_popup_token);
typedef struct {const bool *disabled;} cp_option_list_options;
bool cp_select_ex(cp_ui *,uint64_t id,cp_rect,const char *const *,size_t,size_t *selected,bool *open,cp_option_list_options);
bool cp_select(cp_ui *,uint64_t id,cp_rect,const char *const *,size_t,size_t *selected,bool *open);
bool cp_combobox_ex(cp_ui *,uint64_t id,cp_rect,const char *const *,size_t,size_t *selected,bool *open,char *query,size_t capacity,cp_option_list_options);
bool cp_combobox(cp_ui *,uint64_t id,cp_rect,const char *const *,size_t,size_t *selected,bool *open,char *query,size_t capacity);
bool cp_date_picker_ex(cp_ui *,uint64_t id,cp_rect,cp_date *,bool *open,cp_calendar_options);
bool cp_date_picker(cp_ui *,uint64_t id,cp_rect,cp_date *,bool *open);
bool cp_dialog(cp_ui *,uint64_t id,cp_rect,const char *title,bool *open,cp_row_callback body,void *user);
typedef struct {cp_popup_token popup;cp_rect panel,body;} cp_panel_token;
cp_panel_token cp_sheet_begin(cp_ui *,uint64_t id,cp_side,float size,const char *title,bool *open);
cp_panel_token cp_drawer_begin(cp_ui *,uint64_t id,float width,float height,const char *title,bool *open);
void cp_panel_end(cp_ui *,cp_panel_token);
typedef enum {CP_ALERT_NONE,CP_ALERT_CANCELLED,CP_ALERT_CONFIRMED} cp_alert_result;
cp_alert_result cp_alert_dialog(cp_ui *,uint64_t id,const char *title,const char *description,const char *cancel,const char *confirm,bool danger,bool *open);
bool cp_date_range_picker_ex(cp_ui *,uint64_t id,cp_rect,cp_date *start,cp_date *end,bool *open,cp_calendar_options);
bool cp_date_range_picker(cp_ui *,uint64_t id,cp_rect,cp_date *start,cp_date *end,bool *open);
void cp_avatar_group(cp_ui *,cp_rect,const char *const *initials,const uint32_t *backgrounds,size_t count,size_t limit);
/* icon is an original icon name; description adds a quieter second line.
 * shortcut displays a key only. action uses its first bound key when shortcut
 * is absent, follows action enabled state and triggers it when chosen. */
typedef struct {const char *icon,*description;cp_shortcut shortcut;bool danger;uint64_t action;bool toggle;} cp_menu_item_options;
bool cp_menu_item(cp_ui *,uint64_t id,cp_rect,const char *,bool enabled,bool checked);
bool cp_menu_item_ex(cp_ui *,uint64_t id,cp_rect,const char *,bool enabled,bool checked,cp_menu_item_options);
/* toggle marks a checkable item: activation reports its index/key and keeps
 * the menu open. keep_open also permits non-toggle commands to remain open.
 * checked alone retains its legacy display-marker/close-on-choice behavior. */
typedef struct {const char *label;bool enabled,checked,separator;bool toggle,keep_open;const char *icon,*description;cp_shortcut shortcut;bool danger;uint64_t action;} cp_menu_entry;
int cp_dropdown_menu(cp_ui *,uint64_t id,cp_rect anchor,const cp_menu_entry *,size_t,bool *open);
int cp_context_menu(cp_ui *,uint64_t id,cp_rect,const cp_menu_entry *,size_t,bool *open);
typedef struct cp_menu_node cp_menu_node;
struct cp_menu_node {const char *label;bool enabled,checked,separator;uint64_t key;const cp_menu_node *children;size_t count;bool toggle,keep_open;const char *icon,*description;cp_shortcut shortcut;bool danger;uint64_t action;};
/* Declare after underlying content. Returns the chosen leaf's application key.
 * Children stay valid during this call; up to 16 nested panels are supported. */
uint64_t cp_menu_bar(cp_ui *,uint64_t id,cp_rect,const cp_menu_node *,size_t);
void cp_tooltip(cp_ui *,uint64_t id,cp_rect anchor,const char *,float delay);
typedef struct {bool size_second;float min_size,max_size,min_rest;} cp_resizable_options;
bool cp_resizable_ex(cp_ui *,uint64_t id,cp_rect,bool horizontal,float *size,cp_resizable_options,cp_rect *first,cp_rect *second);
bool cp_resizable(cp_ui *,uint64_t id,cp_rect,bool horizontal,float *fraction,float minimum,float maximum,cp_rect *first,cp_rect *second);
typedef struct {const char *message;cp_tone tone;double expires;} cp_toast;
typedef struct {cp_toast items[16];size_t count;} cp_toasts;
bool cp_toast_push(cp_toasts *,const char *,cp_tone,double now,double seconds);
void cp_toast_draw(cp_ui *,cp_toasts *,cp_rect viewport);
void cp_toasts_dispose(cp_toasts *);
typedef const char *(*cp_validator)(const char *value,void *user);
bool cp_field(cp_ui *,uint64_t id,cp_rect,const char *label,char *,size_t,cp_validator,void *user);
typedef bool (*cp_field_control)(cp_ui *,cp_rect control,void *user);
typedef struct {
    uint64_t id;const char *label,*description,*error;
    bool required,no_error_frame;float control_height;
    cp_field_control control;void *user;
} cp_field_desc;
typedef struct {bool changed;size_t invalid_fields;uint64_t first_invalid;float height,label_width;} cp_form_result;
/* Fields use stable scopes. A form right-aligns all labels in one measured
 * column. Standalone field_render stacks the label above its control. */
cp_form_result cp_form(cp_ui *,uint64_t id,cp_rect,const cp_field_desc *,size_t count);
cp_form_result cp_field_render(cp_ui *,uint64_t id,cp_rect,const cp_field_desc *);
typedef struct {const char *label;const char *icon;const char *badge;} cp_segment_item;
bool cp_segmented(cp_ui *,uint64_t id,cp_rect,const cp_segment_item *,size_t count,size_t *selected);
typedef struct {cp_popup_token popup;cp_rect card;} cp_hover_card_token;
cp_hover_card_token cp_hover_card_begin(cp_ui *,uint64_t id,cp_rect trigger,float width,float height,float open_delay,float close_delay);
void cp_hover_card_end(cp_ui *,cp_hover_card_token);
typedef struct {bool moved;size_t from,to;bool dragging;size_t drag_index;} cp_reorder_result;
typedef struct {float gap;} cp_reorder_options;
cp_reorder_result cp_reorderable(cp_ui *,uint64_t id,cp_rect,size_t count,float row_height,float *offset,cp_row_callback,void *user);
cp_reorder_result cp_reorderable_ex(cp_ui *,uint64_t id,cp_rect,size_t count,float row_height,float *offset,cp_reorder_options,cp_row_callback,void *user);
/* Internal frame maintenance, called by cp_ui_begin/end/dispose. */
void cp_state_prune(cp_ui *);
void cp_state_dispose(cp_ui *);
#ifdef __cplusplus
}
#endif
#endif
