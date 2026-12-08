#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include "../src/touchpad_win32.h"
#include "../src/text_color_win32.h"
#endif
#include "c_port.h"
#include "c_port_access.h"
#include "c_port_draw.h"
#include "c_port_edit.h"
#include "c_port_scene.h"
#include "c_port_style.h"
#include "c_port_table.h"
#include "c_port_control_options.h"
#include "c_port_widgets.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int checks, failures;
#define CHECK(x) do{checks++;if(!(x)){if(failures<20)fprintf(stderr,"FAIL line=%d: %s\n",__LINE__,#x);failures++;}}while(0)

static float fake_text(void *user, cp_canvas *c, cp_rect r, const char *s, float size, uint32_t color, bool draw) {
    (void)user; (void)c; (void)r; (void)size; (void)color; (void)draw;
    return s ? (float)strlen(s) * 8.0f : 0.0f;
}

static void draw_gradient_scene(cp_canvas *c, float scroll_y) {
    cp_clear(c, 0xff101418);
    cp_rect vp = {10, 10, 260, 140};
    cp_irect old = cp_clip_push(c, vp);
    void *tok = cp_scene_scroll_begin(c, 91, vp, 0.0f, scroll_y);
    cp_color_stop l_stops[2] = {{0.0f, 0xff000000}, {1.0f, 0xffffffff}};
    cp_gradient lg = {CP_GRADIENT_LINEAR, {20.0f, 20.0f - scroll_y}, {120.0f, 20.0f - scroll_y}, l_stops, 2};
    float radii[4] = {6.0f, 6.0f, 6.0f, 6.0f};
    cp_fill_gradient(c, (cp_rect){20.0f, 20.0f - scroll_y, 100.0f, 40.0f}, radii, &lg);
    cp_color_stop r_stops[2] = {{0.0f, 0xffff0000}, {1.0f, 0xff0000ff}};
    cp_gradient rg = {CP_GRADIENT_RADIAL, {190.0f, 60.0f - scroll_y}, {230.0f, 60.0f - scroll_y}, r_stops, 2};
    cp_fill_gradient(c, (cp_rect){150.0f, 20.0f - scroll_y, 80.0f, 80.0f}, radii, &rg);
    cp_border_styled(c, (cp_rect){20.0f, 70.0f - scroll_y, 100.0f, 30.0f}, radii, 2.0f, 0xff00ff00, CP_BORDER_DASHED, 6.0f, 4.0f);
    cp_border_styled(c, (cp_rect){20.0f, 108.0f - scroll_y, 100.0f, 30.0f}, radii, 2.0f, 0xffff00ff, CP_BORDER_DOTTED, 3.0f, 4.0f);
    cp_scene_scroll_end(c, tok);
    cp_clip_pop(c, old);
}

static void test_gradients_and_borders(void) {
    uint32_t *a = calloc(300 * 200, sizeof(uint32_t));
    uint32_t *b = calloc(300 * 200, sizeof(uint32_t));
    CHECK(a && b);
    if (!a || !b) { free(a); free(b); return; }
    cp_canvas ca, cb;
    CHECK(cp_canvas_init(&ca, a, 300, 200, 300, 1.0f));
    CHECK(cp_canvas_init(&cb, b, 300, 200, 300, 1.0f));
    cp_scene *scene = cp_scene_create();
    CHECK(scene != NULL);

    draw_gradient_scene(&cb, 0.0f);
    CHECK(cp_scene_begin(scene, &ca));
    draw_gradient_scene(&ca, 0.0f);
    cp_scene_stats stats = {0};
    CHECK(cp_scene_end(scene, &stats));

    /* Linear gradient monotonicity */
    uint32_t left_p = b[40 * 300 + 22] & 0xff;
    uint32_t mid_p = b[40 * 300 + 70] & 0xff;
    uint32_t right_p = b[40 * 300 + 117] & 0xff;
    CHECK(left_p < mid_p && mid_p < right_p);

    /* Radial gradient center red > blue vs edge blue > red */
    uint32_t c_px = b[60 * 300 + 190];
    uint32_t e_px = b[60 * 300 + 228];
    CHECK(((c_px >> 16) & 0xff) > (c_px & 0xff));
    CHECK((e_px & 0xff) > ((e_px >> 16) & 0xff));

    /* Dashed and dotted borders alternate background & border along top edge */
    int dash_hits = 0, dash_gaps = 0, dot_hits = 0, dot_gaps = 0;
    for (int x = 28; x < 112; x++) {
        uint32_t dp = b[70 * 300 + x];
        if (((dp >> 8) & 0xff) > 0x60) dash_hits++; else if (dp == 0xff101418) dash_gaps++;
        uint32_t qp = b[108 * 300 + x];
        if (((qp >> 16) & 0xff) > 0x60) dot_hits++; else if (qp == 0xff101418) dot_gaps++;
    }
    CHECK(dash_hits > 0 && dash_gaps > 0);
    CHECK(dot_hits > 0 && dot_gaps > 0);

    /* Scroll cache parity on scroll_y = 4 */
    draw_gradient_scene(&cb, 4.0f);
    CHECK(cp_scene_begin(scene, &ca));
    draw_gradient_scene(&ca, 4.0f);
    CHECK(cp_scene_end(scene, &stats));
    CHECK(stats.scroll_reused == 1);
    CHECK(memcmp(a, b, 300 * 200 * sizeof(uint32_t)) == 0);

    cp_scene_dispose(scene);
    free(a);
    free(b);
}

static void test_segmented(void) {
    uint32_t *buf = calloc(400 * 200, sizeof(uint32_t));
    CHECK(buf != NULL);
    if (!buf) return;
    cp_canvas c;
    CHECK(cp_canvas_init(&c, buf, 400, 200, 400, 1.0f));
    cp_ui u;
    cp_ui_init(&u, fake_text, NULL);
    u.theme.motion = 0.0f;
    u.theme.motion = 0.2f;

    cp_segment_item items[3] = {
        {"One", "Search", "3"},
        {"Two", NULL, NULL},
        {"Three", NULL, NULL}
    };
    size_t selected = 0;
    cp_rect seg_r = {10, 10, 300, 36};

    cp_ui_begin(&u, &c, NULL, 0.0f, 0.016f);
    cp_segmented(&u, 10, seg_r, items, 3, &selected);
    cp_ui_end(&u);

    /* Click 3rd segment (index 2) */
    cp_input in = {.mouse_x = 260, .mouse_y = 25, .pressed = true, .released = true};
    cp_ui_begin(&u, &c, &in, 0.016f, 0.016f);
    bool changed = cp_segmented(&u, 10, seg_r, items, 3, &selected);
    cp_ui_end(&u);
    CHECK(changed && selected == 2 && u.repaint);

    /* Settle animation */
    for (int f = 0; f < 25; f++) {
        cp_ui_begin(&u, &c, NULL, 0.05f * (f + 1), 0.05f);
        cp_segmented(&u, 10, seg_r, items, 3, &selected);
        cp_ui_end(&u);
    }
    CHECK(!u.repaint);

    /* Keyboard navigation wraps & home/end */
    in = (cp_input){.right = true};
    cp_ui_begin(&u, &c, &in, 2.0f, 0.016f);
    CHECK(cp_segmented(&u, 10, seg_r, items, 3, &selected) && selected == 0);
    cp_ui_end(&u);

    in = (cp_input){.end = true};
    cp_ui_begin(&u, &c, &in, 2.1f, 0.016f);
    CHECK(cp_segmented(&u, 10, seg_r, items, 3, &selected) && selected == 2);
    cp_ui_end(&u);

    in = (cp_input){.home = true};
    cp_ui_begin(&u, &c, &in, 2.2f, 0.016f);
    CHECK(cp_segmented(&u, 10, seg_r, items, 3, &selected) && selected == 0);
    cp_ui_end(&u);

    /* Accessibility tree verification */
    size_t ac = cp_access_count(&u), radios = 0, checked_count = 0;
    bool has_group = false;
    for (size_t i = 0; i < ac; i++) {
        cp_access_node n;
        if (cp_access_get(&u, i, &n)) {
            if (n.role == CP_ACCESS_GROUP) has_group = true;
            if (n.role == CP_ACCESS_RADIO) {
                radios++;
                if (n.flags & CP_ACCESS_CHECKED) checked_count++;
            }
        }
    }
    CHECK(has_group && radios == 3 && checked_count == 1);

    cp_ui_dispose(&u);
    free(buf);
}

static void test_hover_card(void) {
    uint32_t *buf = calloc(400 * 300, sizeof(uint32_t));
    CHECK(buf != NULL);
    if (!buf) return;
    cp_canvas c;
    CHECK(cp_canvas_init(&c, buf, 400, 300, 400, 1.0f));
    cp_ui u;
    cp_ui_init(&u, fake_text, NULL);
    u.theme.motion = 0.0f;
    cp_rect trigger = {20, 20, 80, 28};

    cp_input over = {.mouse_x = 50, .mouse_y = 30};
    cp_ui_begin(&u, &c, &over, 0.0f, 0.016f);
    cp_hover_card_token t = cp_hover_card_begin(&u, 20, trigger, 160, 80, 0.5f, 0.15f);
    CHECK(!t.popup.open && u.wake_after <= 0.51f);
    cp_hover_card_end(&u, t);
    cp_ui_end(&u);

    cp_ui_begin(&u, &c, &over, 0.25f, 0.016f);
    t = cp_hover_card_begin(&u, 20, trigger, 160, 80, 0.5f, 0.15f);
    CHECK(!t.popup.open);
    cp_hover_card_end(&u, t);
    cp_ui_end(&u);

    cp_ui_begin(&u, &c, &over, 0.6f, 0.016f);
    t = cp_hover_card_begin(&u, 20, trigger, 160, 80, 0.5f, 0.15f);
    CHECK(t.popup.open);
    cp_rect card = t.card;
    cp_hover_card_end(&u, t);
    cp_ui_end(&u);

    /* Moving pointer onto card keeps it open */
    cp_input on_card = {.mouse_x = card.x + 10.0f, .mouse_y = card.y + 10.0f};
    cp_ui_begin(&u, &c, &on_card, 1.0f, 0.016f);
    t = cp_hover_card_begin(&u, 20, trigger, 160, 80, 0.5f, 0.15f);
    CHECK(t.popup.open);
    cp_hover_card_end(&u, t);
    cp_ui_end(&u);

    /* Leaving card closes after close_delay */
    cp_input away = {.mouse_x = 380, .mouse_y = 280};
    cp_ui_begin(&u, &c, &away, 1.05f, 0.016f);
    t = cp_hover_card_begin(&u, 20, trigger, 160, 80, 0.5f, 0.15f);
    CHECK(t.popup.open);
    cp_hover_card_end(&u, t);
    cp_ui_end(&u);

    cp_ui_begin(&u, &c, &away, 1.3f, 0.016f);
    t = cp_hover_card_begin(&u, 20, trigger, 160, 80, 0.5f, 0.15f);
    CHECK(!t.popup.open);
    cp_hover_card_end(&u, t);
    cp_ui_end(&u);

    /* Re-open and close immediately on Escape */
    cp_ui_begin(&u, &c, &over, 2.0f, 0.016f);
    t = cp_hover_card_begin(&u, 20, trigger, 160, 80, 0.5f, 0.15f);
    cp_hover_card_end(&u, t);
    cp_ui_end(&u);
    cp_ui_begin(&u, &c, &over, 2.6f, 0.016f);
    t = cp_hover_card_begin(&u, 20, trigger, 160, 80, 0.5f, 0.15f);
    CHECK(t.popup.open);
    cp_hover_card_end(&u, t);
    cp_ui_end(&u);
    cp_input esc = {.mouse_x = 50, .mouse_y = 30, .escape = true};
    cp_ui_begin(&u, &c, &esc, 2.7f, 0.016f);
    t = cp_hover_card_begin(&u, 20, trigger, 160, 80, 0.5f, 0.15f);
    CHECK(!t.popup.open);
    cp_hover_card_end(&u, t);
    cp_ui_end(&u);

    cp_ui_dispose(&u);
    free(buf);
}

static void reorder_row(cp_ui *u, size_t idx, cp_rect r, void *user) {
    int *items = user;
    char lbl[32];
    snprintf(lbl, sizeof lbl, "Item %d", items[idx]);
    cp_label(u, r, lbl, u->theme.text);
}

static void apply_move(int *arr, size_t from, size_t to) {
    int v = arr[from];
    if (from < to) {
        for (size_t i = from; i < to; i++) arr[i] = arr[i + 1];
    } else {
        for (size_t i = from; i > to; i--) arr[i] = arr[i - 1];
    }
    arr[to] = v;
}

static void test_reorderable(void) {
    uint32_t *buf = calloc(400 * 300, sizeof(uint32_t));
    CHECK(buf != NULL);
    if (!buf) return;
    cp_canvas c;
    CHECK(cp_canvas_init(&c, buf, 400, 300, 400, 1.0f));
    cp_ui u;
    cp_ui_init(&u, fake_text, NULL);
    u.theme.motion = 0.0f;

    int items[4] = {10, 20, 30, 40};
    float offset = 0.0f;
    cp_rect list_r = {10, 10, 200, 150};

    /* Press row 0 at y = 20 */
    cp_input in = {.mouse_x = 50, .mouse_y = 20, .pressed = true, .down = true};
    cp_ui_begin(&u, &c, &in, 0.0f, 0.016f);
    cp_reorder_result res = cp_reorderable(&u, 30, list_r, 4, 30.0f, &offset, reorder_row, items);
    cp_ui_end(&u);
    CHECK(res.dragging && !res.moved);

    /* Drag past row 1 midpoint (y = 58) */
    in = (cp_input){.mouse_x = 50, .mouse_y = 58, .down = true};
    cp_ui_begin(&u, &c, &in, 0.016f, 0.016f);
    res = cp_reorderable(&u, 30, list_r, 4, 30.0f, &offset, reorder_row, items);
    cp_ui_end(&u);
    CHECK(res.moved && res.from == 0 && res.to == 1 && res.dragging);
    if (res.moved) apply_move(items, res.from, res.to);
    CHECK(items[0] == 20 && items[1] == 10);

    /* Escape reverts back to start */
    in = (cp_input){.mouse_x = 50, .mouse_y = 58, .down = true, .escape = true};
    cp_ui_begin(&u, &c, &in, 0.032f, 0.016f);
    res = cp_reorderable(&u, 30, list_r, 4, 30.0f, &offset, reorder_row, items);
    cp_ui_end(&u);
    CHECK(res.moved && res.from == 1 && res.to == 0 && !res.dragging);
    if (res.moved) apply_move(items, res.from, res.to);
    CHECK(items[0] == 10 && items[1] == 20);

    /* Alt + Down moves focused row 0 down */
    in = (cp_input){.mouse_x = 50, .mouse_y = 20, .pressed = true, .released = true};
    cp_ui_begin(&u, &c, &in, 0.048f, 0.016f);
    cp_reorderable(&u, 30, list_r, 4, 30.0f, &offset, reorder_row, items);
    cp_ui_end(&u);

    in = (cp_input){.alt = true, .down_key = true};
    cp_ui_begin(&u, &c, &in, 0.064f, 0.016f);
    res = cp_reorderable(&u, 30, list_r, 4, 30.0f, &offset, reorder_row, items);
    cp_ui_end(&u);
    CHECK(res.moved && res.from == 0 && res.to == 1);

    cp_ui_dispose(&u);
    free(buf);
}

