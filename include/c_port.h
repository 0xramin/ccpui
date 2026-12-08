/* Experimental C port of parts of CPUI. Apache-2.0; see LICENSE and NOTICE.
 * This is a new C API, not an ABI-compatible CPUI implementation.
 * Colors are straight-alpha 0xAARRGGBB; destination surfaces are opaque.
 * Rectangles/points are logical pixels. The surface scale maps to physical pixels.
 * All objects and callbacks are confined to their creating thread.
 */
#ifndef C_PORT_H
#define C_PORT_H
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include "c_port_locale.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct { float x,y,w,h; } cp_rect;
typedef struct { float w,h; } cp_size;
typedef struct { float x,y; } cp_point;
typedef struct { int x0,y0,x1,y1; } cp_irect;
typedef enum {CP_SIDE_LEFT,CP_SIDE_RIGHT,CP_SIDE_TOP,CP_SIDE_BOTTOM} cp_side;
typedef struct {
    uint32_t *pixels;
    int width,height,stride;
    float scale;
    cp_irect clip;
    void *recorder; /* internal optional retained-command scene */
    int origin_x, origin_y;
} cp_canvas;
/* Caller owns pixels; stride is in uint32_t units. Invalid input returns false. */
bool cp_canvas_init(cp_canvas *,uint32_t *,int width,int height,int stride,float scale);
void cp_clear(cp_canvas *,uint32_t color);
cp_irect cp_clip_push(cp_canvas *,cp_rect);
void cp_clip_pop(cp_canvas *,cp_irect previous);
void cp_fill_rect(cp_canvas *,cp_rect,uint32_t);
/* Radii order: top-left, top-right, bottom-right, bottom-left. */
void cp_round_rect(cp_canvas *,cp_rect,const float radii[4],uint32_t);
void cp_rounded(cp_canvas *,cp_rect,float radius,uint32_t);
void cp_line(cp_canvas *,cp_point,cp_point,float width,uint32_t);
void cp_circle(cp_canvas *,cp_point,float radius,uint32_t);
/* RGBA8 bytes, positive dimensions/stride; nearest-neighbor scaling. */
void cp_image(cp_canvas *,cp_rect,const uint8_t *,int w,int h,int stride,float opacity);

