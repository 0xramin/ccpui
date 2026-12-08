#ifndef C_PORT_TABLE_H
#define C_PORT_TABLE_H
#include "c_port_widgets.h"
#ifdef __cplusplus
extern "C" {
#endif
/* A bounded bit set; zero-initialize and dispose once. Range endpoints are
 * half-open. Operations return whether selection changed, except resize which
 * reports allocation success. Storage grows to one bit per row. */
typedef struct {uint64_t *words;size_t rows,capacity,count;} cp_row_selection;
bool cp_row_selection_resize(cp_row_selection *,size_t rows);
void cp_row_selection_dispose(cp_row_selection *);
bool cp_row_selection_contains(const cp_row_selection *,size_t row);
bool cp_row_selection_set(cp_row_selection *,size_t row,bool selected);
bool cp_row_selection_range(cp_row_selection *,size_t first,size_t end,bool replace);
bool cp_row_selection_clear(cp_row_selection *);
/* Returns next selected row >= from, or SIZE_MAX. */
size_t cp_row_selection_next(const cp_row_selection *,size_t from);
typedef struct {cp_sort *sort;size_t *selected;cp_row_selection *selection;float *column_widths;size_t width_count;bool striped;float *scroll_x;} cp_table_options;
typedef struct {bool changed,sort_changed,widths_changed;size_t clicked,secondary,activated,hovered;} cp_table_result;
cp_table_options cp_table_default_options(void);
/* SIZE_MAX means no current row in selected/results. Sorting stays in the app.
 * Width overrides <=0 mean automatic; the caller owns width_count floats.
 * Child controls receive input before their containing row. */
cp_table_result cp_table_ex(cp_ui *,uint64_t id,cp_rect,const cp_table_column *,size_t columns,size_t rows,float row_height,float *offset,cp_table_options,cp_cell_callback,void *user);
/* Text cells use the current column's alignment without changing editor/caret
 * alignment inside arbitrary custom cell callbacks. */
void cp_table_text(cp_ui *,cp_rect,const char *,uint32_t color);
#ifdef __cplusplus
}
#endif
#endif