static void test_smooth_wheel_and_gutter(void) {
    uint32_t *buf = calloc(400 * 300, sizeof(uint32_t));
    CHECK(buf != NULL);
    if (!buf) return;
    cp_canvas c;
    CHECK(cp_canvas_init(&c, buf, 400, 300, 400, 1.0f));
    cp_ui u;
    cp_ui_init(&u, fake_text, NULL);
    u.theme.motion = 0.0f;
    u.theme.motion = 0.2f;

    float offset = 0.0f;
    cp_rect r = {0, 0, 120, 120};
    cp_scroll_options opt = {.smooth_wheel = true, .gutter = true};

    /* Gutter reserves 12px even when content (100) fits in 120 */
    cp_ui_begin(&u, &c, NULL, 0.0f, 0.016f);
    cp_scroll_token tok = cp_scroll_begin_ex(&u, 40, r, 100.0f, &offset, opt);
    CHECK(tok.open && c.clip.x1 == 108);
    cp_scroll_end(&u, tok);
    cp_ui_end(&u);

    /* Prime scroll hit list with scrollable content (500 > 120) before wheel */
    cp_ui_begin(&u, &c, NULL, 0.008f, 0.016f);
    tok = cp_scroll_begin_ex(&u, 40, r, 500.0f, &offset, opt);
    cp_scroll_end(&u, tok);
    cp_ui_end(&u);

    /* Smooth wheel glides smoothly across frames */
    cp_input wheel = {.mouse_x = 40, .mouse_y = 40, .wheel = -1.0f};
    cp_ui_begin(&u, &c, &wheel, 0.016f, 0.016f);
    tok = cp_scroll_begin_ex(&u, 40, r, 500.0f, &offset, opt);
    cp_scroll_end(&u, tok);
    cp_ui_end(&u);
    CHECK(offset > 0.0f && offset < 40.0f && u.repaint);

    for (int f = 0; f < 15; f++) {
        cp_ui_begin(&u, &c, NULL, 0.05f * (f + 1), 0.05f);
        tok = cp_scroll_begin_ex(&u, 40, r, 500.0f, &offset, opt);
        cp_scroll_end(&u, tok);
        cp_ui_end(&u);
    }
    CHECK(fabsf(offset - 40.0f) < 1.0f);

    /* Press stops glide */
    cp_ui_begin(&u, &c, &wheel, 1.0f, 0.016f);
    tok = cp_scroll_begin_ex(&u, 40, r, 500.0f, &offset, opt);
    cp_scroll_end(&u, tok);
    cp_ui_end(&u);
    float mid = offset;
    cp_input press = {.mouse_x = 40, .mouse_y = 40, .pressed = true, .released = true};
    cp_ui_begin(&u, &c, &press, 1.016f, 0.016f);
    tok = cp_scroll_begin_ex(&u, 40, r, 500.0f, &offset, opt);
    cp_scroll_end(&u, tok);
    cp_ui_end(&u);
    float stopped = offset;
    cp_ui_begin(&u, &c, NULL, 1.066f, 0.05f);
    tok = cp_scroll_begin_ex(&u, 40, r, 500.0f, &offset, opt);
    cp_scroll_end(&u, tok);
    cp_ui_end(&u);
    CHECK(mid > 40.0f && fabsf(offset - stopped) < 1e-4f);

    cp_ui_dispose(&u);
    free(buf);
}

static void test_textarea_scrollbar_and_menu(void) {
    uint32_t *buf = calloc(400 * 300, sizeof(uint32_t));
    uint32_t *snap = calloc(400 * 300, sizeof(uint32_t));
    CHECK(buf && snap);
    if (!buf || !snap) { free(buf); free(snap); return; }
    cp_canvas c;
    CHECK(cp_canvas_init(&c, buf, 400, 300, 400, 1.0f));
    cp_ui u;
    cp_ui_init(&u, fake_text, NULL);
    u.theme.motion = 0.0f;

    char text[512] = "l01\nl02\nl03\nl04\nl05\nl06\nl07\nl08\nl09\nl10\nl11\nl12";
    cp_edit_options opt = {.multiline = true, .wrap = true};
    cp_rect r = {10, 10, 200, 80};

    /* Click at top line to focus with caret near 0 */
    cp_input click = {.mouse_x = 18, .mouse_y = 18, .pressed = true, .released = true, .clicks = 1};
    cp_ui_begin(&u, &c, &click, 0.0f, 0.016f);
    cp_text_input_ex(&u, 50, r, text, sizeof text, opt);
    cp_ui_end(&u);
    memcpy(snap, buf, 400 * 300 * sizeof(uint32_t));

    /* Scroll down with wheel while focused; scrollbar shows, pixels change */
    cp_input wheel = {.mouse_x = 100, .mouse_y = 40, .wheel = -1.0f};
    cp_ui_begin(&u, &c, &wheel, 0.016f, 0.016f);
    cp_text_input_ex(&u, 50, r, text, sizeof text, opt);
    cp_ui_end(&u);
    CHECK(memcmp(snap, buf, 400 * 300 * sizeof(uint32_t)) != 0);
    memcpy(snap, buf, 400 * 300 * sizeof(uint32_t));

    /* Next frame keeps hover without wheel: stays scrolled instead of snapping back */
    cp_input idle_hover = {.mouse_x = 100, .mouse_y = 40};
    cp_ui_begin(&u, &c, &idle_hover, 0.032f, 0.016f);
    cp_text_input_ex(&u, 50, r, text, sizeof text, opt);
    cp_ui_end(&u);
    CHECK(memcmp(snap, buf, 400 * 300 * sizeof(uint32_t)) == 0);

    /* Right-click opens edit context menu */
    cp_input rdown = {.mouse_x = 60, .mouse_y = 40, .secondary_pressed = true, .secondary_down = true};
    cp_ui_begin(&u, &c, &rdown, 0.048f, 0.016f);
    cp_text_input_ex(&u, 50, r, text, sizeof text, opt);
    cp_ui_end(&u);
    cp_input rup = {.mouse_x = 60, .mouse_y = 40, .secondary_released = true};
    cp_ui_begin(&u, &c, &rup, 0.064f, 0.016f);
    cp_text_input_ex(&u, 50, r, text, sizeof text, opt);
    cp_ui_end(&u);

    uint64_t select_all_id = 0;
    bool has_menu = false;
    for (size_t i = 0; i < cp_access_count(&u); i++) {
        cp_access_node n;
        if (cp_access_get(&u, i, &n)) {
            if (n.role == CP_ACCESS_MENU) has_menu = true;
            if (n.role == CP_ACCESS_MENUITEM && n.name && !strcmp(n.name, u.locale.select_all)) {
                select_all_id = n.id;
            }
        }
    }
    CHECK(has_menu && select_all_id != 0);

    /* Activate Select All from menu, then type 'Z' */
    cp_input inv = {.access_invoke = select_all_id};
    cp_ui_begin(&u, &c, &inv, 0.080f, 0.016f);
    cp_text_input_ex(&u, 50, r, text, sizeof text, opt);
    cp_ui_end(&u);

    cp_input type_z = {0};
    strcpy(type_z.text, "Z");
    cp_ui_begin(&u, &c, &type_z, 0.096f, 0.016f);
    bool changed = cp_text_input_ex(&u, 50, r, text, sizeof text, opt);
    cp_ui_end(&u);
    CHECK(changed && !strcmp(text, "Z"));

    cp_ui_dispose(&u);
    free(buf);
    free(snap);
}

#ifdef _WIN32
static HWND last_hwnd;
static void dummy_win_frame(cp_ui *u, void *user) {
    (void)user;
    last_hwnd = (HWND)u->native_window;
}

static void test_win32_frameless_and_monitors(void) {
    cp_monitor mons[8];
    size_t mon_count = cp_monitors(mons, 8);
    CHECK(mon_count >= 1);
    CHECK(mons[0].bounds.w > 0 && mons[0].bounds.h > 0 && mons[0].work_area.w > 0 && mons[0].scale > 0);

    cp_window_desc desc = {"Phase3 frameless", 300, 200, false, dummy_win_frame, NULL};
    cp_window_options opts = cp_window_default_options();
    opts.decorated = false;
    opts.resizable = true;
    opts.hidden = true;
    opts.centered = true;

    last_hwnd = NULL;
    cp_window *w = cp_window_open_ex(&desc, &opts);
    CHECK(w && last_hwnd);
    if (!w) return;
    HWND parent_hwnd = last_hwnd;

    cp_monitor win_mon = {0};
    CHECK(cp_window_monitor(w, &win_mon) && win_mon.bounds.w > 0 && win_mon.scale > 0);

    RECT wr;
    CHECK(GetWindowRect(parent_hwnd, &wr));
    CHECK(SendMessageW(parent_hwnd, WM_NCHITTEST, 0, MAKELPARAM(wr.left + 1, wr.top + 30)) == HTLEFT);
    CHECK(SendMessageW(parent_hwnd, WM_NCHITTEST, 0, MAKELPARAM(wr.right - 1, wr.bottom - 1)) == HTBOTTOMRIGHT);
    CHECK(SendMessageW(parent_hwnd, WM_NCHITTEST, 0, MAKELPARAM(wr.left + 60, wr.top + 60)) == HTCLIENT);

    CHECK(cp_window_set_maximize_rect(w, (cp_rect){10, 5, 30, 25}));
    float scale = (float)GetDpiForWindow(parent_hwnd) / 96.0f;
    POINT max_pt = {(LONG)(20 * scale), (LONG)(15 * scale)};
    ClientToScreen(parent_hwnd, &max_pt);
    CHECK(SendMessageW(parent_hwnd, WM_NCHITTEST, 0, MAKELPARAM(max_pt.x, max_pt.y)) == HTMAXBUTTON);

    /* Child window with parent + centered */
    cp_window_options child_opts = cp_window_default_options();
    child_opts.hidden = true;
    child_opts.parent = w;
    child_opts.centered = true;
    cp_window_desc child_desc = {"Child", 120, 80, false, dummy_win_frame, NULL};
    last_hwnd = NULL;
    cp_window *child = cp_window_open_ex(&child_desc, &child_opts);
    CHECK(child && last_hwnd);
    if (child) {
        CHECK(GetWindow(last_hwnd, GW_OWNER) == parent_hwnd);
        cp_window_destroy(child);
    }

    cp_window_destroy(w);
}
#endif

typedef struct {
    int count;
    char texts[16][64];
    cp_rect rects[16];
} draw_log;

static float log_text(void *user, cp_canvas *c, cp_rect r, const char *s, float size, uint32_t color, bool draw) {
    (void)c; (void)size; (void)color;
    float w = s ? (float)strlen(s) * 8.0f : 0.0f;
    if (draw && user && s) {
        draw_log *log = user;
        if (log->count < 16) {
            snprintf(log->texts[log->count], sizeof log->texts[0], "%s", s);
            log->rects[log->count] = r;
            log->count++;
        }
    }
    return w;
}

static bool log_contains(const draw_log *log, const char *needle) {
    for (int i = 0; i < log->count; i++) {
        if (strcmp(log->texts[i], needle) == 0) return true;
    }
    return false;
}

static void test_accordion_ex(void) {
    uint32_t *buf = calloc(320 * 240, sizeof *buf);
    CHECK(buf != NULL);
    if (!buf) return;
    cp_canvas c;
    cp_canvas_init(&c, buf, 320, 240, 320, 1.0f);
    draw_log log = {0};
    cp_ui u;
    cp_ui_init(&u, log_text, &log);
    u.theme.motion = 0.0f;
    const char *labels[2] = {"First?", "Second?"};
    const char *bodies[2] = {"Body zero", "Body one"};
    int open = 0;

    cp_ui_begin(&u, &c, NULL, 0.0f, 0.016f);
    CHECK(!cp_accordion_ex(&u, 70, (cp_rect){10, 10, 260, 120}, labels, bodies, 2, &open));
    cp_ui_end(&u);
    CHECK(open == 0);
    CHECK(log_contains(&log, "Body zero") && !log_contains(&log, "Body one"));

    /* Click second header (y = 10 + header_h(36) + body_h(28) + 18 = 92) */
    log.count = 0;
    cp_input click = {.mouse_x = 40.0f, .mouse_y = 92.0f, .pressed = true, .released = true};
    cp_ui_begin(&u, &c, &click, 0.016f, 0.016f);
    CHECK(cp_accordion_ex(&u, 70, (cp_rect){10, 10, 260, 120}, labels, bodies, 2, &open));
    cp_ui_end(&u);
    CHECK(open == 1);

    log.count = 0;
    cp_ui_begin(&u, &c, NULL, 0.032f, 0.016f);
    CHECK(!cp_accordion_ex(&u, 70, (cp_rect){10, 10, 260, 120}, labels, bodies, 2, &open));
    cp_ui_end(&u);
    CHECK(!log_contains(&log, "Body zero") && log_contains(&log, "Body one"));

    cp_ui_dispose(&u);
    free(buf);
}

