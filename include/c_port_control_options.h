#ifndef C_PORT_CONTROL_OPTIONS_H
#define C_PORT_CONTROL_OPTIONS_H
#include "c_port_style.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct {bool indeterminate,disabled;} cp_checkbox_options;
bool cp_checkbox_ex(cp_ui *,uint64_t id,cp_rect,const char *,bool *,cp_checkbox_options);
typedef struct {double step;bool integer,disabled;const char *label;} cp_slider_options;
/* Reversed/NaN bounds normalize like CPUI. Values are written only after input;
 * an idle out-of-range value or NaN is kept. Invalid/nonpositive step is absent. */
bool cp_slider_ex(cp_ui *,uint64_t id,cp_rect,double *,double minimum,double maximum,cp_slider_options);
bool cp_range_slider_ex(cp_ui *,uint64_t id,cp_rect,double *low,double *high,double minimum,double maximum,cp_slider_options);
/* Adjacent integers above 2^53 never round-trip through double. step=0 means 1. */
bool cp_slider_i64(cp_ui *,uint64_t id,cp_rect,int64_t *,int64_t minimum,int64_t maximum,uint64_t step,cp_slider_options);
bool cp_slider_u64(cp_ui *,uint64_t id,cp_rect,uint64_t *,uint64_t minimum,uint64_t maximum,uint64_t step,cp_slider_options);
/* Two independently focusable integer thumbs; no value round-trip through double. */
bool cp_range_slider_i64(cp_ui *,uint64_t id,cp_rect,int64_t *low,int64_t *high,int64_t minimum,int64_t maximum,uint64_t step,cp_slider_options);
bool cp_range_slider_u64(cp_ui *,uint64_t id,cp_rect,uint64_t *low,uint64_t *high,uint64_t minimum,uint64_t maximum,uint64_t step,cp_slider_options);
/* Pure value conversion helpers; fraction is clamped to 0..1. */
double cp_slider_value_at(double minimum,double maximum,double step,bool integer,double fraction);
int64_t cp_slider_i64_value_at(int64_t minimum,int64_t maximum,uint64_t step,double fraction);
uint64_t cp_slider_u64_value_at(uint64_t minimum,uint64_t maximum,uint64_t step,double fraction);
typedef enum {CP_STEPPERS_END,CP_STEPPERS_START,CP_STEPPERS_AROUND} cp_stepper_placement;
typedef struct {double step;unsigned decimals;bool has_decimals,disabled;cp_control_size size;cp_stepper_placement steppers;const char *label;} cp_number_options;
bool cp_number_input_ex(cp_ui *,uint64_t id,cp_rect,double *,double minimum,double maximum,cp_number_options);
bool cp_number_input_i64(cp_ui *,uint64_t id,cp_rect,int64_t *,int64_t minimum,int64_t maximum,uint64_t step,cp_number_options);
bool cp_number_input_u64(cp_ui *,uint64_t id,cp_rect,uint64_t *,uint64_t minimum,uint64_t maximum,uint64_t step,cp_number_options);
typedef struct {bool outline,disabled,icon_only;const char *icon;cp_control_size size;} cp_toggle_options;
bool cp_toggle_ex(cp_ui *,uint64_t id,cp_rect,const char *,bool *,cp_toggle_options);
cp_size cp_toggle_size(cp_ui *,const char *,cp_toggle_options);
void cp_progress_ex(cp_ui *,uint64_t id,cp_rect,double fraction,const char *label);
#ifdef __cplusplus
}
#endif
#endif
