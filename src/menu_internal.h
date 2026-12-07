#ifndef CP_MENU_INTERNAL_H
#define CP_MENU_INTERNAL_H
#include "c_port_widgets.h"
cp_response cp_respond_menu(cp_ui *,uint64_t,cp_rect);
typedef struct {float top,height,width;uint64_t hash;} cp_menu_metric;
typedef struct {cp_menu_metric *rows;size_t capacity,count;float height,width;bool icons;} cp_menu_layout;
cp_menu_item_options cp_menu_entry_options(const cp_menu_entry *);
cp_menu_item_options cp_menu_node_options(const cp_menu_node *);
bool cp_menu_enabled(cp_ui *,bool enabled,uint64_t action);
void cp_menu_layout_dispose(cp_menu_layout *);
bool cp_menu_layout_prepare(cp_ui *,cp_menu_layout *,const void *items,size_t count,bool nodes);
float cp_menu_layout_top(const cp_menu_layout *,size_t index);
size_t cp_menu_layout_first(const cp_menu_layout *,float offset);
cp_response cp_menu_row_control(cp_ui *,uint64_t id,cp_rect,const char *label,bool enabled,bool checked,cp_menu_item_options,bool reserve_icon,bool branch);
#endif