static void test_overlay_ordering(void) {
    uint32_t *buf = calloc(120 * 120, sizeof *buf);
    CHECK(buf != NULL);
    if (!buf) return;
    cp_canvas c;
    cp_canvas_init(&c, buf, 120, 120, 120, 1.0f);
    cp_scene *sc = cp_scene_create();
    CHECK(sc != NULL);
    CHECK(cp_scene_begin(sc, &c));
    cp_clear(&c, 0xff000000);
    cp_fill_rect(&c, (cp_rect){0, 0, 120, 120}, 0xffff0000);
    cp_scene_overlay_begin(&c);
    cp_fill_rect(&c, (cp_rect){20, 20, 40, 40}, 0xff00ff00);
    cp_scene_overlay_end(&c);
    cp_fill_rect(&c, (cp_rect){0, 0, 120, 120}, 0xff0000ff);
    CHECK(cp_scene_end(sc, NULL));
    CHECK(buf[30 * 120 + 30] == 0xff00ff00u);
    CHECK(buf[10 * 120 + 10] == 0xff0000ffu);
    cp_scene_dispose(sc);
    free(buf);
}

static void test_toast_dark_card_and_close(void) {
    uint32_t *buf = calloc(480 * 240, sizeof *buf);
    CHECK(buf != NULL);
    if (!buf) return;
    cp_canvas c;
    cp_canvas_init(&c, buf, 480, 240, 480, 1.0f);
    cp_ui u;
    cp_ui_init(&u, fake_text, NULL);
    u.theme.motion = 0.0f;
    u.theme = cp_dark_theme();
    u.theme.motion = 0.0f;
    cp_toasts toasts = {0};
    CHECK(cp_toast_push(&toasts, "Saved!", CP_SUCCESS, 0.0, 4.0));
    cp_ui_begin(&u, &c, NULL, 1.0f, 0.016f);
    cp_clear(&c, u.theme.background);
    cp_toast_draw(&u, &toasts, (cp_rect){0, 0, 480, 240});
    cp_ui_end(&u);
    /* Card sits at x=[128..468], y=[176..224]: background must be dark surface, NOT white */
    uint32_t px = buf[200 * 480 + 300];
    CHECK((px & 0xffffffu) == (u.theme.surface & 0xffffffu));
    /* Click close button near top-right of toast card */
    cp_input click = {.mouse_x = 448.0f, .mouse_y = 200.0f, .pressed = true, .released = true};
    cp_ui_begin(&u, &c, &click, 1.016f, 0.016f);
    cp_toast_draw(&u, &toasts, (cp_rect){0, 0, 480, 240});
    cp_ui_end(&u);
    CHECK(toasts.count == 0);
    cp_toasts_dispose(&toasts);
    cp_ui_dispose(&u);
    free(buf);
}

static void test_calendar_ex_features(void) {
    uint32_t *buf = calloc(300 * 300, sizeof *buf);
    CHECK(buf != NULL);
    if (!buf) return;
    cp_canvas c;
    cp_canvas_init(&c, buf, 300, 300, 300, 1.0f);
    cp_ui u;
    cp_ui_init(&u, fake_text, NULL);
    u.theme.motion = 0.0f;
    u.theme.motion = 0.0f;
    cp_date month = {2026, 12, 1}, selected = {2026, 12, 8};
    cp_calendar_options opt = {.has_min = true, .has_max = true, .min = {2026, 11, 29}, .max = {2026, 12, 20}};
    /* 2026-12-01 is Tuesday -> Sunday-start offset=2 -> Nov 29 is col 0 row 0 -> cell (0..40, 56..96) */
    cp_input click_out = {.mouse_x = 20.0f, .mouse_y = 75.0f, .pressed = true, .released = true};
    cp_ui_begin(&u, &c, &click_out, 0.0f, 0.016f);
    CHECK(cp_calendar_ex(&u, 80, (cp_rect){0, 0, 280, 280}, &month, &selected, opt));
    cp_ui_end(&u);
    CHECK(selected.year == 2026 && selected.month == 11 && selected.day == 29 && month.month == 11);

    /* Day after max (2026-12-25) must be ignored */
    month = (cp_date){2026, 12, 1}; selected = (cp_date){2026, 12, 8};
    cp_input click_dis = {.mouse_x = 220.0f, .mouse_y = 185.0f, .pressed = true, .released = true};
    cp_ui_begin(&u, &c, &click_dis, 0.1f, 0.016f);
    CHECK(!cp_calendar_ex(&u, 80, (cp_rect){0, 0, 280, 280}, &month, &selected, opt));
    cp_ui_end(&u);
    CHECK(selected.month == 12 && selected.day == 8);

    /* Color picker button opens popup on click */
    cp_color col = {0.2f, 0.5f, 0.8f, 1.0f}; bool open = false;
    cp_input click_cp = {.mouse_x = 40.0f, .mouse_y = 20.0f, .pressed = true, .released = true};
    cp_ui_begin(&u, &c, &click_cp, 0.2f, 0.016f);
    cp_color_picker_button(&u, 81, (cp_rect){10, 10, 120, 32}, &col, &open, true);
    cp_ui_end(&u);
    CHECK(open == true);

    cp_ui_dispose(&u);
    free(buf);
}

typedef struct {cp_rect box; int y0, y1, top_row, bot_row;} cap_probe_win;
static void cap_frame(cp_ui *u, void *user) {
    cap_probe_win *p = user;
    cp_clear(u->canvas, 0xff000000);
    u->theme.font_size = 16.0f;
    cp_label(u, p->box, "HHHH", 0xffffffff);
    cp_scene_direct(u->canvas);
    float s = u->canvas->scale > 0.0f ? u->canvas->scale : 1.0f;
    int y0 = (int)floorf(p->box.y * s), y1 = (int)ceilf((p->box.y + p->box.h) * s);
    int x0 = (int)floorf(p->box.x * s), x1 = (int)ceilf((p->box.x + p->box.w) * s);
    if (y0 < 0) y0 = 0;
    if (y1 > u->canvas->height) y1 = u->canvas->height;
    if (x0 < 0) x0 = 0;
    if (x1 > u->canvas->width) x1 = u->canvas->width;
    p->y0 = y0; p->y1 = y1; p->top_row = y1; p->bot_row = -1;
    for (int y = y0; y < y1; y++) {
        for (int x = x0; x < x1; x++) {
            uint32_t px = u->canvas->pixels[(size_t)y * u->canvas->stride + x];
            if ((px & 0xff) > 80) {
                if (y < p->top_row) p->top_row = y;
                if (y > p->bot_row) p->bot_row = y;
            }
        }
    }
}

static void test_optical_cap_centering(void) {
#ifdef _WIN32
    cap_probe_win p = {{20, 20, 160, 40}, 0, 0, 1000, -1};
    cp_window_desc desc = {"Cap probe", 200, 100, false, cap_frame, &p};
    cp_window_options opts = cp_window_default_options(); opts.hidden = true;
    cp_window *w = cp_window_open_ex(&desc, &opts);
    CHECK(w != NULL && p.top_row <= p.bot_row);
    if (w && p.top_row <= p.bot_row) {
        int top_margin = p.top_row - p.y0;
        int bot_margin = (p.y1 - 1) - p.bot_row;
        CHECK(abs(top_margin - bot_margin) <= 4);
    }
    cp_window_destroy(w);
#endif
}

static void test_textarea_rtl_alignment(void) {
    uint32_t *buf = calloc(320 * 140, sizeof *buf);
    CHECK(buf != NULL);
    if (!buf) return;
    cp_canvas c;
    cp_canvas_init(&c, buf, 320, 140, 320, 1.0f);
    draw_log log = {0};
    cp_ui u;
    cp_ui_init(&u, log_text, &log);
    char value[64] = "\xd8\xb3\xd9\x84\xd8\xa7\xd9\x85\nHello";

    cp_ui_begin(&u, &c, NULL, 0.0f, 0.016f);
    cp_textarea(&u, 71, (cp_rect){10, 10, 300, 100}, value, sizeof value);
    cp_ui_end(&u);

    float rtl_x = -1.0f, ltr_x = -1.0f;
    for (int i = 0; i < log.count; i++) {
        if (strcmp(log.texts[i], "\xd8\xb3\xd9\x84\xd8\xa7\xd9\x85") == 0) rtl_x = log.rects[i].x;
        if (strcmp(log.texts[i], "Hello") == 0) ltr_x = log.rects[i].x;
    }
    CHECK(rtl_x >= 0.0f && ltr_x >= 0.0f);
    CHECK(rtl_x > ltr_x + 100.0f);

    /* Click near the right-aligned Persian line without error */
    cp_input click = {.mouse_x = rtl_x + 8.0f, .mouse_y = 20.0f, .pressed = true, .down = true, .clicks = 1};
    cp_ui_begin(&u, &c, &click, 0.016f, 0.016f);
    cp_textarea(&u, 71, (cp_rect){10, 10, 300, 100}, value, sizeof value);
    cp_ui_end(&u);
    CHECK(u.focus == cp_ui_id(&u, 71) && u.caret <= strlen("\xd8\xb3\xd9\x84\xd8\xa7\xd9\x85"));

    cp_ui_dispose(&u);
    free(buf);
}

static int blue_excess(uint32_t argb) {
    int r = (int)((argb >> 16) & 0xff), b = (int)(argb & 0xff);
    return b - r;
}

static void test_segmented_no_extra_border_and_focus_visible(void) {
    uint32_t *buf = calloc(360 * 80, sizeof *buf);
    CHECK(buf != NULL);
    if (!buf) return;
    cp_canvas c;
    CHECK(cp_canvas_init(&c, buf, 360, 80, 360, 1.0f));
    cp_ui u;
    cp_ui_init(&u, fake_text, NULL);
    u.theme = cp_dark_theme();
    u.theme.motion = 0.12f;

    cp_segment_item items[3] = {
        {"A", NULL, NULL},
        {"B", NULL, NULL},
        {"C", NULL, NULL}
    };
    size_t selected = 0;
    cp_rect seg_r = {10, 10, 300, 36}; /* inset 3 -> seg_w = 98; segs at 13..111, 111..209, 209..307 */

    cp_ui_begin(&u, &c, NULL, 0.0f, 0.016f);
    cp_segmented(&u, 10, seg_r, items, 3, &selected);
    cp_ui_end(&u);

    /* Mouse click on segment 1: must animate across frames, suppress focus ring, and draw no card border */
    cp_input press = {.mouse_x = 160.0f, .mouse_y = 28.0f, .pressed = true, .down = true};
    cp_ui_begin(&u, &c, &press, 0.016f, 0.016f);
    cp_segmented(&u, 10, seg_r, items, 3, &selected);
    cp_ui_end(&u);

    cp_input release = {.mouse_x = 160.0f, .mouse_y = 28.0f, .released = true};
    cp_ui_begin(&u, &c, &release, 0.032f, 0.016f);
    bool changed = cp_segmented(&u, 10, seg_r, items, 3, &selected);
    cp_ui_end(&u);
    CHECK(changed && selected == 1 && !u.focus_visible && u.repaint);

    int moving_frames = 0;
    for (int f = 0; f < 30 && u.repaint; f++) {
        cp_ui_begin(&u, &c, NULL, 0.048f + 0.016f * (float)f, 0.016f);
        cp_segmented(&u, 10, seg_r, items, 3, &selected);
        cp_ui_end(&u);
        moving_frames++;
    }
    CHECK(moving_frames >= 5 && !u.repaint);

    /* Card interior and left inner edge (113, 28) must equal t.surface (no border rim) */
    CHECK(buf[28 * 360 + 113] == u.theme.surface);
    CHECK(buf[28 * 360 + 160] == u.theme.surface);
    /* Entire segmented control bounding box must have zero blue focus ring / accent pixels */
    int mouse_blue_pixels = 0;
    for (int y = 6; y <= 50; y++) {
        for (int x = 6; x <= 314; x++) {
            if (blue_excess(buf[y * 360 + x]) > 15) mouse_blue_pixels++;
        }
    }
    CHECK(mouse_blue_pixels == 0);

    /* Keyboard arrow navigation must enable focus_visible and draw the focus ring */
    cp_input key_right = {.right = true};
    cp_ui_begin(&u, &c, &key_right, 1.0f, 0.016f);
    CHECK(cp_segmented(&u, 10, seg_r, items, 3, &selected) && selected == 2);
    cp_ui_end(&u);
    CHECK(u.focus_visible);
    for (int f = 0; f < 30 && u.repaint; f++) {
        cp_ui_begin(&u, &c, NULL, 1.016f + 0.016f * (float)f, 0.016f);
        cp_segmented(&u, 10, seg_r, items, 3, &selected);
        cp_ui_end(&u);
    }
    int kb_blue_pixels = 0;
    for (int y = 6; y <= 50; y++) {
        for (int x = 205; x <= 314; x++) {
            if (blue_excess(buf[y * 360 + x]) > 15) kb_blue_pixels++;
        }
    }
    CHECK(kb_blue_pixels > 0);

    cp_ui_dispose(&u);
    free(buf);
}

#ifdef _WIN32
typedef struct {
    int frames;
    int intermediate_frames;
    float last_val;
    bool settled;
} clock_anim_state;

static void clock_anim_frame(cp_ui *u, void *user) {
    clock_anim_state *s = user;
    s->frames++;
    u->theme.motion = 0.25f;
    float target = (s->frames == 1) ? 0.0f : 100.0f;
    float v = cp_animate_length(u, 42, target, 1.0f);
    if (v > 0.0f && v < 100.0f) s->intermediate_frames++;
    s->last_val = v;
    if (s->frames > 1 && v == 100.0f && !u->repaint) s->settled = true;
}

static void test_win32_frame_clock_animation(void) {
    clock_anim_state s = {0};
    cp_window_desc desc = {"Clock Anim", 120, 60, false, clock_anim_frame, &s};
    cp_window_options opts = cp_window_default_options();
    opts.unfocused = true;
    opts.skip_taskbar = true;
    opts.decorated = false;
    opts.resizable = false;
    cp_window *w = cp_window_open_ex(&desc, &opts);
    CHECK(w != NULL);
    if (!w) return;

    LARGE_INTEGER freq, t0, now;
    QueryPerformanceFrequency(&freq);
    QueryPerformanceCounter(&t0);
    cp_waker waker = cp_window_waker(w);
    CHECK(cp_wake(waker));
    while (cp_window_alive(w) && !s.settled) {
        if (cp_windows_step(true) <= 0) break;
        QueryPerformanceCounter(&now);
        double elapsed = (double)(now.QuadPart - t0.QuadPart) / (double)freq.QuadPart;
        if (elapsed > 2.0) break;
    }
    QueryPerformanceCounter(&now);
    double elapsed = (double)(now.QuadPart - t0.QuadPart) / (double)freq.QuadPart;
    CHECK(s.settled);
    CHECK(s.frames >= 5 && s.intermediate_frames >= 3);
    CHECK(elapsed >= 0.10 && elapsed <= 2.0);
    cp_window_destroy(w);
}
#endif

