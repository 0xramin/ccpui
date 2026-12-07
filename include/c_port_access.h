#ifndef C_PORT_ACCESS_H
#define C_PORT_ACCESS_H
#include "c_port.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef enum {CP_ACCESS_CUSTOM,CP_ACCESS_TEXT,CP_ACCESS_BUTTON,CP_ACCESS_CHECKBOX,CP_ACCESS_RADIO,CP_ACCESS_SLIDER,CP_ACCESS_EDIT,CP_ACCESS_TAB,CP_ACCESS_TREEITEM,CP_ACCESS_LISTITEM,CP_ACCESS_MENUITEM,CP_ACCESS_GROUP,CP_ACCESS_DIALOG,CP_ACCESS_LINK,CP_ACCESS_LIST,CP_ACCESS_TREE,CP_ACCESS_TABLIST,CP_ACCESS_TABLE,CP_ACCESS_ROW,CP_ACCESS_COLUMNHEADER,CP_ACCESS_PROGRESS,CP_ACCESS_ALERT,CP_ACCESS_TOOLTIP,CP_ACCESS_SPINBUTTON,CP_ACCESS_MENUITEM_CHECKBOX,CP_ACCESS_SWITCH,CP_ACCESS_MENU,CP_ACCESS_MENUBAR} cp_access_role;
enum {CP_ACCESS_DISABLED=1,CP_ACCESS_CHECKED=2,CP_ACCESS_SELECTED=4,CP_ACCESS_EXPANDED=8,CP_ACCESS_COLLAPSED=16,CP_ACCESS_READONLY=32,CP_ACCESS_PASSWORD=64,CP_ACCESS_INVALID=128,CP_ACCESS_REQUIRED=256,CP_ACCESS_SELECTABLE=512,CP_ACCESS_SELECTION_CONTAINER=1024,CP_ACCESS_MULTISELECT=2048,CP_ACCESS_SELECTION_REQUIRED=4096,CP_ACCESS_MIXED=8192,CP_ACCESS_DRAGGABLE=16384};
typedef enum {CP_ACCESS_CURRENT_NONE,CP_ACCESS_CURRENT_TRUE,CP_ACCESS_CURRENT_PAGE,CP_ACCESS_CURRENT_STEP,CP_ACCESS_CURRENT_LOCATION,CP_ACCESS_CURRENT_DATE,CP_ACCESS_CURRENT_TIME} cp_access_current;
typedef enum {CP_ACCESS_SORT_NONE,CP_ACCESS_SORT_ASCENDING,CP_ACCESS_SORT_DESCENDING,CP_ACCESS_SORT_OTHER} cp_access_sort;
typedef enum {CP_ACCESS_LIVE_OFF,CP_ACCESS_LIVE_POLITE,CP_ACCESS_LIVE_ASSERTIVE} cp_access_live;
typedef struct {const char *placeholder,*shortcut;cp_access_current current;cp_access_sort sort;cp_access_live live;double step;} cp_access_details;
typedef struct {uint64_t id,parent;cp_access_role role;cp_rect rect;const char *name,*value;double number,min,max;unsigned flags;const char *description;size_t size_of_set,position_in_set;unsigned level;const char *placeholder,*shortcut;cp_access_current current;cp_access_sort sort;cp_access_live live;double step;} cp_access_node;
/* Explicit names override automatic labels. Nodes are copied into a double
 * buffered snapshot, so screen readers see the last completed UI frame. */
void cp_access_put(cp_ui *,uint64_t id,cp_access_role,cp_rect,const char *name,const char *value,double number,double min,double max,unsigned flags);
void cp_access_put_resolved(cp_ui *,cp_access_node);
void cp_access_label(cp_ui *,cp_rect,const char *);
size_t cp_access_count(const cp_ui *);
bool cp_access_get(const cp_ui *,size_t index,cp_access_node *out);
bool cp_access_find(const cp_ui *,uint64_t id,cp_access_node *out);
/* Internal: previous snapshot, valid after finish until the next begin. */
bool cp_access_previous(const cp_ui *,uint64_t id,cp_access_node *out);
size_t cp_access_build_count(const cp_ui *);
typedef struct {size_t from;uint64_t id,parent;} cp_access_group;
cp_access_group cp_access_group_begin(cp_ui *,uint64_t id,cp_access_role,cp_rect,const char *label,unsigned flags);
void cp_access_group_end(cp_ui *,cp_access_group);
void cp_access_flags(cp_ui *,uint64_t resolved_id,unsigned mask,unsigned value);
void cp_access_set_numeric(cp_ui *,uint64_t resolved_id,cp_access_role,double value,double minimum,double maximum,double step);
void cp_access_set_details(cp_ui *,uint64_t resolved_id,cp_access_details);
void cp_access_set_position(cp_ui *,uint64_t resolved_id,size_t total,size_t position,unsigned level);

uint64_t cp_access_annotate_field(cp_ui *,size_t from,const char *label,const char *description,unsigned flags);
void cp_access_begin(cp_ui *);
void cp_access_finish(cp_ui *);
void cp_access_dispose(cp_ui *);
#ifdef _WIN32
/* Internal native bridge; void pointers avoid Windows types in the C API. */
void *cp_uia_attach(void *hwnd,cp_ui *);
void cp_uia_detach(void *);
intptr_t cp_uia_getobject(void *,uintptr_t wparam,intptr_t lparam);
bool cp_uia_root_request(intptr_t lparam);
void cp_uia_frame(void *);
void cp_uia_input(void *,cp_input *);
size_t cp_uia_attached_windows(void); /* diagnostic: library-owned attachment refs */
#endif
#ifdef __cplusplus
}
#endif
#endif