enum {CP_MOD_CTRL=1,CP_MOD_ALT=2,CP_MOD_SHIFT=4,CP_MOD_CMD=8};
enum {CP_KEY_BACKSPACE=0x110000,CP_KEY_DELETE,CP_KEY_LEFT,CP_KEY_RIGHT,CP_KEY_UP,CP_KEY_DOWN,CP_KEY_HOME,CP_KEY_END,CP_KEY_ENTER,CP_KEY_TAB,CP_KEY_SPACE,CP_KEY_ESCAPE,CP_KEY_PAGEUP,CP_KEY_PAGEDOWN,CP_KEY_F1,CP_KEY_F2,CP_KEY_F3,CP_KEY_F4,CP_KEY_F5,CP_KEY_F6,CP_KEY_F7,CP_KEY_F8,CP_KEY_F9,CP_KEY_F10,CP_KEY_F11,CP_KEY_F12};
typedef struct {uint32_t key,mods;bool repeat;} cp_key_event;
typedef struct {
    float mouse_x,mouse_y,wheel,wheel_x;
    bool secondary_down,secondary_pressed,secondary_released;unsigned clicks;
    bool down,pressed,released,tab,shift,activate,backspace,delete_key,left,right,home,end;
    bool up,down_key,escape,ctrl,select_all,copy,cut,paste,undo,redo;
    bool enter,composition_active,cancel,alt,cmd,key_overflow;
    cp_key_event keys[32];size_t key_count;
    char text[256]; /* UTF-8 committed input only. */
    char composition[256];
    uint64_t access_invoke,access_focus,access_setvalue,access_expand;
    bool access_expanded;
    double access_number;
    char access_text[1024];
    /* Touch scroll deltas are logical content pixels, unlike wheel notches.
     * touch is also true for tap release and its short pressed feedback. */
    bool touch,touch_started,touch_ended,touch_cancelled,touch_scroll,touch_dragging,touch_long_pressed,touch_visual_pressed,touch_caught;
    uint64_t touch_id;
    float touch_start_x,touch_start_y,touch_scroll_x,touch_scroll_y;
    bool access_numeric,access_toggle; /* access_setvalue carries access_number; access_toggle requests multi-select toggle. */
    /* Native dropped-file UTF-8 paths, borrowed until the next UI frame. */
    const char *const *dropped;size_t dropped_count;
    float pinch;
    float wheel_time;
    float scroll_px_x,scroll_px_y;
    bool middle_down,middle_pressed,middle_released;
} cp_input;
typedef struct cp_window cp_window;
/* UTF-8 text backend. Return width in logical pixels; draw inside canvas clip. */
typedef float (*cp_text_backend)(void *user,cp_canvas *,cp_rect,const char *,float size,uint32_t color,bool draw);
typedef float (*cp_text_caret_backend)(void *user,cp_canvas *,const char *,size_t byte,float size);
typedef size_t (*cp_text_hit_backend)(void *user,cp_canvas *,const char *,float x,float size);
/* A bidi boundary can have two visible caret positions. */
typedef struct {size_t byte;bool before;} cp_text_position;
typedef float (*cp_text_caret_side_backend)(void *,cp_canvas *,const char *,cp_text_position,float);
typedef cp_text_position (*cp_text_hit_side_backend)(void *,cp_canvas *,const char *,float,float);
typedef cp_text_position (*cp_text_move_side_backend)(void *,cp_canvas *,const char *,cp_text_position,int,bool,float);
typedef size_t (*cp_text_move_backend)(void *user,cp_canvas *,const char *,size_t byte,int direction,bool word,float size);
typedef void (*cp_text_selection_backend)(void *user,cp_canvas *,cp_rect,const char *,size_t from,size_t to,float size,uint32_t color);
typedef enum {CP_CURSOR_ARROW,CP_CURSOR_POINTER,CP_CURSOR_TEXT,CP_CURSOR_RESIZE_H,CP_CURSOR_RESIZE_V,CP_CURSOR_MOVE,CP_CURSOR_NOT_ALLOWED,CP_CURSOR_CROSSHAIR,CP_CURSOR_WAIT,CP_CURSOR_GRAB,CP_CURSOR_GRABBING} cp_cursor;
typedef struct {char family[128];int weight;bool italic;} cp_font_desc;
typedef bool (*cp_font_backend)(void *user,const cp_font_desc *);
typedef struct {
    uint32_t background,surface,hover,accent,text,muted,border;
    float font_size,radius,padding,gap;
    uint32_t border_strong;
    uint32_t accent_hover;
    uint32_t accent_active;
    uint32_t accent_foreground;
    uint32_t secondary;
    uint32_t secondary_foreground;
    uint32_t danger;
    uint32_t danger_hover;
    uint32_t danger_active;
    uint32_t danger_foreground;
    uint32_t success;
    uint32_t success_foreground;
    uint32_t warning;
    uint32_t warning_foreground;
    uint32_t ring;
    uint32_t shadow;
    uint32_t scrim;
    uint32_t tooltip;
    uint32_t tooltip_foreground;
    uint32_t selection;
    float font_size_sm;
    float font_size_heading;
    float font_size_title;
    float text_scale;
    float radius_sm;
    float radius_lg;
    float control_height_sm;
    float control_height;
    float control_height_lg;
    float row_height;
    float spacing;
    float motion;
    float disabled_opacity;
} cp_theme;
typedef struct {
    cp_rect bounds;
    float cursor,gap;
    bool horizontal;
    cp_irect previous_clip;
} cp_layout;
typedef struct {
    cp_canvas *canvas;
    cp_input input;
    cp_theme theme;
    cp_text_backend text_backend;
    void *text_user;
    uint64_t active,focus,last_focus,first_focus,previous_focus,last_item;
    bool focus_next,input_used;
    uint64_t caret_id;
    size_t caret;
    cp_layout layouts[32];
    int depth;
    float time,dt;
    void *state_store;
    uint64_t frame,scope,scope_stack[32],modal_id,popup_scope;
    unsigned scope_depth;
    bool disabled,failed,repaint,focus_seen,modal_seen,focus_visible,focus_claimed;
    float wake_after;
    cp_text_caret_backend text_caret;
    cp_text_hit_backend text_hit;
    cp_text_selection_backend text_selection;
    cp_text_move_backend text_move;uint64_t text_revision;
    cp_text_caret_side_backend text_caret_side;cp_text_hit_side_backend text_hit_side;cp_text_move_side_backend text_move_side;
    cp_locale locale;
    unsigned table_alignment;
    cp_font_desc font;cp_font_backend font_backend;cp_cursor cursor;
    cp_rect ime_rect;
    bool ime_active,invalid;
    bool word_break;void *word_break_store;
    void *translations;uint64_t translation_revision;
    bool transparent_background; /* native alpha windows: composite the theme background */
    void *access_store,*native_window,*native_access,*action_store,*scroll_store;
    const void *keymap;
    void *touch_edit_store;
    void *boxes_store;
    uint64_t focused_prev,focused_this,blur_this,blur_next;
} cp_ui;
cp_theme cp_dark_theme(void);
cp_theme cp_light_theme(void);
void cp_ui_init(cp_ui *,cp_text_backend,void *text_user);
void cp_ui_dispose(cp_ui *);
/* Copies locale descriptors; custom strings remain borrowed and must outlive use. */
bool cp_set_locale(cp_ui *,const cp_locale *);
void cp_ui_begin(cp_ui *,cp_canvas *,const cp_input *,float time,float dt);
void cp_ui_end(cp_ui *);
void cp_ui_clear_focus(cp_ui *);
/* Overflow of 32 layout levels returns false and does not change the stack. */
bool cp_layout_begin(cp_ui *,cp_rect,bool horizontal,float gap,bool clip);
void cp_layout_end(cp_ui *);
cp_rect cp_next(cp_ui *,float extent);
void cp_label(cp_ui *,cp_rect,const char *,uint32_t color);
/* Changes subsequent text calls; family NULL/empty selects Segoe UI. Custom
 * text backends may implement font_backend to honor family/weight/italic. */