typedef struct {
    char last_text[128];
} capture_text_state;

static float capture_text_cb(void *user, cp_canvas *c, cp_rect r, const char *s, float size, uint32_t color, bool draw) {
    (void)c; (void)r; (void)size; (void)color;
    capture_text_state *st = user;
    if (draw && st && s) {
        size_t n = strlen(s);
        if (n >= sizeof(st->last_text)) n = sizeof(st->last_text) - 1;
        memcpy(st->last_text, s, n);
        st->last_text[n] = '\0';
    }
    if (!s) return 0.0f;
    float cps = 0.0f;
    for (const unsigned char *p = (const unsigned char *)s; *p; p++) {
        if ((*p & 0xc0u) != 0x80u) cps += 1.0f;
    }
    return cps * 8.0f;
}

static void test_focus_clears_on_empty_click_and_popup_dismiss(void) {
    uint32_t *buf = calloc(320 * 160, sizeof *buf);
    CHECK(buf != NULL);
    if (!buf) return;
    cp_canvas c;
    CHECK(cp_canvas_init(&c, buf, 320, 160, 320, 1.0f));
    cp_ui u;
    cp_ui_init(&u, fake_text, NULL);
    u.theme = cp_dark_theme();

    cp_color col = cp_color_hex(0x264383);
    bool open = false;
    cp_rect btn_r = {20, 20, 100, 32};
    cp_rect cp_r = {20, 70, 140, 32};

    /* Prime IDs */
    cp_ui_begin(&u, &c, NULL, 0.0f, 0.016f);
    cp_clear(&c, u.theme.background);
    cp_button(&u, 10, btn_r, "Click");
    cp_color_picker_button(&u, 20, cp_r, &col, &open, true);
    cp_ui_end(&u);

    /* Click button -> focuses id 10 without focus_visible */
    cp_input press_btn = {.mouse_x = 50.0f, .mouse_y = 36.0f, .pressed = true, .down = true};
    cp_ui_begin(&u, &c, &press_btn, 0.016f, 0.016f);
    cp_clear(&c, u.theme.background);
    cp_button(&u, 10, btn_r, "Click");
    cp_color_picker_button(&u, 20, cp_r, &col, &open, true);
    cp_ui_end(&u);
    CHECK(u.focus == 10 && !u.focus_visible);

    cp_input rel_btn = {.mouse_x = 50.0f, .mouse_y = 36.0f, .released = true};
    cp_ui_begin(&u, &c, &rel_btn, 0.032f, 0.016f);
    cp_clear(&c, u.theme.background);
    cp_button(&u, 10, btn_r, "Click");
    cp_color_picker_button(&u, 20, cp_r, &col, &open, true);
    cp_ui_end(&u);
    CHECK(u.focus == 10 && !u.focus_visible);

    /* Click empty background -> must clear focus */
    cp_input press_empty = {.mouse_x = 280.0f, .mouse_y = 140.0f, .pressed = true, .down = true};
    cp_ui_begin(&u, &c, &press_empty, 0.048f, 0.016f);
    cp_clear(&c, u.theme.background);
    cp_button(&u, 10, btn_r, "Click");
    cp_color_picker_button(&u, 20, cp_r, &col, &open, true);
    cp_ui_end(&u);
    CHECK(u.focus == 0 && !u.focus_visible);

    /* Click color picker trigger -> opens popup */
    cp_input press_cp = {.mouse_x = 80.0f, .mouse_y = 86.0f, .pressed = true, .down = true};
    cp_ui_begin(&u, &c, &press_cp, 0.064f, 0.016f);
    cp_clear(&c, u.theme.background);
    cp_button(&u, 10, btn_r, "Click");
    cp_color_picker_button(&u, 20, cp_r, &col, &open, true);
    cp_ui_end(&u);
    cp_input rel_cp = {.mouse_x = 80.0f, .mouse_y = 86.0f, .released = true};
    cp_ui_begin(&u, &c, &rel_cp, 0.080f, 0.016f);
    cp_clear(&c, u.theme.background);
    cp_button(&u, 10, btn_r, "Click");
    cp_color_picker_button(&u, 20, cp_r, &col, &open, true);
    cp_ui_end(&u);
    CHECK(open && !u.focus_visible);

    /* Dismiss popup by clicking outside -> must close, clear focus, and draw no blue ring on trigger */
    cp_ui_begin(&u, &c, &press_empty, 0.200f, 0.016f);
    cp_clear(&c, u.theme.background);
    cp_button(&u, 10, btn_r, "Click");
    cp_color_picker_button(&u, 20, cp_r, &col, &open, true);
    cp_ui_end(&u);
    CHECK(!open && u.focus == 0 && !u.focus_visible);

    for (int f = 0; f < 30 && u.repaint; f++) {
        cp_ui_begin(&u, &c, NULL, 0.216f + 0.016f * (float)f, 0.016f);
        cp_clear(&c, u.theme.background);
        cp_button(&u, 10, btn_r, "Click");
        cp_color_picker_button(&u, 20, cp_r, &col, &open, true);
        cp_ui_end(&u);
    }

    int trigger_ring_blue = 0;
    /* Check ring outside the color swatch (x = 46..164, y = 66..106) */
    for (int y = 66; y <= 106; y++) {
        for (int x = 46; x <= 164; x++) {
            if (blue_excess(buf[y * 320 + x]) > 15) trigger_ring_blue++;
        }
    }
    CHECK(trigger_ring_blue == 0);

    cp_ui_dispose(&u);
    free(buf);
}

static void test_edit_bullet_password_and_no_adornment_boxes(void) {
    uint32_t *buf = calloc(320 * 80, sizeof *buf);
    CHECK(buf != NULL);
    if (!buf) return;
    cp_canvas c;
    CHECK(cp_canvas_init(&c, buf, 320, 80, 320, 1.0f));
    capture_text_state st = {0};
    cp_ui u;
    cp_ui_init(&u, capture_text_cb, &st);
    u.theme = cp_dark_theme();

    char text[64] = "abc";
    cp_rect r = {10, 10, 220, 32};
    cp_edit_options opts = {.password = true, .revealable = true};

    cp_ui_begin(&u, &c, NULL, 0.0f, 0.016f);
    cp_clear(&c, u.theme.background);
    cp_text_input_ex(&u, 30, r, text, sizeof(text), opts);
    cp_ui_end(&u);

    CHECK(strcmp(st.last_text, "\xe2\x80\xa2\xe2\x80\xa2\xe2\x80\xa2") == 0);
    /* Reveal eye box top-left at x = 220 + 10 - 10 - 16 = 204, y = 18: no box border around adornment */
    CHECK(buf[18 * 320 + 204] == u.theme.surface);
    CHECK(buf[33 * 320 + 204] == u.theme.surface);

    /* Focus and backspace across 3-byte UTF-8 bullet mask -> cleanly removes 'c' */
    cp_input press = {.mouse_x = 120.0f, .mouse_y = 26.0f, .pressed = true, .down = true};
    cp_ui_begin(&u, &c, &press, 0.016f, 0.016f);
    cp_clear(&c, u.theme.background);
    cp_text_input_ex(&u, 30, r, text, sizeof(text), opts);
    cp_ui_end(&u);

    cp_input rel = {.mouse_x = 120.0f, .mouse_y = 26.0f, .released = true};
    cp_ui_begin(&u, &c, &rel, 0.032f, 0.016f);
    cp_clear(&c, u.theme.background);
    cp_text_input_ex(&u, 30, r, text, sizeof(text), opts);
    cp_ui_end(&u);

    cp_input bs = {.backspace = true};
    cp_ui_begin(&u, &c, &bs, 0.048f, 0.016f);
    cp_clear(&c, u.theme.background);
    bool edited = cp_text_input_ex(&u, 30, r, text, sizeof(text), opts);
    cp_ui_end(&u);
    CHECK(edited && strcmp(text, "ab") == 0);
    CHECK(strcmp(st.last_text, "\xe2\x80\xa2\xe2\x80\xa2") == 0);

    cp_ui_dispose(&u);
    free(buf);
}

static void test_popup_open_close_fade_animation(void) {
    uint32_t *buf = calloc(320 * 200, sizeof *buf);
    CHECK(buf != NULL);
    if (!buf) return;
    cp_canvas c;
    CHECK(cp_canvas_init(&c, buf, 320, 200, 320, 1.0f));
    cp_scene *scene = cp_scene_create();
    CHECK(scene != NULL);
    if (!scene) { free(buf); return; }
    cp_ui u;
    cp_ui_init(&u, fake_text, NULL);
    u.theme = cp_dark_theme();
    u.theme.motion = 0.2f;

    bool open = true;
    int open_fade_frames = 0;
    for (int f = 0; f < 30; f++) {
        float t = 0.016f * (float)(f + 1);
        cp_scene_begin(scene, &c);
        cp_ui_begin(&u, &c, NULL, t, 0.016f);
        cp_clear(&c, u.theme.background);
        cp_popup_token tok = cp_popup_begin(&u, 40, (cp_rect){40, 40, 120, 60}, &open, false);
        if (tok.open) {
            cp_fill_rect(&c, (cp_rect){40, 40, 120, 60}, 0xffffffff);
            cp_popup_end(&u, tok);
        }
        cp_ui_end(&u);
        cp_scene_stats st = {0};
        cp_scene_end(scene, &st);
        uint32_t px = buf[70 * 320 + 100];
        if (px != u.theme.background && px != 0xffffffff) open_fade_frames++;
        if (f > 5 && !u.repaint) break;
    }
    CHECK(open_fade_frames > 0);
    CHECK(buf[70 * 320 + 100] == 0xffffffff);

    /* Close popup -> must return tok.open == false yet keep painting fade-out from captured layer */
    open = false;
    int close_fade_frames = 0;
    for (int f = 0; f < 30; f++) {
        float t = 1.0f + 0.016f * (float)(f + 1);
        cp_scene_begin(scene, &c);
        cp_ui_begin(&u, &c, NULL, t, 0.016f);
        cp_clear(&c, u.theme.background);
        cp_popup_token tok = cp_popup_begin(&u, 40, (cp_rect){40, 40, 120, 60}, &open, false);
        CHECK(!tok.open);
        cp_ui_end(&u);
        cp_scene_stats st = {0};
        cp_scene_end(scene, &st);
        uint32_t px = buf[70 * 320 + 100];
        if (px != u.theme.background) close_fade_frames++;
        if (f > 5 && !u.repaint) break;
    }
    CHECK(close_fade_frames > 0);
    CHECK(!u.repaint && buf[70 * 320 + 100] == u.theme.background);

    cp_ui_dispose(&u);
    cp_scene_dispose(scene);
    free(buf);
}

static void test_widget_sizing_helpers_and_kbd(void) {
    uint32_t *buf = calloc(200 * 80, sizeof *buf);
    CHECK(buf != NULL);
    if (!buf) return;
    cp_canvas c;
    CHECK(cp_canvas_init(&c, buf, 200, 80, 200, 1.0f));
    cp_ui u;
    cp_ui_init(&u, fake_text, NULL);
    u.theme = cp_dark_theme();

    cp_size bsz = cp_badge_size(&u, "Active");
    cp_size ksz = cp_kbd_size(&u, "Ctrl+S");
    cp_size bt_m = cp_button_size(&u, "OK", (cp_button_options){0});
    cp_size bt_s = cp_button_size(&u, "OK", (cp_button_options){.size = CP_SIZE_SMALL});
    cp_size bt_l = cp_button_size(&u, "OK", (cp_button_options){.size = CP_SIZE_LARGE});
    cp_size tg_m = cp_toggle_size(&u, "Bold", (cp_toggle_options){0});
    cp_size cp_a = cp_color_picker_size(&u, true);
    cp_size cp_noa = cp_color_picker_size(&u, false);
    cp_size sw = cp_switch_size(&u, "WiFi");
    cp_size cb = cp_checkbox_size(&u, "Agree");
    cp_size rd = cp_radio_size(&u, "Option");

    CHECK(bsz.h >= u.theme.font_size_sm + 6.0f && bsz.h < u.theme.control_height);
    CHECK(ksz.h >= u.theme.font_size_sm + 4.0f && ksz.h < u.theme.control_height);
    CHECK(fabsf(bt_m.h - cp_control_height(u.theme, CP_SIZE_MEDIUM)) < 0.5f);
    CHECK(bt_s.h < bt_m.h && bt_l.h > bt_m.h);
    CHECK(fabsf(tg_m.h - cp_control_height(u.theme, CP_SIZE_MEDIUM)) < 0.5f);
    CHECK(fabsf(cp_a.h - u.theme.control_height) < 0.5f && cp_a.w > cp_noa.w);
    CHECK(sw.w > 40.0f && sw.h >= 20.0f);
    CHECK(cb.w > 40.0f && cb.h >= 18.0f);
    CHECK(rd.w > 40.0f && rd.h >= 18.0f);

    cp_ui_begin(&u, &c, NULL, 0.0f, 0.016f);
    cp_clear(&c, u.theme.background);
    cp_kbd(&u, (cp_rect){10, 10, ksz.w, ksz.h}, "Ctrl+S");
    cp_ui_end(&u);
    /* cp_kbd is a flat t.hover pill with no hollow border */
    CHECK(buf[13 * 200 + 13] == u.theme.hover);

    cp_ui_dispose(&u);
    free(buf);
}

static void test_accordion_right_chevron_and_header_align(void) {
    uint32_t *buf = calloc(280 * 140, sizeof *buf);
    CHECK(buf != NULL);
    if (!buf) return;
    cp_canvas c;
    CHECK(cp_canvas_init(&c, buf, 280, 140, 280, 1.0f));
    cp_ui u;
    cp_ui_init(&u, fake_text, NULL);
    u.theme = cp_dark_theme();
    u.theme.motion = 0.0f;

    const char *labels[2] = {"A", "B"};
    const char *bodies[2] = {"Body A", "Body B"};
    int open = 0;

    cp_ui_begin(&u, &c, NULL, 0.0f, 0.016f);
    cp_clear(&c, u.theme.background);
    cp_accordion_ex(&u, 90, (cp_rect){10, 10, 260, 120}, labels, bodies, 2, &open);
    cp_ui_end(&u);

    /* Left side of header (x=10..20) must have no chevron pixels; right side (x=240..265) has chevron */
    int left_ink = 0, right_ink = 0;
    for (int y = 16; y <= 38; y++) {
        for (int x = 10; x <= 20; x++) {
            if (buf[y * 280 + x] != u.theme.background) left_ink++;
        }
        for (int x = 240; x <= 265; x++) {
            if (buf[y * 280 + x] != u.theme.background) right_ink++;
        }
    }
    CHECK(left_ink == 0);
    CHECK(right_ink > 0);
    /* Body compacts cleanly and separator sits directly above header 1 (y = 10 + 36 + 28 = 74) */
    CHECK(buf[74 * 280 + 140] == u.theme.border);

    cp_ui_dispose(&u);
    free(buf);
}

static void noop_cell_cb(cp_ui *u, size_t row, size_t col, cp_rect r, void *user) {
    (void)u; (void)row; (void)col; (void)r; (void)user;
}

static void test_table_header_style_dividers_and_corners(void) {
    uint32_t *buf = calloc(360 * 140, sizeof *buf);
    CHECK(buf != NULL);
    if (!buf) return;
    cp_canvas c;
    CHECK(cp_canvas_init(&c, buf, 360, 140, 360, 1.0f));
    cp_ui u;
    cp_ui_init(&u, fake_text, NULL);
    u.theme = cp_dark_theme();
    u.theme.motion = 0.0f;

    cp_table_column cols[3] = {
        {"Name", 120, true, true, CP_CELL_START, 0, 0},
        {"Value", 100, false, true, CP_CELL_END, 0, 0},
        {"Status", 0, false, false, CP_CELL_START, 0, 0}
    };
    cp_sort sort = {0, CP_SORT_NONE};
    float scroll = 0.0f;
    cp_table_options opts = cp_table_default_options();
    opts.sort = &sort;
    opts.striped = false;

    cp_ui_begin(&u, &c, NULL, 0.0f, 0.016f);
    cp_clear(&c, u.theme.background);
    cp_table_ex(&u, 95, (cp_rect){10, 10, 340, 120}, cols, 3, 2, 28, &scroll, opts, noop_cell_cb, NULL);
    cp_ui_end(&u);

    /* Top outer corner at (10,10) stays background (rounded radius preserved, no flat fill bleed); top border at x=180,y=10 is t.border */
    CHECK(buf[10 * 360 + 10] == u.theme.background);
    CHECK(buf[10 * 360 + 180] == u.theme.border);
    /* Header interior uses t.background rather than t.surface, and separator below header at y=37 (10+28-1) is t.border */
    CHECK(buf[20 * 360 + 90] == u.theme.background);
    CHECK(buf[37 * 360 + 180] == u.theme.border);
    /* Vertical divider on resizable column boundary (r.x=10, col0 width=120 -> x=130, y=20) */
    CHECK(buf[20 * 360 + 130] == u.theme.border);

    /* Click first column header -> sorts ascending without triggering keyboard focus_visible and draws ArrowUp next to text (x < 90) */
    cp_input click = {.mouse_x = 40.0f, .mouse_y = 20.0f, .pressed = true, .down = true};
    cp_ui_begin(&u, &c, &click, 0.016f, 0.016f);
    cp_clear(&c, u.theme.background);
    cp_table_ex(&u, 95, (cp_rect){10, 10, 340, 120}, cols, 3, 2, 28, &scroll, opts, noop_cell_cb, NULL);
    cp_ui_end(&u);
    cp_input rel = {.mouse_x = 40.0f, .mouse_y = 20.0f, .released = true};
    cp_ui_begin(&u, &c, &rel, 0.032f, 0.016f);
    cp_clear(&c, u.theme.background);
    cp_table_result tr = cp_table_ex(&u, 95, (cp_rect){10, 10, 340, 120}, cols, 3, 2, 28, &scroll, opts, noop_cell_cb, NULL);
    cp_ui_end(&u);
    CHECK(tr.sort_changed && sort.column == 0 && sort.direction == CP_SORT_ASCENDING && !u.focus_visible);

    int arrow_near_label = 0;
    for (int y = 16; y <= 32; y++) {
        for (int x = 50; x <= 75; x++) {
            if (buf[y * 360 + x] != u.theme.background) arrow_near_label++;
        }
    }
    CHECK(arrow_near_label > 0);

    cp_ui_dispose(&u);
    free(buf);
}

static void test_table_hover_clip_and_border_corners(void) {
    uint32_t *buf = calloc(360 * 160, sizeof(uint32_t));
    CHECK(buf != NULL);
    if (!buf) return;
    cp_canvas c;
    CHECK(cp_canvas_init(&c, buf, 360, 160, 360, 1.0f));
    cp_ui u;
    cp_ui_init(&u, fake_text, NULL);
    u.theme.motion = 0.0f;

    cp_table_column cols[2] = {
        {"Name", 160.0f, true, false, CP_CELL_START, 0, 0},
        {"Role", 180.0f, true, false, CP_CELL_START, 0, 0}
    };
    cp_sort sort = {0, CP_SORT_NONE};
    float scroll = 0.0f;
    cp_table_options opts = cp_table_default_options();
    opts.sort = &sort;
    cp_rect r = {10, 10, 340, 120};

    /* Hover row 0 (header is y=10..38, row 0 is y=38..66) */
    cp_input hov0 = {.mouse_x = 80.0f, .mouse_y = 50.0f};
    cp_ui_begin(&u, &c, &hov0, 0.016f, 0.016f);
    cp_clear(&c, u.theme.background);
    cp_table_ex(&u, 96, r, cols, 2, 3, 28, &scroll, opts, noop_cell_cb, NULL);
    cp_ui_end(&u);

    /* Outer corner stays background, left/right 1px border intact, hover interior painted */
    CHECK(buf[10 * 360 + 10] == u.theme.background);
    CHECK(buf[10 * 360 + 349] == u.theme.background);
    CHECK(buf[129 * 360 + 10] == u.theme.background);
    CHECK(buf[50 * 360 + 10] == u.theme.border);
    CHECK(buf[50 * 360 + 349] == u.theme.border);
    CHECK(buf[50 * 360 + 15] != u.theme.background && buf[50 * 360 + 15] != u.theme.border);

    cp_ui_dispose(&u);
    free(buf);
}

static void test_tree_icons_and_chevron(void) {
    uint32_t *with_icon = calloc(320 * 120, sizeof(uint32_t));
    uint32_t *no_icon = calloc(320 * 120, sizeof(uint32_t));
    CHECK(with_icon && no_icon);
    if (!with_icon || !no_icon) { free(with_icon); free(no_icon); return; }
    cp_canvas c1, c2;
    CHECK(cp_canvas_init(&c1, with_icon, 320, 120, 320, 1.0f));
    CHECK(cp_canvas_init(&c2, no_icon, 320, 120, 320, 1.0f));
    cp_ui u1, u2;
    cp_ui_init(&u1, fake_text, NULL);
    cp_ui_init(&u2, fake_text, NULL);
    u1.theme.motion = 0.0f;
    u2.theme.motion = 0.0f;

    cp_tree_item items_icon[2] = {
        {1, "src", 0, true, true, false, "Folder"},
        {2, "main.c", 1, false, false, false, "File"}
    };
    cp_tree_item items_plain[2] = {
        {1, "src", 0, true, true, false, NULL},
        {2, "main.c", 1, false, false, false, NULL}
    };
    float sc1 = 0.0f, sc2 = 0.0f;
    cp_rect r = {10, 10, 300, 100};

    cp_ui_begin(&u1, &c1, NULL, 0.016f, 0.016f);
    cp_clear(&c1, u1.theme.background);
    cp_tree(&u1, 97, r, items_icon, 2, 28.0f, &sc1);
    cp_ui_end(&u1);

    cp_ui_begin(&u2, &c2, NULL, 0.016f, 0.016f);
    cp_clear(&c2, u2.theme.background);
    cp_tree(&u2, 97, r, items_plain, 2, 28.0f, &sc2);
    cp_ui_end(&u2);

    /* Icon region on row 0 (x=32..48, y=14..32) has drawn icon pixels only when .icon != NULL */
    int icon_px = 0, plain_px = 0;
    for (int y = 14; y <= 32; y++) {
        for (int x = 32; x <= 48; x++) {
            if (with_icon[y * 320 + x] != u1.theme.background) icon_px++;
            if (no_icon[y * 320 + x] != u2.theme.background) plain_px++;
        }
    }
    CHECK(icon_px > plain_px);

    cp_ui_dispose(&u1);
    cp_ui_dispose(&u2);
    free(with_icon);
    free(no_icon);
}

static void test_hover_card_non_modal_and_bridge(void) {
    uint32_t *buf = calloc(400 * 300, sizeof(uint32_t));
    CHECK(buf != NULL);
    if (!buf) return;
    cp_canvas c;
    CHECK(cp_canvas_init(&c, buf, 400, 300, 400, 1.0f));
    cp_ui u;
    cp_ui_init(&u, fake_text, NULL);
    u.theme.motion = 0.0f;

    cp_rect trigger = {20, 20, 100, 32};
    cp_rect sibling = {150, 20, 90, 32};
    cp_input over_trig = {.mouse_x = 50, .mouse_y = 32};

    cp_ui_begin(&u, &c, &over_trig, 0.0f, 0.016f);
    cp_hover_card_token t = cp_hover_card_begin(&u, 98, trigger, 160, 80, 0.05f, 0.1f);
    cp_hover_card_end(&u, t);
    cp_ui_end(&u);

    cp_ui_begin(&u, &c, &over_trig, 0.1f, 0.016f);
    t = cp_hover_card_begin(&u, 98, trigger, 160, 80, 0.05f, 0.1f);
    CHECK(t.popup.open && u.modal_id == 0);
    cp_hover_card_end(&u, t);
    cp_ui_end(&u);

    /* Pointer in the 4px bridge gap (y = 54) keeps hover card open without flicker */
    cp_input bridge = {.mouse_x = 50, .mouse_y = 54};
    cp_ui_begin(&u, &c, &bridge, 0.3f, 0.2f);
    t = cp_hover_card_begin(&u, 98, trigger, 160, 80, 0.05f, 0.1f);
    CHECK(t.popup.open);
    cp_hover_card_end(&u, t);
    cp_ui_end(&u);

    /* Sibling button remains clickable even while hover card was just open */
    cp_input sib_click = {.mouse_x = 180, .mouse_y = 32, .pressed = true, .released = true};
    cp_ui_begin(&u, &c, &sib_click, 0.32f, 0.016f);
    t = cp_hover_card_begin(&u, 98, trigger, 160, 80, 0.05f, 0.1f);
    cp_hover_card_end(&u, t);
    bool sib_clicked = cp_button(&u, 99, sibling, "Sib");
    cp_ui_end(&u);
    CHECK(sib_clicked);

    cp_ui_dispose(&u);
    free(buf);
}

static void test_scrollbar_autohide_and_elliptical_radial(void) {
    uint32_t *buf = calloc(300 * 200, sizeof(uint32_t));
    CHECK(buf != NULL);
    if (!buf) return;
    cp_canvas c;
    CHECK(cp_canvas_init(&c, buf, 300, 200, 300, 1.0f));
    cp_ui u;
    cp_ui_init(&u, fake_text, NULL);
    u.theme.motion = 0.2f;

    float off = 0.0f;
    cp_rect sr = {10, 10, 140, 100};
    cp_scroll_options opt = {.smooth_wheel = true};

    /* Idle pointer outside: no solid opaque track bar drawn at right edge */
    cp_ui_begin(&u, &c, NULL, 0.0f, 0.016f);
    cp_clear(&c, u.theme.background);
    cp_scroll_token tok = cp_scroll_begin_ex(&u, 100, sr, 400.0f, &off, opt);
    cp_scroll_end(&u, tok);
    cp_ui_end(&u);
    CHECK(buf[50 * 300 + 145] == u.theme.background);

    /* Hovering over scroll region reveals overlay thumb without a full-height opaque track */
    cp_input hov = {.mouse_x = 144, .mouse_y = 25};
    cp_ui_begin(&u, &c, &hov, 0.1f, 0.1f);
    cp_clear(&c, u.theme.background);
    tok = cp_scroll_begin_ex(&u, 100, sr, 400.0f, &off, opt);
    cp_scroll_end(&u, tok);
    cp_ui_end(&u);
    CHECK(buf[20 * 300 + 144] != u.theme.background && buf[105 * 300 + 144] == u.theme.background);

    /* Elliptical radial gradient hits end stop on both x and y semi-axes */
    cp_clear(&c, 0xff000000);
    cp_color_stop stops[2] = {{0.0f, 0xffff0000}, {1.0f, 0xff0000ff}};
    cp_gradient rg = {CP_GRADIENT_RADIAL, {100.0f, 60.0f}, {180.0f, 100.0f}, stops, 2};
    float z[4] = {0, 0, 0, 0};
    cp_fill_gradient(&c, (cp_rect){20, 20, 160, 80}, z, &rg);
    CHECK(((buf[60 * 300 + 100] >> 16) & 0xffu) > 0xf0u && (buf[60 * 300 + 100] & 0xffu) < 0x10u);
    CHECK((buf[60 * 300 + 179] & 0xffu) > 0xf0u);
    CHECK((buf[99 * 300 + 100] & 0xffu) > 0xf0u);

    cp_ui_dispose(&u);
    free(buf);
}