bool cp_set_font(cp_ui *,const char *family,int weight,bool italic);
void cp_set_cursor(cp_ui *,cp_cursor);
bool cp_button(cp_ui *,uint64_t id,cp_rect,const char *);
bool cp_checkbox(cp_ui *,uint64_t id,cp_rect,const char *,bool *);
bool cp_slider(cp_ui *,uint64_t id,cp_rect,float *value,float min,float max);
bool cp_text_input(cp_ui *,uint64_t id,cp_rect,char *utf8,size_t capacity);
void cp_progress(cp_ui *,cp_rect,float fraction);
/* Deterministic exponential easing; caller retains the value. */
float cp_animate(float current,float target,float rate,float dt);

#ifdef _WIN32
typedef void (*cp_frame_callback)(cp_ui *,void *user);
typedef struct {
    const char *title;
    int width,height; /* initial client size in logical pixels */
    bool animated;
    cp_frame_callback frame;
    void *user;
} cp_window_desc;
/* Blocks in the Win32 event loop. 0 on normal close; nonzero on failure.
 * No Rust, C++ or GPU API. Win32/GDI/Uniscribe/IMM32 are OS dependencies.
 */
int cp_run(const cp_window_desc *);
/* Multiple windows share the creating thread's event loop. Open/destroy and all
 * UI operations stay on that thread; only cp_wake is cross-thread safe. Closing
 * a window leaves its C object alive until destroy. Destroy each object once,
 * outside its frame callback; use close inside callbacks. */
cp_window *cp_window_open(const cp_window_desc *);
typedef struct {
    bool decorated,resizable,topmost,click_through;
    int min_width,min_height,max_width,max_height; /* logical client size; max 0 = 8192 */
    bool transparent,unfocused,skip_taskbar,hidden,fullscreen,has_position;
    float x,y; /* optional initial logical position */
    cp_window *parent;
    bool centered;
} cp_window_options;
cp_window_options cp_window_default_options(void);
cp_window *cp_window_open_ex(const cp_window_desc *,const cp_window_options *);
void cp_window_destroy(cp_window *);
bool cp_window_alive(const cp_window *);
void cp_window_close(cp_window *);
/* Processes one message: 1=continue/no pending message; 0=WM_QUIT; -1=error. */
int cp_windows_step(bool wait);
cp_window *cp_window_from_ui(cp_ui *);
bool cp_window_set_title(cp_window *,const char *utf8);
/* Copies RGBA8 into an owned native icon. NULL resets; dimensions <=256. */
bool cp_window_set_icon(cp_window *,const uint8_t *rgba,int width,int height,int stride);
typedef enum {CP_APPEARANCE_SYSTEM,CP_APPEARANCE_LIGHT,CP_APPEARANCE_DARK} cp_appearance;
/* Copies themes. text_scale=0 follows Windows accessibility settings, otherwise
 * a fixed positive scale. Registry changes wake the shared UI message loop. */