static void test_idle_glide_overlay_reorder_and_cursors(void) {
    uint32_t *buf = calloc(360 * 240, sizeof(uint32_t));
    CHECK(buf != NULL);
    if (!buf) return;
    cp_canvas c;
    CHECK(cp_canvas_init(&c, buf, 360, 240, 360, 1.0f));
    cp_ui u;
    cp_ui_init(&u, fake_text, NULL);
    u.theme = cp_dark_theme();
    u.theme.motion = 0.2f;

    /* Scrollable table (50 rows): 4 rounded corners stay background, all 4 borders intact, hover spans full interior width across overlay bar */
    cp_table_column cols[2] = {
        {"Name", 160.0f, true, false, CP_CELL_START, 0, 0},
        {"Role", 0.0f, true, false, CP_CELL_START, 0, 0}
    };
    cp_sort sort = {0, CP_SORT_NONE};
    float tscroll = 0.0f;
    cp_table_options opts = cp_table_default_options();
    opts.sort = &sort;
    cp_rect tr = {10, 10, 340, 120};
    cp_input thov = {.mouse_x = 80.0f, .mouse_y = 50.0f};
    cp_ui_begin(&u, &c, &thov, 0.016f, 0.016f);
    cp_clear(&c, u.theme.background);
    cp_table_ex(&u, 101, tr, cols, 2, 50, 28, &tscroll, opts, noop_cell_cb, NULL);
    cp_ui_end(&u);
    CHECK(buf[10 * 360 + 10] == u.theme.background);
    CHECK(buf[10 * 360 + 349] == u.theme.background);
    CHECK(buf[129 * 360 + 10] == u.theme.background);
    CHECK(buf[129 * 360 + 349] == u.theme.background);
    CHECK(buf[10 * 360 + 180] == u.theme.border);
    CHECK(buf[129 * 360 + 180] == u.theme.border);
    CHECK(buf[50 * 360 + 10] == u.theme.border);
    CHECK(buf[50 * 360 + 349] == u.theme.border);
    CHECK(buf[50 * 360 + 340] != u.theme.background);

    /* Wheel notch from idle (dt == 0.0f) starts smooth glide instead of snapping to 40 immediately */
    float s_off = 0.0f;
    cp_rect sr = {10, 140, 180, 80};
    cp_scroll_options sopt = {.smooth_wheel = true, .overlay_bar = true};
    cp_ui_begin(&u, &c, NULL, 1.0f, 0.0f);
    cp_scroll_token tok = cp_scroll_begin_ex(&u, 102, sr, 500.0f, &s_off, sopt);
    cp_scroll_end(&u, tok);
    cp_ui_end(&u);

    cp_input sw = {.mouse_x = 60, .mouse_y = 170, .wheel = -1.0f};
    cp_ui_begin(&u, &c, &sw, 1.5f, 0.0f);
    tok = cp_scroll_begin_ex(&u, 102, sr, 500.0f, &s_off, sopt);
    cp_scroll_end(&u, tok);
    cp_ui_end(&u);
    CHECK(s_off == 0.0f && u.repaint);
    for (int f = 0; f < 16; f++) {
        cp_ui_begin(&u, &c, NULL, 1.5f + 0.016f * (f + 1), 0.016f);
        tok = cp_scroll_begin_ex(&u, 102, sr, 500.0f, &s_off, sopt);
        cp_scroll_end(&u, tok);
        cp_ui_end(&u);
    }
    CHECK(s_off > 35.0f);

    /* Rust-aligned cursors: button stays Arrow, combobox text area uses Text and chevron uses Pointer */
    cp_input hb = {.mouse_x = 250, .mouse_y = 155};
    cp_ui_begin(&u, &c, &hb, 2.0f, 0.016f);
    cp_button(&u, 103, (cp_rect){220, 140, 80, 32}, "Click");
    cp_ui_end(&u);
    CHECK(u.cursor == CP_CURSOR_ARROW);

    const char *items_cb[2] = {"A", "B"};
    size_t csel = 0;
    bool copen = false;
    char qbuf[16] = "";
    cp_input hc = {.mouse_x = 250, .mouse_y = 195};
    cp_ui_begin(&u, &c, &hc, 2.1f, 0.016f);
    cp_combobox(&u, 104, (cp_rect){220, 180, 80, 32}, items_cb, 2, &csel, &copen, qbuf, sizeof qbuf);
    cp_ui_end(&u);
    CHECK(u.cursor == CP_CURSOR_TEXT);

    cp_input hchev = {.mouse_x = 290, .mouse_y = 195};
    cp_ui_begin(&u, &c, &hchev, 2.15f, 0.016f);
    cp_combobox(&u, 104, (cp_rect){220, 180, 80, 32}, items_cb, 2, &csel, &copen, qbuf, sizeof qbuf);
    cp_ui_end(&u);
    CHECK(u.cursor == CP_CURSOR_POINTER);

    /* Reorderable hover sets Grab, drag sets Grabbing and clamps cleanly inside list */
    int ritems[4] = {1, 2, 3, 4};
    float roff = 0.0f;
    cp_rect rrect = {10, 10, 180, 200};
    cp_input rhov = {.mouse_x = 40, .mouse_y = 25};
    cp_ui_begin(&u, &c, &rhov, 2.2f, 0.016f);
    cp_reorderable(&u, 105, rrect, 4, 30.0f, &roff, reorder_row, ritems);
    cp_ui_end(&u);
    CHECK(u.cursor == CP_CURSOR_GRAB);

    cp_input rpress = {.mouse_x = 40, .mouse_y = 25, .pressed = true, .down = true};
    cp_ui_begin(&u, &c, &rpress, 2.3f, 0.016f);
    cp_reorderable(&u, 105, rrect, 4, 30.0f, &roff, reorder_row, ritems);
    cp_ui_end(&u);
    CHECK(u.cursor == CP_CURSOR_GRABBING);

    cp_input rfar = {.mouse_x = 40, .mouse_y = 400, .down = true};
    cp_ui_begin(&u, &c, &rfar, 2.4f, 0.016f);
    cp_reorder_result rres = cp_reorderable(&u, 105, rrect, 4, 30.0f, &roff, reorder_row, ritems);
    cp_ui_end(&u);
    CHECK(rres.moved && rres.to == 3 && u.cursor == CP_CURSOR_GRABBING);

    cp_ui_dispose(&u);
    free(buf);
}

static void test_color_picker_bars_textarea_drag_and_table_bar_top(void) {
    uint32_t *buf = calloc(360 * 280, sizeof(uint32_t));
    uint32_t *snap = calloc(360 * 280, sizeof(uint32_t));
    CHECK(buf && snap);
    if (!buf || !snap) { free(buf); free(snap); return; }
    cp_canvas c;
    CHECK(cp_canvas_init(&c, buf, 360, 280, 360, 1.0f));
    cp_ui u;
    cp_ui_init(&u, fake_text, NULL);
    u.theme = cp_dark_theme();
    u.theme.motion = 0.0f;

    /* 1. Color picker: rainbow Hue bar, checkerboard alpha bar, and hex box */
    cp_color col = {0.2f, 0.5f, 0.9f, 0.5f};
    cp_rect cr = {10, 10, 224, 222};
    cp_ui_begin(&u, &c, NULL, 0.0f, 0.016f);
    cp_clear(&c, u.theme.background);
    cp_color_picker(&u, 110, cr, &col);
    cp_ui_end(&u);
    /* With cr={10,10,224,222}, hex_h=24, bars_total=32+24+24=80 -> sv_h=142, hue_y=160..176 (pill 163..173), alpha_y=184..200 (pill 187..197) */
    uint32_t hue_l = buf[168 * 360 + 20];
    uint32_t hue_m = buf[168 * 360 + 85];
    CHECK(((hue_l >> 16) & 0xffu) > 200 && ((hue_m >> 8) & 0xffu) > 200);
    /* Checkerboard alpha pill at x=20 vs x=25 on low-alpha left end has differing luma squares */
    CHECK(buf[192 * 360 + 20] != buf[192 * 360 + 25]);

    /* 2. Multiline textarea scrollbar can be grabbed and dragged on right edge */
    char text[512] = "l01\nl02\nl03\nl04\nl05\nl06\nl07\nl08\nl09\nl10\nl11\nl12\nl13\nl14";
    cp_edit_options opt = {.multiline = true, .wrap = true};
    cp_rect tar = {10, 10, 200, 80};
    cp_ui_begin(&u, &c, NULL, 0.1f, 0.016f);
    cp_text_input_ex(&u, 111, tar, text, sizeof text, opt);
    cp_ui_end(&u);
    memcpy(snap, buf, 360 * 280 * sizeof(uint32_t));

    cp_input ta_press = {.mouse_x = 204.0f, .mouse_y = 20.0f, .pressed = true, .down = true};
    cp_ui_begin(&u, &c, &ta_press, 0.12f, 0.016f);
    cp_text_input_ex(&u, 111, tar, text, sizeof text, opt);
    cp_ui_end(&u);
    CHECK(u.active != cp_ui_id(&u, 111) && u.active != 0 && u.cursor == CP_CURSOR_ARROW);

    cp_input ta_drag = {.mouse_x = 204.0f, .mouse_y = 75.0f, .down = true};
    cp_ui_begin(&u, &c, &ta_drag, 0.14f, 0.016f);
    cp_text_input_ex(&u, 111, tar, text, sizeof text, opt);
    cp_ui_end(&u);
    CHECK(memcmp(snap, buf, 360 * 280 * sizeof(uint32_t)) != 0);

    /* 3. Scrollable table: translucent hover stays BELOW overlay scrollbar thumb */
    cp_table_column cols[2] = {
        {"Name", 160.0f, true, false, CP_CELL_START, 0, 0},
        {"Role", 0.0f, true, false, CP_CELL_START, 0, 0}
    };
    cp_sort sort = {0, CP_SORT_NONE};
    float tscroll = 0.0f;
    cp_table_options topts = cp_table_default_options();
    topts.sort = &sort;
    cp_rect tr = {10, 100, 340, 120};
    cp_input thov = {.mouse_x = 342.0f, .mouse_y = 140.0f};
    cp_ui_begin(&u, &c, &thov, 0.2f, 0.016f);
    cp_clear(&c, u.theme.background);
    cp_table_ex(&u, 112, tr, cols, 2, 50, 28, &tscroll, topts, noop_cell_cb, NULL);
    cp_ui_end(&u);
    /* Hover row pixel (200, 140) is translucent hover (< pure opaque hover), while thumb pixel (342, 140) is visibly brighter on top */
    uint32_t hov_px = buf[140 * 360 + 200];
    uint32_t bar_px = buf[140 * 360 + 342];
    CHECK((hov_px & 0xffu) > (u.theme.background & 0xffu) && (hov_px & 0xffu) < (u.theme.hover & 0xffu));
    CHECK((bar_px & 0xffu) > ((hov_px & 0xffu) + 20u));

    cp_ui_dispose(&u);
    free(snap);
    free(buf);
}

static void noop_reorder_row(cp_ui *u, size_t index, cp_rect r, void *user) {
    (void)u;
    (void)index;
    (void)r;
    (void)user;
}

static void test_tree_selection_accordion_gap_reorder_slop_and_tooltips(void) {
    uint32_t *buf = calloc(400u * 320u, sizeof(uint32_t));
    CHECK(buf != NULL);
    if (!buf) return;
    cp_canvas c;
    CHECK(cp_canvas_init(&c, buf, 400, 320, 400, 1.0f));
    cp_ui u;
    cp_ui_init(&u, fake_text, NULL);
    u.theme = cp_dark_theme();

    /* 1. Tree view selected row draws blue accent tint + 1px background gap between rows */
    cp_tree_item tree_items[2] = {
        {.key = 1, .label = "src", .depth = 0, .branch = true, .open = true, .selected = true, .icon = "folder-open"},
        {.key = 2, .label = "main.c", .depth = 1, .branch = false, .open = false, .selected = false, .icon = "file"}
    };
    cp_rect tree_rect = {10, 10, 220, 80};
    float tree_off = 0.0f;
    for (int f = 0; f < 25; ++f) {
        cp_input inp = {0};
        cp_ui_begin(&u, &c, &inp, (float)f * 0.02f, 0.02f);
        cp_clear(&c, u.theme.background);
        cp_tree(&u, 901, tree_rect, tree_items, 2, 28.0f, &tree_off);
        cp_ui_end(&u);
    }
    /* Row 0 pill is y=[11..37]; selected accent tint in dark theme has blue > red */
    uint32_t tree_sel_px = buf[24 * 400 + 210];
    uint8_t sel_r = (uint8_t)(tree_sel_px >> 16), sel_b = (uint8_t)tree_sel_px;
    CHECK(sel_b > sel_r);
    /* 1px bottom gap at y=37 (y=10+28-1) and top gap at y=38 remain background */
    CHECK(buf[37 * 400 + 210] == u.theme.background);
    CHECK(buf[38 * 400 + 210] == u.theme.background);

    /* 2. Accordion hovered header keeps breathing room away from separator line at y=74 */
    const char *acc_labels[2] = {"One", "Two"};
    const char *acc_bodies[2] = {"Body", "Two body"};
    int open_acc = 0;
    cp_rect acc_rect = {10, 10, 260, 120};
    for (int f = 0; f < 20; ++f) {
        cp_input hov = {.mouse_x = 120.0f, .mouse_y = 90.0f};
        cp_ui_begin(&u, &c, &hov, 0.5f + (float)f * 0.02f, 0.02f);
        cp_clear(&c, u.theme.background);
        cp_accordion_ex(&u, 902, acc_rect, acc_labels, acc_bodies, 2, &open_acc);
        cp_ui_end(&u);
    }
    /* Separator sits at y=74; y=76 is inside the 4px gap above the hover pill; y=90 is hovered */
    CHECK(buf[74 * 400 + 140] == u.theme.border);
    CHECK(buf[76 * 400 + 140] == u.theme.background);
    CHECK(buf[90 * 400 + 140] != u.theme.background);

    /* 3. Reorderable cursor is CP_CURSOR_GRAB on hover and >=4px slop before visual lift/swap */
    cp_rect rr = {10, 10, 220, 100};
    float roff = 0.0f;
    cp_input rhov = {.mouse_x = 80.0f, .mouse_y = 26.0f};
    cp_ui_begin(&u, &c, &rhov, 1.0f, 0.016f);
    cp_clear(&c, u.theme.background);
    cp_reorderable(&u, 903, rr, 3, 32.0f, &roff, noop_reorder_row, NULL);
    cp_ui_end(&u);
    CHECK(u.cursor == CP_CURSOR_GRAB);

    cp_input rpress = {.mouse_x = 80.0f, .mouse_y = 26.0f, .pressed = true, .down = true};
    cp_ui_begin(&u, &c, &rpress, 1.02f, 0.016f);
    cp_clear(&c, u.theme.background);
    cp_reorder_result rres0 = cp_reorderable(&u, 903, rr, 3, 32.0f, &roff, noop_reorder_row, NULL);
    cp_ui_end(&u);
    CHECK(rres0.dragging && !rres0.moved);
    /* Still within <4px slop: moving by 2px must stay un-lifted */
    cp_input rslop = {.mouse_x = 80.0f, .mouse_y = 28.0f, .down = true};
    cp_ui_begin(&u, &c, &rslop, 1.04f, 0.016f);
    cp_clear(&c, u.theme.background);
    cp_reorder_result rres1 = cp_reorderable(&u, 903, rr, 3, 32.0f, &roff, noop_reorder_row, NULL);
    cp_ui_end(&u);
    CHECK(!rres1.moved);

    /* Moving past 4px slop and crossing row center reorders cleanly */
    cp_input rdrag = {.mouse_x = 80.0f, .mouse_y = 86.0f, .down = true};
    cp_ui_begin(&u, &c, &rdrag, 1.06f, 0.016f);
    cp_clear(&c, u.theme.background);
    cp_reorder_result rres2 = cp_reorderable(&u, 903, rr, 3, 32.0f, &roff, noop_reorder_row, NULL);
    cp_ui_end(&u);
    CHECK(rres2.moved && rres2.from == 0 && rres2.to == 2);

    /* Holding lifted card at top edge casts unclipped soft shadow outside scroll bounds (y<10, x<10) */
    for (int f = 0; f < 10; ++f) {
        cp_input rtop = {.mouse_x = 80.0f, .mouse_y = 26.0f, .down = true};
        cp_ui_begin(&u, &c, &rtop, 1.08f + (float)f * 0.02f, 0.02f);
        cp_clear(&c, u.theme.background);
        cp_reorderable(&u, 903, rr, 3, 32.0f, &roff, noop_reorder_row, NULL);
        cp_ui_end(&u);
    }
    CHECK(buf[8 * 400 + 80] != u.theme.background);
    CHECK(buf[24 * 400 + 6] != u.theme.background);

    /* Release drag */
    cp_input rrel = {.mouse_x = 80.0f, .mouse_y = 74.0f, .released = true};
    cp_ui_begin(&u, &c, &rrel, 1.08f, 0.016f);
    cp_clear(&c, u.theme.background);
    cp_reorderable(&u, 903, rr, 3, 32.0f, &roff, noop_reorder_row, NULL);
    cp_ui_end(&u);

    /* 4. Compact tooltip appears after delay on hover, hides when mouse down */
    double num = 42.0;
    cp_rect num_r = {20, 20, 120, 32};
    /* Plus stepper sits at right edge of num_r (~x=125, y=36) */
    cp_input thov1 = {.mouse_x = 125.0f, .mouse_y = 36.0f};
    cp_ui_begin(&u, &c, &thov1, 2.0f, 0.016f);
    cp_clear(&c, u.theme.background);
    cp_number_input(&u, 904, num_r, &num, 0.0, 100.0, 1.0);
    cp_ui_end(&u);
    for (int f = 0; f < 5; ++f) {
        cp_input thov2 = {.mouse_x = 125.0f, .mouse_y = 36.0f};
        cp_ui_begin(&u, &c, &thov2, 2.6f + (float)f * 0.05f, 0.15f);
        cp_clear(&c, u.theme.background);
        cp_number_input(&u, 904, num_r, &num, 0.0, 100.0, 1.0);
        cp_ui_end(&u);
    }
    /* Tooltip renders below num_r centered near x=125, y=56..96 using bright theme.tooltip */
    int tip_pixels = 0;
    for (int y = 56; y < 96; ++y) {
        for (int x = 80; x < 180; ++x) {
            if ((buf[y * 400 + x] & 0xffu) > 200u) tip_pixels++;
        }
    }
    CHECK(tip_pixels > 40);

    cp_input tdown = {.mouse_x = 125.0f, .mouse_y = 36.0f, .down = true};
    cp_ui_begin(&u, &c, &tdown, 2.95f, 0.05f);
    cp_clear(&c, u.theme.background);
    cp_number_input(&u, 904, num_r, &num, 0.0, 100.0, 1.0);
    cp_ui_end(&u);
    int tip_pixels_down = 0;
    for (int y = 56; y < 96; ++y) {
        for (int x = 80; x < 180; ++x) {
            if (buf[y * 400 + x] == u.theme.tooltip) tip_pixels_down++;
        }
    }
    CHECK(tip_pixels_down == 0);

    /* 5. ColorPicker popup renders cleanly with Consolas small hex input */
    cp_color col = {0.31f, 0.54f, 1.0f, 1.0f};
    bool copen = true;
    cp_input cinp = {0};
    cp_ui_begin(&u, &c, &cinp, 3.1f, 0.016f);
    cp_clear(&c, u.theme.background);
    cp_color_picker_button(&u, 905, (cp_rect){20, 20, 140, 32}, &col, &copen, true);
    cp_ui_end(&u);
    CHECK(copen);

    cp_ui_dispose(&u);
    free(buf);
}

static void scroll_table_cell_cb(cp_ui *u, size_t row, size_t col, cp_rect r, void *user) {
    (void)user;
    char buf[32];
    if (col == 0) snprintf(buf, sizeof buf, "Item-%06zu", row);
    else snprintf(buf, sizeof buf, "%.2f", (double)row * 1.25);
    cp_table_text(u, (cp_rect){r.x + 8.0f, r.y, fmaxf(r.w - 16.0f, 1.0f), r.h}, buf, u->theme.text);
}

static void test_table_scroll_cache_reuse_on_smooth_wheel(void) {
    const float scales[2] = {1.0f, 1.25f};
    for (int si = 0; si < 2; ++si) {
        float scale = scales[si];
        int pw = (int)(480.0f * scale), ph = (int)(320.0f * scale);
        uint32_t *buf = calloc((size_t)pw * (size_t)ph, sizeof(uint32_t));
        CHECK(buf != NULL);
        if (!buf) return;
        cp_canvas c;
        CHECK(cp_canvas_init(&c, buf, pw, ph, pw, scale));
        cp_scene *sc = cp_scene_create();
        CHECK(sc != NULL);
        cp_ui u;
        cp_ui_init(&u, fake_text, NULL);
        u.theme = cp_dark_theme();

        cp_table_column cols[2] = {
            {"Name", 0, true, true, CP_CELL_START, 0, 0},
            {"Value", 110, false, true, CP_CELL_END, 0, 0}
        };
        cp_table_options opts = cp_table_default_options();
        opts.striped = false;
        float offset = 0.0f;
        /* Deliberately non-integer-scaled rect at 1.25x (13 * 1.25 = 16.25) */
        cp_rect tr = {13.0f, 17.0f, 440.0f, 240.0f};
        uint64_t reused = 0, fallbacks = 0;

        for (int f = 0; f < 10; ++f) {
            cp_input inp = {.mouse_x = 120.0f, .mouse_y = 100.0f};
            if (f == 1) inp.wheel = -1.0f;
            cp_scene_begin(sc, &c);
            cp_ui_begin(&u, &c, &inp, (float)f * 0.016f, 0.016f);
            cp_clear(&c, u.theme.background);
            cp_table_ex(&u, 910 + (uint64_t)si, tr, cols, 2, 100000, 28.0f, &offset, opts, scroll_table_cell_cb, NULL);
            cp_ui_end(&u);
            cp_scene_stats st = {0};
            cp_scene_end(sc, &st);
            if (f >= 1) {
                reused += st.scroll_reused;
                fallbacks += st.scroll_fallbacks;
            }
        }
        CHECK(offset >= 39.0f);
        CHECK(reused >= 8 && fallbacks == 0);

        cp_ui_dispose(&u);
        cp_scene_dispose(sc);
        free(buf);
    }
}

static void test_touchpad_fractional_wheel_and_wheel_time_glide(void) {
    int pw = 480, ph = 320;
    uint32_t *buf = calloc((size_t)pw * (size_t)ph, sizeof(uint32_t));
    CHECK(buf != NULL);
    if (!buf) return;
    cp_canvas c;
    CHECK(cp_canvas_init(&c, buf, pw, ph, pw, 1.0f));
    cp_scene *sc = cp_scene_create();
    CHECK(sc != NULL);
    cp_ui u;
    cp_ui_init(&u, fake_text, NULL);
    u.theme = cp_dark_theme();
    u.theme.motion = 0.2f;

    cp_table_column cols[2] = {
        {"Name", 0, true, true, CP_CELL_START, 0, 0},
        {"Value", 110, false, true, CP_CELL_END, 0, 0}
    };
    cp_table_options opts = cp_table_default_options();
    opts.striped = false;
    cp_rect tr = {12.0f, 12.0f, 440.0f, 240.0f};

    /* 1. Fractional touchpad delta scrolls immediately in 1 frame with no multi-frame glide. */
    float frac_offset = 0.0f;
    for (int f = 0; f < 4; ++f) {
        cp_input inp = {.mouse_x = 200.0f, .mouse_y = 180.0f};
        if (f == 1) {
            inp.wheel = -0.25f;
            inp.wheel_time = 0.011f;
        }
        cp_scene_begin(sc, &c);
        cp_ui_begin(&u, &c, &inp, (float)f * 0.016f, 0.016f);
        cp_clear(&c, u.theme.background);
        cp_table_ex(&u, 920, tr, cols, 2, 100000, 28.0f, &frac_offset, opts, scroll_table_cell_cb, NULL);
        cp_ui_end(&u);
        cp_scene_end(sc, NULL);
        if (f == 1) CHECK(fabsf(frac_offset - 10.0f) < 1e-3f);
        if (f >= 2) CHECK(fabsf(frac_offset - 10.0f) < 1e-3f);
    }

    /* 2. Multi-notch run with wheel_time and interior cursor hover: monotonic + cache reuse. */
    float glide_offset = 0.0f, prev_offset = 0.0f;
    uint64_t reused = 0, fallbacks = 0;
    for (int f = 0; f < 25; ++f) {
        cp_input inp = {.mouse_x = 200.0f, .mouse_y = 180.0f};
        float now = (float)f * 0.011f;
        if (f == 1 || f == 4 || f == 7) {
            inp.wheel = -1.0f;
            inp.wheel_time = now - 0.004f;
        }
        cp_scene_begin(sc, &c);
        cp_ui_begin(&u, &c, &inp, now, 0.011f);
        cp_clear(&c, u.theme.background);
        cp_table_ex(&u, 921, tr, cols, 2, 100000, 28.0f, &glide_offset, opts, scroll_table_cell_cb, NULL);
        cp_ui_end(&u);
        cp_scene_stats st = {0};
        cp_scene_end(sc, &st);
        CHECK(glide_offset >= prev_offset);
        if (f == 1) CHECK(glide_offset > 0.0f);
        prev_offset = glide_offset;
        if (f >= 1) {
            reused += st.scroll_reused;
            fallbacks += st.scroll_fallbacks;
        }
    }
    CHECK(glide_offset >= 119.0f);
    CHECK(reused >= 18 && fallbacks == 0);

    cp_ui_dispose(&u);
    cp_scene_dispose(sc);
    free(buf);
}

static void test_touchpad_direct_manipulation_scroll_px(void) {
#ifdef _WIN32
    cp_touchpad_tracker trk;
    cp_touchpad_tracker_init(&trk);
    cp_touchpad_tracker_begin(&trk);
    cp_touchpad_tracker_content(&trk, 1.0005f, 0.0f, -12.0f);
    cp_touchpad_tracker_content(&trk, 1.0008f, 0.0f, -20.5f);
    cp_touchpad_motion m = {0};
    CHECK(cp_touchpad_tracker_take(&trk, &m));
    CHECK(m.began);
    CHECK(fabsf(m.pan_x) < 1e-4f && fabsf(m.pan_y - (-20.5f)) < 1e-3f);
    CHECK(fabsf(m.zoom - 1.0f) < 1e-4f);

    /* Pinch supersedes pan on significant scale delta, and end() reports away=true & resets. */
    cp_touchpad_tracker_content(&trk, 1.25f, 4.0f, -25.0f);
    CHECK(cp_touchpad_tracker_take(&trk, &m));
    CHECK(!m.began && fabsf(m.zoom - 1.25f) < 1e-4f && fabsf(m.pan_y) < 1e-4f);
    CHECK(cp_touchpad_tracker_end(&trk));
    CHECK(!cp_touchpad_tracker_end(&trk));
#endif

    int pw = 960, ph = 640;
    uint32_t *buf = calloc((size_t)pw * (size_t)ph, sizeof(uint32_t));
    CHECK(buf != NULL);
    if (!buf) return;
    cp_canvas c;
    CHECK(cp_canvas_init(&c, buf, pw, ph, pw, 2.0f));
    cp_scene *sc = cp_scene_create();
    CHECK(sc != NULL);
    cp_ui u;
    cp_ui_init(&u, fake_text, NULL);
    u.theme = cp_dark_theme();

    cp_table_column cols[2] = {
        {"Name", 0, true, true, CP_CELL_START, 0, 0},
        {"Value", 110, false, true, CP_CELL_END, 0, 0}
    };
    cp_table_options opts = cp_table_default_options();
    opts.striped = false;
    cp_rect tr = {12.0f, 12.0f, 440.0f, 240.0f};
    const float deltas[10] = {12.4f, 11.1f, 9.6f, 8.0f, 6.2f, 4.5f, 2.9f, 1.6f, 0.7f, 0.2f};
    float expected_sum = 0.0f;
    for (int i = 0; i < 10; ++i) expected_sum += deltas[i];

    float offset = 0.0f, prev = 0.0f, prev_step = 100.0f;
    uint64_t reused = 0, fallbacks = 0;
    for (int f = 0; f <= 10; ++f) {
        cp_input inp = {.mouse_x = 120.0f, .mouse_y = 100.0f};
        if (f >= 1) inp.scroll_px_y = deltas[f - 1];
        cp_scene_begin(sc, &c);
        cp_ui_begin(&u, &c, &inp, (float)f * 0.011f, 0.011f);
        cp_clear(&c, u.theme.background);
        cp_table_ex(&u, 930, tr, cols, 2, 100000, 28.0f, &offset, opts, scroll_table_cell_cb, NULL);
        cp_ui_end(&u);
        cp_scene_stats st = {0};
        cp_scene_end(sc, &st);
        if (f >= 1) {
            float step = offset - prev;
            CHECK(step > 0.0f && step <= prev_step + 1e-4f);
            prev_step = step;
            prev = offset;
            reused += st.scroll_reused;
            fallbacks += st.scroll_fallbacks;
        }
    }
    CHECK(fabsf(offset - expected_sum) < 1e-3f);
    CHECK(reused >= 8 && fallbacks == 0);

    cp_ui_dispose(&u);
    cp_scene_dispose(sc);
    free(buf);
}

static void reorder_gap_fill_row(cp_ui *u, size_t idx, cp_rect r, void *user) {
    (void)idx; (void)user;
    cp_fill_rect(u->canvas, r, u->theme.surface);
}