bool cp_window_set_appearance(cp_window *,cp_appearance,cp_theme light,cp_theme dark,float text_scale);
/* Private font installation, no filesystem/global registration. Keep alive
 * until all windows and cached fonts using this resource have been destroyed. */
typedef struct cp_font_resource cp_font_resource;
cp_font_resource *cp_font_resource_create(const void *data,size_t bytes);
void cp_font_resource_destroy(cp_font_resource *);
void cp_window_show(cp_window *,bool visible);
void cp_window_minimize(cp_window *);
void cp_window_maximize(cp_window *,bool maximized);
typedef struct {float x,y,width,height;bool focused,minimized,maximized,fullscreen,topmost,click_through;} cp_window_state;
bool cp_window_get_state(const cp_window *,cp_window_state *);
bool cp_window_set_position(cp_window *,float x,float y);
bool cp_window_set_size(cp_window *,float width,float height);
bool cp_window_set_limits(cp_window *,int min_width,int min_height,int max_width,int max_height);
bool cp_window_set_fullscreen(cp_window *,bool);
bool cp_window_set_topmost(cp_window *,bool);
/* Uses WS_EX_LAYERED | WS_EX_TRANSPARENT for cross-process pointer pass-through. */
bool cp_window_set_click_through(cp_window *,bool);
bool cp_window_focus(cp_window *);
bool cp_window_drag(cp_window *);
typedef enum {CP_ATTENTION_NONE,CP_ATTENTION_INFORMATIONAL,CP_ATTENTION_CRITICAL} cp_attention;
/* Repeated equal requests do not restart flashing; focus clears the request. */
bool cp_window_request_attention(cp_window *,cp_attention);
/* Application badge for this UI thread's windows, including windows opened later.
 * NULL clears. true = request stored; the Windows shell controls visibility.
 * The library releases the stored badge when the last window object is destroyed. */
bool cp_app_set_badge(const char *text,uint32_t fill,uint32_t ink);
typedef struct {void *window;uint64_t generation;unsigned message;} cp_waker;
cp_waker cp_window_waker(const cp_window *);
/* A stale waker never dereferences a destroyed C object. Return true means the
 * wake message was queued; a closed/replaced window may discard it. */
bool cp_wake(cp_waker);
/* Native shaping cache counters. Units bound retained UTF-8 bytes + UTF-16
 * code units; the OS-owned glyph-analysis allocations are not byte-counted.
 * At most 128 runs / 524288 units are retained per window. */
typedef struct {uint64_t hits,misses;size_t entries,units,glyph_bytes;} cp_text_cache_stats;
bool cp_native_text_cache_stats(const cp_ui *,cp_text_cache_stats *);
/* Changes subsequent native text calls. NULL/empty family selects Segoe UI.
 * weight is 100..900. Returns false for invalid UTF-8/too-long family names. */
bool cp_native_font(cp_ui *,const char *family,int weight,bool italic);
void cp_native_text_cache_clear(cp_ui *);
/* CPU color-font shaping/rasterization with DirectWrite's C COM ABI. Native
 * windows enable it when available; false selects the Uniscribe/GDI backend. */
bool cp_native_color_text(cp_ui *,bool enabled);
typedef struct {cp_rect bounds,work_area;float scale;bool primary;} cp_monitor;
size_t cp_monitors(cp_monitor *out,size_t capacity);
bool cp_window_monitor(const cp_window *,cp_monitor *out);
bool cp_window_set_maximize_rect(cp_window *,cp_rect);
bool cp_window_show_menu(cp_window *,float x,float y);
#endif
#ifdef __cplusplus
}
#endif
#endif