static void test_combobox_inline_checkmarks_and_reorder_gap(void) {
    uint32_t *buf = calloc(360 * 320, sizeof *buf);
    CHECK(buf != NULL);
    if (!buf) return;
    cp_canvas c;
    CHECK(cp_canvas_init(&c, buf, 360, 320, 360, 1.0f));
    cp_ui u;
    cp_ui_init(&u, fake_text, NULL);
    u.theme = cp_dark_theme();
    u.theme.motion = 0.0f;

    /* 1. Accordion body stays compact even when given a tall container */
    const char *acc_l[2] = {"CPU rendered?", "Zero GPU?"};
    const char *acc_b[2] = {"Every pixel is drawn by the CPU.", "No GPU."};
    int acc_open = 0;
    cp_ui_begin(&u, &c, NULL, 0.0f, 0.016f);
    cp_clear(&c, u.theme.background);
    cp_accordion_ex(&u, 1100, (cp_rect){10, 10, 300, 220}, acc_l, acc_b, 2, &acc_open);
    cp_ui_end(&u);
    CHECK(buf[74 * 360 + 140] == u.theme.border);
    CHECK(buf[160 * 360 + 140] == u.theme.background);

    /* 2. Reorderable with gap leaves gap pixels at background and stays flush-left */
    float roff = 0.0f;
    cp_input rhov = {0};
    cp_ui_begin(&u, &c, &rhov, 0.016f, 0.016f);
    cp_clear(&c, u.theme.background);
    cp_reorderable_ex(&u, 1101, (cp_rect){10, 10, 200, 160}, 3, 36.0f, &roff,
        (cp_reorder_options){.gap = 4.0f}, reorder_gap_fill_row, NULL);
    cp_ui_end(&u);
    CHECK(buf[20 * 360 + 10] == u.theme.surface);
    CHECK(buf[20 * 360 + 9] == u.theme.background);
    CHECK(buf[47 * 360 + 100] == u.theme.background);
    CHECK(buf[52 * 360 + 10] == u.theme.surface);

    /* 3. Inline-editable Combobox: compact popup height, blue checkmark, live typing filter & Escape */
    const char *zones[3] = {"UTC", "Tehran (IRST)", "CET"};
    size_t zsel = 0;
    bool zopen = false;
    char query[64] = "";
    cp_rect cmb_r = {10, 10, 240, 32};

    /* Frame 1: closed, syncs query to selected label */
    cp_ui_begin(&u, &c, NULL, 0.032f, 0.016f);
    cp_clear(&c, u.theme.background);
    cp_combobox(&u, 1102, cmb_r, zones, 3, &zsel, &zopen, query, sizeof query);
    cp_ui_end(&u);
    CHECK(strcmp(query, "UTC") == 0);
    CHECK(!zopen);

    /* Frame 2: click trigger text area -> opens popup with compact height (3 * 28 + 8 = 92) */
    cp_input clk = {.mouse_x = 60.0f, .mouse_y = 26.0f, .pressed = true, .released = true};
    cp_ui_begin(&u, &c, &clk, 0.048f, 0.016f);
    cp_clear(&c, u.theme.background);
    cp_combobox(&u, 1102, cmb_r, zones, 3, &zsel, &zopen, query, sizeof query);
    cp_ui_end(&u);
    CHECK(zopen);

    /* Frame 3: render open popup and check height & accent checkmark on first row ("UTC") */
    cp_ui_begin(&u, &c, NULL, 0.064f, 0.016f);
    cp_clear(&c, u.theme.background);
    cp_combobox(&u, 1102, cmb_r, zones, 3, &zsel, &zopen, query, sizeof query);
    cp_ui_end(&u);
    /* Popup starts at y = 46 with height 92 (bottom 138): y=160 must remain empty background */
    CHECK(buf[160 * 360 + 100] == u.theme.background);
    /* Blue checkmark appears near right edge of selected row 0 (popup right x=250, pad=4, row pad=8 -> x=228..238, y=50..78) */
    int check_blue = 0;
    for (int y = 50; y < 78; y++) {
        for (int x = 225; x < 245; x++) {
            if (blue_excess(buf[y * 360 + x]) > 20) check_blue++;
        }
    }
    CHECK(check_blue > 0);
    /* While focused/open, selected "UTC" shows blue selection inside trigger box */
    int sel_blue_open = 0;
    for (int y = 18; y < 34; y++) {
        for (int x = 22; x < 46; x++) {
            if (blue_excess(buf[y * 360 + x]) > 20) sel_blue_open++;
        }
    }
    CHECK(sel_blue_open > 0);

    /* Clicking outside closes popup, clears focus, and hides selection highlight immediately */
    cp_input out_click = {.mouse_x = 320.0f, .mouse_y = 280.0f, .pressed = true, .released = true};
    cp_ui_begin(&u, &c, &out_click, 0.070f, 0.016f);
    cp_clear(&c, u.theme.background);
    cp_combobox(&u, 1102, cmb_r, zones, 3, &zsel, &zopen, query, sizeof query);
    cp_ui_end(&u);
    cp_ui_begin(&u, &c, NULL, 0.072f, 0.016f);
    cp_clear(&c, u.theme.background);
    cp_combobox(&u, 1102, cmb_r, zones, 3, &zsel, &zopen, query, sizeof query);
    cp_ui_end(&u);
    CHECK(!zopen && u.focus == 0);
    int sel_blue_unfocused = 0;
    for (int y = 16; y < 36; y++) {
        for (int x = 18; x < 60; x++) {
            if (blue_excess(buf[y * 360 + x]) > 15) sel_blue_unfocused++;
        }
    }
    CHECK(sel_blue_unfocused == 0);

    /* Re-click trigger text area to select all again before typing filter */
    cp_ui_begin(&u, &c, &clk, 0.074f, 0.016f);
    cp_clear(&c, u.theme.background);
    cp_combobox(&u, 1102, cmb_r, zones, 3, &zsel, &zopen, query, sizeof query);
    cp_ui_end(&u);
    CHECK(zopen);

    /* Frame 4: typing "teh" replaces selected "UTC", shrinks popup height, then Enter chooses "Tehran (IRST)" */
    cp_input type_in = {0};
    strcpy(type_in.text, "teh");
    type_in.key_count = 1;
    type_in.keys[0] = (cp_key_event){.key = 't'};
    cp_ui_begin(&u, &c, &type_in, 0.080f, 0.016f);
    cp_clear(&c, u.theme.background);
    cp_combobox(&u, 1102, cmb_r, zones, 3, &zsel, &zopen, query, sizeof query);
    cp_ui_end(&u);
    CHECK(strcmp(query, "teh") == 0);
    /* Shrunk to 1 row (36px tall, y=46..82): y=100 is empty background now */
    CHECK(buf[100 * 360 + 100] == u.theme.background);

    cp_input enter_in = {0};
    enter_in.key_count = 1;
    enter_in.keys[0] = (cp_key_event){.key = CP_KEY_ENTER};
    cp_ui_begin(&u, &c, &enter_in, 0.096f, 0.016f);
    cp_clear(&c, u.theme.background);
    CHECK(cp_combobox(&u, 1102, cmb_r, zones, 3, &zsel, &zopen, query, sizeof query));
    cp_ui_end(&u);
    CHECK(zsel == 1 && !zopen);
    CHECK(strcmp(query, "Tehran (IRST)") == 0);

    /* 4. Re-open, type query, Escape restores chosen label and closes popup */
    cp_ui_begin(&u, &c, &clk, 0.112f, 0.016f);
    cp_clear(&c, u.theme.background);
    cp_combobox(&u, 1102, cmb_r, zones, 3, &zsel, &zopen, query, sizeof query);
    cp_ui_end(&u);
    CHECK(zopen);

    cp_ui_begin(&u, &c, &type_in, 0.128f, 0.016f);
    cp_clear(&c, u.theme.background);
    cp_combobox(&u, 1102, cmb_r, zones, 3, &zsel, &zopen, query, sizeof query);
    cp_ui_end(&u);
    CHECK(strcmp(query, "teh") == 0);

    cp_input esc_in = {.escape = true};
    cp_ui_begin(&u, &c, &esc_in, 0.144f, 0.016f);
    cp_clear(&c, u.theme.background);
    cp_combobox(&u, 1102, cmb_r, zones, 3, &zsel, &zopen, query, sizeof query);
    cp_ui_end(&u);
    CHECK(!zopen);
    CHECK(strcmp(query, "Tehran (IRST)") == 0);

    /* 5. Select also draws accent checkmark on selected row */
    size_t ssel = 0;
    bool sopen = true;
    cp_ui_begin(&u, &c, NULL, 0.160f, 0.016f);
    cp_clear(&c, u.theme.background);
    cp_select(&u, 1103, cmb_r, zones, 3, &ssel, &sopen);
    cp_ui_end(&u);
    int sel_check_blue = 0;
    for (int y = 50; y < 78; y++) {
        for (int x = 225; x < 245; x++) {
            if (blue_excess(buf[y * 360 + x]) > 20) sel_check_blue++;
        }
    }
    CHECK(sel_check_blue > 0);

    cp_ui_dispose(&u);
    free(buf);
}

#ifdef _WIN32
static void paint_parallel_scene(cp_canvas *c, cp_dw_text *dw, uint32_t tint) {
    cp_font_desc font = {"Segoe UI", 400, false};
    cp_clear(c, 0xff18181bu);
    for (int i = 0; i < 20; i++) {
        float x = (float)(16 + (i % 4) * 155);
        float y = (float)(16 + (i / 4) * 96);
        float radii[4] = {6.0f, 6.0f, 6.0f, 6.0f};
        cp_round_rect(c, (cp_rect){x, y, 140.0f, 80.0f}, radii, 0xff27272au + (uint32_t)(i * 0x010101u));
        float adv = 0.0f;
        char label[32];
        snprintf(label, sizeof label, "Row %d item", i);
        cp_dw_text_draw(dw, &font, c, (cp_rect){x + 8.0f, y + 8.0f, 124.0f, 24.0f}, label, 14.0f, tint, true, &adv);
    }
}

static void test_parallel_pool_full_frame_and_shared_text(void) {
    const int W = 640, H = 520;
    size_t bytes = (size_t)W * (size_t)H * sizeof(uint32_t);
    uint32_t *buf_auto = calloc((size_t)W * (size_t)H, sizeof(uint32_t));
    uint32_t *buf_serial = calloc((size_t)W * (size_t)H, sizeof(uint32_t));
    CHECK(buf_auto && buf_serial);
    if (!buf_auto || !buf_serial) { free(buf_auto); free(buf_serial); return; }

    cp_dw_text *dw = cp_dw_text_create();
    cp_scene *sc_auto = cp_scene_create();
    cp_scene *sc_serial = cp_scene_create();
    CHECK(dw && sc_auto && sc_serial);
    if (dw && sc_auto && sc_serial) {
        cp_scene_set_threads(sc_auto, 0);
        cp_scene_set_threads(sc_serial, 1);

        cp_canvas c_auto, c_serial;
        CHECK(cp_canvas_init(&c_auto, buf_auto, W, H, W, 1.0f));
        CHECK(cp_canvas_init(&c_serial, buf_serial, W, H, W, 1.0f));

        /* Frame 0 warms text runs, frame 1 hits cached runs in parallel under shared lock */
        for (int f = 0; f < 2; f++) {
            uint32_t tint = f == 0 ? 0xfff4f4f5u : 0xff60a5fau;
            cp_scene_invalidate(sc_auto);
            CHECK(cp_scene_begin(sc_auto, &c_auto));
            paint_parallel_scene(&c_auto, dw, tint);
            cp_scene_stats st_auto = {0};
            CHECK(cp_scene_end(sc_auto, &st_auto));

            cp_scene_invalidate(sc_serial);
            CHECK(cp_scene_begin(sc_serial, &c_serial));
            paint_parallel_scene(&c_serial, dw, tint);
            cp_scene_stats st_serial = {0};
            CHECK(cp_scene_end(sc_serial, &st_serial));

            CHECK(memcmp(buf_auto, buf_serial, bytes) == 0);
            if (f == 1 && GetActiveProcessorCount(ALL_PROCESSOR_GROUPS) > 1) {
                CHECK(st_auto.workers > 1 && st_auto.workers <= 4);
            }
            CHECK(st_serial.workers == 1);
        }

        cp_scene_workers_trim();
        CHECK(cp_scene_workers_stats().objects == 0);
    }

    cp_scene_dispose(sc_auto);
    cp_scene_dispose(sc_serial);
    cp_dw_text_destroy(dw);
    free(buf_auto);
    free(buf_serial);
}
#endif

int main(void) {
    test_gradients_and_borders();
    test_segmented();
    test_hover_card();
    test_reorderable();
    test_smooth_wheel_and_gutter();
    test_textarea_scrollbar_and_menu();
    test_accordion_ex();
    test_overlay_ordering();
    test_toast_dark_card_and_close();
    test_calendar_ex_features();
    test_optical_cap_centering();
    test_textarea_rtl_alignment();
    test_segmented_no_extra_border_and_focus_visible();
    test_focus_clears_on_empty_click_and_popup_dismiss();
    test_edit_bullet_password_and_no_adornment_boxes();
    test_popup_open_close_fade_animation();
    test_widget_sizing_helpers_and_kbd();
    test_accordion_right_chevron_and_header_align();
    test_table_header_style_dividers_and_corners();
    test_table_hover_clip_and_border_corners();
    test_tree_icons_and_chevron();
    test_hover_card_non_modal_and_bridge();
    test_scrollbar_autohide_and_elliptical_radial();
    test_idle_glide_overlay_reorder_and_cursors();
    test_color_picker_bars_textarea_drag_and_table_bar_top();
    test_tree_selection_accordion_gap_reorder_slop_and_tooltips();
    test_table_scroll_cache_reuse_on_smooth_wheel();
    test_touchpad_fractional_wheel_and_wheel_time_glide();
    test_touchpad_direct_manipulation_scroll_px();
    test_combobox_inline_checkmarks_and_reorder_gap();
#ifdef _WIN32
    test_win32_frameless_and_monitors();
    test_win32_frame_clock_animation();
    test_parallel_pool_full_frame_and_shared_text();
#endif
    printf("phase3 upstream parity checks=%d failures=%d\n", checks, failures);
    return failures ? 1 : 0;
}
