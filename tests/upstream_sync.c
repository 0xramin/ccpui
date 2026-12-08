#include "c_port.h"
#include "c_port_access.h"
#include "c_port_draw.h"
#include "c_port_edit.h"
#include "c_port_effects.h"
#include "c_port_scene.h"
#include "c_port_style.h"
#include "c_port_table.h"
#include "c_port_widgets.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int checks, failures;
#define CHECK(x) do { checks++; if (!(x)) { if (failures < 30) fprintf(stderr, "FAIL line=%d: %s\n", __LINE__, #x); failures++; } } while (0)

typedef struct {
    char saw_family[128];
    bool saw_draw;
    bool saw_consolas;
} font_probe;

static float probe_text(void *user, cp_canvas *c, cp_rect r, const char *s, float size, uint32_t color, bool draw) {
    (void)c; (void)r; (void)size; (void)color;
    font_probe *p = user;
    if (p && draw && s && *s) p->saw_draw = true;
    return s ? (float)strlen(s) * 8.0f : 0.0f;
}

static bool probe_font(void *user, const cp_font_desc *f) {
    font_probe *p = user;
    if (p && f) {
        strncpy(p->saw_family, f->family, sizeof(p->saw_family) - 1);
        p->saw_family[sizeof(p->saw_family) - 1] = 0;
        if (strcmp(f->family, "Consolas") == 0) p->saw_consolas = true;
    }
    return true;
}

static void clear_buf(uint32_t *px, int n, uint32_t col) {
    for (int i = 0; i < n; i++) px[i] = col;
}

static int count_non_bg(const uint32_t *px, int w, int h, int x0, int y0, int x1, int y1, uint32_t bg) {
    int c = 0;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > w) x1 = w;
    if (y1 > h) y1 = h;
    for (int y = y0; y < y1; y++) {
        for (int x = x0; x < x1; x++) {
            if (px[y * w + x] != bg) c++;
        }
    }
    return c;
}

static void test_icon_and_rule_snapping(void) {
    uint32_t buf[120 * 120];
    const uint32_t bg = 0xff101216u;
    const float scales[] = {1.0f, 1.25f, 1.5f, 2.0f};
    const char *names[] = {"Home", "Search", "Settings", "Check", "Close"};
    for (size_t si = 0; si < sizeof scales / sizeof scales[0]; si++) {
        cp_canvas c;
        CHECK(cp_canvas_init(&c, buf, 120, 120, 120, scales[si]));
        for (size_t ni = 0; ni < sizeof names / sizeof names[0]; ni++) {
            clear_buf(buf, 120 * 120, bg);
            const cp_icon *ic = cp_icon_find(names[ni]);
            CHECK(ic != NULL);
            CHECK(cp_icon_draw_snapped(&c, ic, (cp_rect){10.3f, 12.7f, 16.0f, 16.0f}, 0xffffffffu));
            int inside = count_non_bg(buf, 120, 120, 0, 0, 120, 120, bg);
            CHECK(inside > 0);
            int max_px = (int)ceilf(32.0f * scales[si]);
            int outside = count_non_bg(buf, 120, 120, max_px, max_px, 120, 120, bg);
            CHECK(outside == 0);
        }
    }

    /* Separators at fractional coordinates under 1.5x scale should have identical 1-2px crisp thickness */
    cp_canvas c;
    CHECK(cp_canvas_init(&c, buf, 120, 120, 120, 1.5f));
    cp_ui u;
    cp_ui_init(&u, probe_text, NULL);
    cp_input in = {0};
    cp_ui_begin(&u, &c, &in, 0.0f, 0.016f);
    cp_separator(&u, (cp_rect){4.0f, 10.2f, 50.0f, 1.0f});
    cp_separator(&u, (cp_rect){4.0f, 20.6f, 50.0f, 1.0f});
    cp_vertical_separator(&u, (cp_rect){60.2f, 4.0f, 5.0f, 40.0f});
    cp_ui_end(&u);
    int rows1 = 0, rows2 = 0, vcols = 0;
    for (int y = 10; y < 22; y++) {
        if (buf[y * 120 + 20] == u.theme.border) rows1++;
    }
    for (int y = 26; y < 38; y++) {
        if (buf[y * 120 + 20] == u.theme.border) rows2++;
    }
    for (int x = 85; x < 105; x++) {
        if (buf[20 * 120 + x] == u.theme.border) vcols++;
    }
    CHECK(rows1 == 1 && rows2 == 1 && vcols == 1);
    cp_ui_dispose(&u);
}

static void test_response_focus_release_clear_and_menu_escape(void) {
    uint32_t buf[300 * 200];
    cp_canvas c;
    CHECK(cp_canvas_init(&c, buf, 300, 200, 300, 1.0f));
    cp_ui u;
    cp_ui_init(&u, probe_text, NULL);

    cp_rect rA = {10, 10, 80, 30}, rB = {100, 10, 80, 30};

    /* 1. Focus A via click */
    cp_input in = {.mouse_x = 20, .mouse_y = 20, .pressed = true, .down = true, .released = true};
    cp_ui_begin(&u, &c, &in, 0.0f, 0.016f);
    cp_response a = cp_respond(&u, 10, rA);
    cp_response b = cp_respond(&u, 11, rB);
    cp_ui_end(&u);
    CHECK(a.clicked && a.focused && !a.lost_focus && a.released);
    CHECK(!b.focused && !b.lost_focus && !b.released);

    /* 2. Press inside B and release outside B -> released=true, clicked=false; A sees lost_focus */
    in = (cp_input){.mouse_x = 120, .mouse_y = 20, .pressed = true, .down = true};
    cp_ui_begin(&u, &c, &in, 0.05f, 0.016f);
    a = cp_respond(&u, 10, rA);
    b = cp_respond(&u, 11, rB);
    cp_ui_end(&u);
    CHECK(b.focused && !b.released);

    in = (cp_input){.mouse_x = 250, .mouse_y = 150, .released = true};
    cp_ui_begin(&u, &c, &in, 0.10f, 0.016f);
    a = cp_respond(&u, 10, rA);
    b = cp_respond(&u, 11, rB);
    cp_ui_end(&u);
    CHECK(!a.focused && a.lost_focus);
    CHECK(b.released && !b.clicked && b.focused);

    /* 3. Cancel release -> released=false */
    in = (cp_input){.mouse_x = 120, .mouse_y = 20, .pressed = true, .down = true};
    cp_ui_begin(&u, &c, &in, 0.12f, 0.016f);
    b = cp_respond(&u, 11, rB);
    cp_ui_end(&u);
    in = (cp_input){.mouse_x = 120, .mouse_y = 20, .released = true, .cancel = true};
    cp_ui_begin(&u, &c, &in, 0.14f, 0.016f);
    b = cp_respond(&u, 11, rB);
    cp_ui_end(&u);
    CHECK(!b.released && !b.clicked);

    /* 4. cp_ui_clear_focus drops focus and triggers lost_focus, but leaves open modal popups alone */
    in = (cp_input){0};
    cp_ui_begin(&u, &c, &in, 0.20f, 0.016f);
    cp_ui_clear_focus(&u);
    a = cp_respond(&u, 10, rA);
    b = cp_respond(&u, 11, rB);
    cp_ui_end(&u);
    CHECK(!b.focused && b.lost_focus && u.focus == 0);

    bool pop_open = true;
    in = (cp_input){.mouse_x = 40, .mouse_y = 40, .pressed = true, .down = true, .released = true};
    cp_ui_begin(&u, &c, &in, 0.22f, 0.016f);
    cp_popup_token pt = cp_popup_begin(&u, 50, (cp_rect){20, 20, 120, 80}, &pop_open, true);
    cp_respond(&u, 51, (cp_rect){30, 30, 60, 24});
    if (pt.open) cp_popup_end(&u, pt);
    cp_ui_end(&u);
    uint64_t pop_focus = u.focus;
    CHECK(pop_focus != 0);

    /* Calling clear_focus outside popup while modal is active keeps popup focus */
    in = (cp_input){0};
    cp_ui_begin(&u, &c, &in, 0.24f, 0.016f);
    cp_ui_clear_focus(&u);
    pt = cp_popup_begin(&u, 50, (cp_rect){20, 20, 120, 80}, &pop_open, true);
    cp_respond(&u, 51, (cp_rect){30, 30, 60, 24});
    if (pt.open) cp_popup_end(&u, pt);
    cp_ui_end(&u);
    CHECK(u.focus == pop_focus);
    pop_open = false;
    in = (cp_input){0};
    cp_ui_begin(&u, &c, &in, 0.26f, 0.016f);
    pt = cp_popup_begin(&u, 50, (cp_rect){20, 20, 120, 80}, &pop_open, true);
    if (pt.open) cp_popup_end(&u, pt);
    cp_ui_end(&u);

    /* 5. Escape on text input edit menu closes menu and keeps focus in text input */
    char text[64] = "hello";
    in = (cp_input){.mouse_x = 30, .mouse_y = 75, .secondary_released = true};
    cp_ui_begin(&u, &c, &in, 0.30f, 0.016f);
    cp_text_input(&u, 70, (cp_rect){10, 60, 180, 32}, text, sizeof text);
    cp_ui_end(&u);
    uint64_t edit_id = cp_ui_id(&u, 70);
    CHECK(u.modal_id != 0);

    in = (cp_input){.escape = true};
    cp_ui_begin(&u, &c, &in, 0.32f, 0.016f);
    cp_text_input(&u, 70, (cp_rect){10, 60, 180, 32}, text, sizeof text);
    cp_ui_end(&u);
    CHECK(u.focus == edit_id && u.modal_id == 0);

    cp_ui_dispose(&u);
}

static void test_tabs_ex(void) {
    uint32_t buf[400 * 120];
    cp_canvas c;
    CHECK(cp_canvas_init(&c, buf, 400, 120, 400, 1.0f));
    cp_ui u;
    cp_ui_init(&u, probe_text, NULL);

    const char *labels[] = {"Alpha", "Beta", "Gamma"};
    bool disabled[] = {false, true, false};
    size_t sel = 0;

    /* Disabled tab ignores click */
    cp_input in = {.mouse_x = 150, .mouse_y = 16, .pressed = true, .down = true, .released = true};
    cp_ui_begin(&u, &c, &in, 0.0f, 0.016f);
    cp_tabs_result res = cp_tabs_ex(&u, 100, (cp_rect){0, 0, 300, 32}, labels, 3, &sel, (cp_tabs_options){.closable = true, .disabled = disabled});
    cp_ui_end(&u);
    CHECK(!res.changed && sel == 0 && res.closed == SIZE_MAX);

    /* Right arrow skips disabled tab 1 -> selects tab 2 */
    in = (cp_input){.mouse_x = 30, .mouse_y = 16, .pressed = true, .down = true, .released = true};
    cp_ui_begin(&u, &c, &in, 0.02f, 0.016f);
    cp_tabs_ex(&u, 100, (cp_rect){0, 0, 300, 32}, labels, 3, &sel, (cp_tabs_options){.closable = true, .disabled = disabled});
    cp_ui_end(&u);

    in = (cp_input){.right = true};
    cp_ui_begin(&u, &c, &in, 0.04f, 0.016f);
    res = cp_tabs_ex(&u, 100, (cp_rect){0, 0, 300, 32}, labels, 3, &sel, (cp_tabs_options){.closable = true, .disabled = disabled});
    cp_ui_end(&u);
    CHECK(res.changed && sel == 2);

    /* Close button on tab 0 (rect {0..100}: close_r at {80..96, 8..24}) */
    in = (cp_input){.mouse_x = 88, .mouse_y = 16, .pressed = true, .down = true, .released = true};
    cp_ui_begin(&u, &c, &in, 0.06f, 0.016f);
    res = cp_tabs_ex(&u, 100, (cp_rect){0, 0, 300, 32}, labels, 3, &sel, (cp_tabs_options){.closable = true, .disabled = disabled});
    cp_ui_end(&u);
    CHECK(res.closed == 0 && sel == 2);

    /* Middle click on tab 2 closes it; disabled tab 1 ignores middle click */
    in = (cp_input){.mouse_x = 150, .mouse_y = 16, .middle_released = true};
    cp_ui_begin(&u, &c, &in, 0.08f, 0.016f);
    res = cp_tabs_ex(&u, 100, (cp_rect){0, 0, 300, 32}, labels, 3, &sel, (cp_tabs_options){.closable = true, .disabled = disabled});
    cp_ui_end(&u);
    CHECK(res.closed == SIZE_MAX);

    in = (cp_input){.mouse_x = 240, .mouse_y = 16, .middle_released = true};
    cp_ui_begin(&u, &c, &in, 0.10f, 0.016f);
    res = cp_tabs_ex(&u, 100, (cp_rect){0, 0, 300, 32}, labels, 3, &sel, (cp_tabs_options){.closable = true, .disabled = disabled});
    cp_ui_end(&u);
    CHECK(res.closed == 2);

    /* Delete key when tab 2 focused closes tab 2 */
    in = (cp_input){.mouse_x = 240, .mouse_y = 16, .pressed = true, .down = true, .released = true};
    cp_ui_begin(&u, &c, &in, 0.11f, 0.016f);
    cp_tabs_ex(&u, 100, (cp_rect){0, 0, 300, 32}, labels, 3, &sel, (cp_tabs_options){.closable = true, .disabled = disabled});
    cp_ui_end(&u);

    in = (cp_input){.delete_key = true};
    cp_ui_begin(&u, &c, &in, 0.12f, 0.016f);
    res = cp_tabs_ex(&u, 100, (cp_rect){0, 0, 300, 32}, labels, 3, &sel, (cp_tabs_options){.closable = true, .disabled = disabled});
    cp_ui_end(&u);
    CHECK(res.closed == 2);

    /* Overflowing tabs scroll and reveal selected tab */
    const char *many[] = {"Document One", "Document Two", "Document Three", "Document Four", "Document Five"};
    size_t msel = 0;
    in = (cp_input){.mouse_x = 50, .mouse_y = 16, .scroll_px_x = 120.0f};
    cp_ui_begin(&u, &c, &in, 0.20f, 0.016f);
    cp_tabs_ex(&u, 101, (cp_rect){0, 0, 180, 32}, many, 5, &msel, (cp_tabs_options){0});
    cp_ui_end(&u);

    msel = 4;
    in = (cp_input){0};
    cp_ui_begin(&u, &c, &in, 0.22f, 0.016f);
    cp_tabs_ex(&u, 101, (cp_rect){0, 0, 180, 32}, many, 5, &msel, (cp_tabs_options){0});
    cp_ui_end(&u);
    /* Tab 4's click near the right edge of r (x=150) should hit tab 4 after reveal */
    in = (cp_input){.mouse_x = 150, .mouse_y = 16, .pressed = true, .down = true, .released = true};
    cp_ui_begin(&u, &c, &in, 0.24f, 0.016f);
    res = cp_tabs_ex(&u, 101, (cp_rect){0, 0, 180, 32}, many, 5, &msel, (cp_tabs_options){0});
    cp_ui_end(&u);
    CHECK(msel == 4 && !res.changed);

    cp_ui_dispose(&u);
}

static bool custom_day_22_disabled(cp_date d, void *user) {
    (void)user;
    return d.day == 22;
}

static void test_disabled_select_combobox_calendar(void) {
    uint32_t buf[400 * 320];
    cp_canvas c;
    CHECK(cp_canvas_init(&c, buf, 400, 320, 400, 1.0f));
    cp_ui u;
    cp_ui_init(&u, probe_text, NULL);

    /* Select with disabled middle option */
    const char *items[] = {"One", "Two (disabled)", "Three"};
    const bool dis[] = {false, true, false};
    size_t ssel = 0;
    bool sopen = true;

    /* Arrow down skips disabled index 1 -> picks index 2 on Enter */
    cp_input in = {.down_key = true};
    cp_ui_begin(&u, &c, &in, 0.0f, 0.016f);
    cp_select_ex(&u, 200, (cp_rect){10, 10, 180, 32}, items, 3, &ssel, &sopen, (cp_option_list_options){.disabled = dis});
    cp_ui_end(&u);

    in = (cp_input){.enter = true};
    cp_ui_begin(&u, &c, &in, 0.02f, 0.016f);
    bool sch = cp_select_ex(&u, 200, (cp_rect){10, 10, 180, 32}, items, 3, &ssel, &sopen, (cp_option_list_options){.disabled = dis});
    cp_ui_end(&u);
    CHECK(sch && ssel == 2 && !sopen);

    /* Combobox skips disabled item on Up/Down/Enter */
    char query[64] = "";
    size_t csel = 0;
    bool copen = false;
    in = (cp_input){.mouse_x = 180, .mouse_y = 26, .pressed = true, .down = true, .released = true};
    cp_ui_begin(&u, &c, &in, 0.10f, 0.016f);
    cp_combobox_ex(&u, 201, (cp_rect){10, 10, 180, 32}, items, 3, &csel, &copen, query, sizeof query, (cp_option_list_options){.disabled = dis});
    cp_ui_end(&u);
    CHECK(copen);

    in = (cp_input){.down_key = true};
    cp_ui_begin(&u, &c, &in, 0.12f, 0.016f);
    cp_combobox_ex(&u, 201, (cp_rect){10, 10, 180, 32}, items, 3, &csel, &copen, query, sizeof query, (cp_option_list_options){.disabled = dis});
    cp_ui_end(&u);

    in = (cp_input){.enter = true};
    cp_ui_begin(&u, &c, &in, 0.14f, 0.016f);
    bool cch = cp_combobox_ex(&u, 201, (cp_rect){10, 10, 180, 32}, items, 3, &csel, &copen, query, sizeof query, (cp_option_list_options){.disabled = dis});
    cp_ui_end(&u);
    CHECK(cch && csel == 2 && !copen);

    /* Calendar disabled weekdays (Sat/Sun = 1<<5 | 1<<6), disabled date 2026-12-16, callback day 22 */
    cp_date blocked[1] = {{2026, 12, 16}};
    cp_calendar_options copt = {
        .disabled_weekdays = (uint8_t)((1u << 5) | (1u << 6)),
        .disabled_dates = blocked,
        .disabled_date_count = 1,
        .is_disabled = custom_day_22_disabled,
    };
    cp_date month = {2026, 12, 1}, sel = {2026, 12, 15};
    /* Focus 2026-12-15 and press Right -> skips 2026-12-16 -> lands on 2026-12-17 */
    /* Dec 15 2026 is Tuesday (at col 2, row 2). cell_w=280/7=40, cell_h=(280-56)/6=37.33. Center: x=100, y=56+93=149 */
    in = (cp_input){.mouse_x = 100, .mouse_y = 149, .pressed = true, .down = true, .released = true};
    cp_ui_begin(&u, &c, &in, 0.20f, 0.016f);
    cp_calendar_ex(&u, 202, (cp_rect){0, 0, 280, 280}, &month, &sel, copt);
    cp_ui_end(&u);

    in = (cp_input){.right = true};
    cp_ui_begin(&u, &c, &in, 0.22f, 0.016f);
    bool cal_ch = cp_calendar_ex(&u, 202, (cp_rect){0, 0, 280, 280}, &month, &sel, copt);
    cp_ui_end(&u);
    CHECK(cal_ch && sel.year == 2026 && sel.month == 12 && sel.day == 17);

    /* Try stepping from 2026-12-21 Right -> skips day 22 -> lands on day 23 (Dec 21 is col 1: x=60) */
    sel = (cp_date){2026, 12, 21};
    in = (cp_input){.mouse_x = 60, .mouse_y = 56 + 3 * 37.33f + 18, .pressed = true, .down = true, .released = true};
    cp_ui_begin(&u, &c, &in, 0.24f, 0.016f);
    cp_calendar_ex(&u, 202, (cp_rect){0, 0, 280, 280}, &month, &sel, copt);
    cp_ui_end(&u);

    in = (cp_input){.right = true};
    cp_ui_begin(&u, &c, &in, 0.26f, 0.016f);
    cal_ch = cp_calendar_ex(&u, 202, (cp_rect){0, 0, 280, 280}, &month, &sel, copt);
    cp_ui_end(&u);
    CHECK(cal_ch && sel.day == 23);

    /* Clicking disabled date 2026-12-16 does not select */
    in = (cp_input){.mouse_x = 140, .mouse_y = 149, .pressed = true, .down = true, .released = true};
    cp_ui_begin(&u, &c, &in, 0.28f, 0.016f);
    cal_ch = cp_calendar_ex(&u, 202, (cp_rect){0, 0, 280, 280}, &month, &sel, copt);
    cp_ui_end(&u);
    CHECK(!cal_ch && sel.day == 23);

    cp_ui_dispose(&u);
}

static void test_edit_mono_unwrap_max_rows_ime(void) {
    uint32_t buf[400 * 240];
    cp_canvas c;
    CHECK(cp_canvas_init(&c, buf, 400, 240, 400, 1.0f));
    font_probe fp = {0};
    cp_ui u;
    cp_ui_init(&u, probe_text, &fp);
    u.font_backend = probe_font;

    /* 1. Mono font switches to Consolas and restores Segoe UI cleanly */
    char mbuf[128] = "const x = 42;";
    cp_input in = {0};
    cp_ui_begin(&u, &c, &in, 0.0f, 0.016f);
    cp_text_input_ex(&u, 300, (cp_rect){10, 10, 200, 32}, mbuf, sizeof mbuf, (cp_edit_options){.mono = true});
    CHECK(strcmp(u.font.family, "Segoe UI") == 0);
    CHECK(fp.saw_consolas);
    cp_ui_end(&u);

    /* 2. max_rows auto-grow height */
    cp_edit_options grow_opt = {.multiline = true, .wrap = true, .max_rows = 4};
    float h1 = cp_text_input_height(&u, (cp_rect){10, 10, 200, 32}, "one", grow_opt);
    float h3 = cp_text_input_height(&u, (cp_rect){10, 10, 200, 32}, "one\ntwo\nthree", grow_opt);
    float h8 = cp_text_input_height(&u, (cp_rect){10, 10, 200, 32}, "1\n2\n3\n4\n5\n6\n7\n8", grow_opt);
    CHECK(h3 > h1 && h8 > h3);
    CHECK(fabsf(h8 - (4.0f * (u.theme.font_size * 1.5f) + 8.0f)) < 0.01f);

    /* 3. Unwrapped multiline horizontal scrolling and inline IME composition */
    char ubuf[256] = "0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ";
    cp_edit_options unwrap_opt = {.multiline = true, .wrap = false};
    in = (cp_input){.mouse_x = 30, .mouse_y = 20, .pressed = true, .down = true, .released = true};
    cp_ui_begin(&u, &c, &in, 0.10f, 0.016f);
    cp_text_input_ex(&u, 301, (cp_rect){10, 10, 120, 60}, ubuf, sizeof ubuf, unwrap_opt);
    cp_ui_end(&u);

    /* Move caret to end and compose inline IME -> caret & composition reveal inside viewport */
    in = (cp_input){.end = true, .composition_active = true, .composition = "PRE"};
    cp_ui_begin(&u, &c, &in, 0.12f, 0.016f);
    bool ed = cp_text_input_ex(&u, 301, (cp_rect){10, 10, 120, 60}, ubuf, sizeof ubuf, unwrap_opt);
    cp_ui_end(&u);
    CHECK(!ed);
    CHECK(strcmp(ubuf, "0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ") == 0);
    CHECK(u.ime_active && u.ime_rect.x >= 10.0f && u.ime_rect.x <= 130.0f);

    cp_ui_dispose(&u);
}

typedef struct {
    float first_cell_x;
    bool recorded;
} htable_probe;

static void htable_cell(cp_ui *u, size_t row, size_t col, cp_rect r, void *user) {
    htable_probe *p = user;
    if (row == 0 && col == 0 && !p->recorded) {
        p->first_cell_x = r.x;
        p->recorded = true;
    }
    char txt[32];
    snprintf(txt, sizeof txt, "%zu:%zu", row, col);
    cp_table_text(u, r, txt, u->theme.text);
}

static void test_table_horizontal_scroll_and_resize(void) {
    uint32_t buf[360 * 200];
    cp_canvas c;
    CHECK(cp_canvas_init(&c, buf, 360, 200, 360, 1.0f));
    cp_ui u;
    cp_ui_init(&u, probe_text, NULL);

    float scroll_y = 0.0f, scroll_x = 0.0f;
    float widths[3] = {0, 0, 0};
    cp_table_column cols[3] = {
        {"ColA", 140.0f, false, true, CP_CELL_START, 40.0f, 0.0f},
        {"ColB", 140.0f, false, true, CP_CELL_START, 40.0f, 0.0f},
        {"ColC", 0.0f, false, false, CP_CELL_START, 40.0f, 0.0f},
    };
    cp_table_options opts = cp_table_default_options();
    opts.column_widths = widths;
    opts.width_count = 3;
    opts.scroll_x = &scroll_x;

    /* 1. Bare press on column 0 handle does NOT freeze width */
    htable_probe hp = {0};
    cp_input in = {.mouse_x = 140, .mouse_y = 12, .pressed = true, .down = true};
    cp_ui_begin(&u, &c, &in, 0.0f, 0.016f);
    cp_table_result res = cp_table_ex(&u, 400, (cp_rect){0, 0, 320, 140}, cols, 3, 20, 24.0f, &scroll_y, opts, htable_cell, &hp);
    cp_ui_end(&u);
    CHECK(!res.widths_changed && widths[0] == 0.0f);

    /* 2. Dragging column 0 wide past table viewport succeeds (max_width unrestricted when 0) */
    in = (cp_input){.mouse_x = 340, .mouse_y = 12, .down = true};
    hp = (htable_probe){0};
    cp_ui_begin(&u, &c, &in, 0.02f, 0.016f);
    res = cp_table_ex(&u, 400, (cp_rect){0, 0, 320, 140}, cols, 3, 20, 24.0f, &scroll_y, opts, htable_cell, &hp);
    cp_ui_end(&u);
    CHECK(res.widths_changed && widths[0] == 340.0f);

    in = (cp_input){.mouse_x = 340, .mouse_y = 12, .released = true};
    cp_ui_begin(&u, &c, &in, 0.04f, 0.016f);
    cp_table_ex(&u, 400, (cp_rect){0, 0, 320, 140}, cols, 3, 20, 24.0f, &scroll_y, opts, htable_cell, &hp);
    cp_ui_end(&u);

    /* 3. Horizontal scroll via scroll_px_x shifts first cell left */
    in = (cp_input){.mouse_x = 80, .mouse_y = 60, .scroll_px_x = 90.0f};
    hp = (htable_probe){0};
    cp_ui_begin(&u, &c, &in, 0.06f, 0.016f);
    cp_table_ex(&u, 400, (cp_rect){0, 0, 320, 140}, cols, 3, 20, 24.0f, &scroll_y, opts, htable_cell, &hp);
    cp_ui_end(&u);
    CHECK(scroll_x == 90.0f && hp.recorded && hp.first_cell_x < 0.0f);

    cp_ui_dispose(&u);
}

static void test_resizable_ex(void) {
    uint32_t buf[420 * 120];
    cp_canvas c;
    CHECK(cp_canvas_init(&c, buf, 420, 120, 420, 1.0f));
    cp_ui u;
    cp_ui_init(&u, probe_text, NULL);

    /* size_second = true in w=408 -> avail = 400 */
    float sz = 60.0f;
    cp_rect first = {0}, second = {0};
    cp_resizable_options opt = {.size_second = true, .min_size = 80.0f, .max_size = 260.0f, .min_rest = 150.0f};
    cp_input in = {0};
    cp_ui_begin(&u, &c, &in, 0.0f, 0.016f);
    bool ch = cp_resizable_ex(&u, 500, (cp_rect){0, 0, 408, 100}, true, &sz, opt, &first, &second);
    cp_ui_end(&u);
    CHECK(ch && sz == 80.0f && fabsf(second.w - 80.0f) < 0.01f && fabsf(first.w - 320.0f) < 0.01f);

    /* Drag handle to x=100 (first_w ~ 96 -> second_w ~ 304 -> clamped by min_rest to 400-150=250) */
    in = (cp_input){.mouse_x = 324, .mouse_y = 50, .pressed = true, .down = true};
    cp_ui_begin(&u, &c, &in, 0.02f, 0.016f);
    cp_resizable_ex(&u, 500, (cp_rect){0, 0, 408, 100}, true, &sz, opt, &first, &second);
    cp_ui_end(&u);

    in = (cp_input){.mouse_x = 100, .mouse_y = 50, .down = true};
    cp_ui_begin(&u, &c, &in, 0.04f, 0.016f);
    ch = cp_resizable_ex(&u, 500, (cp_rect){0, 0, 408, 100}, true, &sz, opt, &first, &second);
    cp_ui_end(&u);
    CHECK(ch && sz == 250.0f && fabsf(first.w - 150.0f) < 0.01f && fabsf(second.w - 250.0f) < 0.01f);

    /* Keyboard Left increases second pane width when within bounds */
    in = (cp_input){.mouse_x = 100, .mouse_y = 50, .released = true};
    cp_ui_begin(&u, &c, &in, 0.06f, 0.016f);
    cp_resizable_ex(&u, 500, (cp_rect){0, 0, 408, 100}, true, &sz, opt, &first, &second);
    cp_ui_end(&u);

    sz = 180.0f;
    in = (cp_input){.left = true};
    cp_ui_begin(&u, &c, &in, 0.08f, 0.016f);
    ch = cp_resizable_ex(&u, 500, (cp_rect){0, 0, 408, 100}, true, &sz, opt, &first, &second);
    cp_ui_end(&u);
    CHECK(ch && sz == 188.0f);

    cp_ui_dispose(&u);
}

static unsigned ref_div255(unsigned x) {
    return (x + 128u + ((x + 128u) >> 8)) >> 8;
}

static void paint_solid_swatch(cp_canvas *c, void *user) {
    (void)user;
    cp_clear(c, 0x80ff4020u);
    cp_fill_rect(c, (cp_rect){0, 0, 8, 8}, 0xcc3388eeu);
}

static void test_overlay_animations_and_swar_layer(void) {
    /* 1. Verify 1:1 SWAR cp_layer_draw across multiple alpha values */
    cp_layer layer = {0};
    CHECK(cp_layer_render(&layer, 8, 8, 1.0f, paint_solid_swatch, NULL));
    const float alphas[] = {0.0f, 1.0f / 255.0f, 64.0f / 255.0f, 128.0f / 255.0f, 200.0f / 255.0f, 1.0f};
    for (size_t ai = 0; ai < sizeof alphas / sizeof alphas[0]; ai++) {
        uint32_t dst_buf[16 * 16];
        for (int i = 0; i < 16 * 16; i++) dst_buf[i] = 0xff223344u;
        cp_canvas dc;
        CHECK(cp_canvas_init(&dc, dst_buf, 16, 16, 16, 1.0f));
        CHECK(cp_layer_draw(&dc, (cp_rect){2, 2, 8, 8}, &layer, alphas[ai]));
        unsigned a = (unsigned)roundf(alphas[ai] * 255.0f);
        uint32_t src = layer.pixels[0], dv = 0xff223344u;
        unsigned pa = ref_div255((src >> 24) * a), da = 255u - pa;
        unsigned rr = ref_div255(((src >> 16) & 255u) * a + ((dv >> 16) & 255u) * da);
        unsigned gg = ref_div255(((src >> 8) & 255u) * a + ((dv >> 8) & 255u) * da);
        unsigned bb = ref_div255((src & 255u) * a + (dv & 255u) * da);
        uint32_t expected = a == 0 ? dv : (0xff000000u | ((rr > 255u ? 255u : rr) << 16) | ((gg > 255u ? 255u : gg) << 8) | (bb > 255u ? 255u : bb));
        CHECK(dst_buf[2 * 16 + 2] == expected);
    }
    cp_layer_dispose(&layer);

    /* 2. Floating popup fades in place (dy == 0) over theme.motion */
    uint32_t *fb = calloc(360 * 240, sizeof *fb);
    CHECK(fb != NULL);
    if (!fb) return;
    cp_canvas c;
    CHECK(cp_canvas_init(&c, fb, 360, 240, 360, 1.0f));
    cp_scene *sc = cp_scene_create();
    CHECK(sc != NULL);
    cp_ui u;
    cp_ui_init(&u, probe_text, NULL);
    u.theme = cp_dark_theme();
    u.theme.motion = 0.12f;

    bool pop_open = true;
    cp_rect pop_r = {40, 40, 140, 80};
    cp_input in = {0};
    CHECK(cp_scene_begin(sc, &c));
    cp_ui_begin(&u, &c, &in, 0.0f, 0.04f);
    cp_popup_token pt = cp_popup_begin(&u, 600, pop_r, &pop_open, false);
    if (pt.open) cp_popup_end(&u, pt);
    cp_ui_end(&u);
    CHECK(cp_scene_end(sc, NULL));
    CHECK(u.repaint);
    /* Top-left interior pixel at (50, 42) is already drawn (not shifted down!) and partially blended */
    uint32_t p_open = fb[42 * 360 + 50];
    CHECK(p_open != u.theme.background && p_open != u.theme.surface);
    /* Above pop_r top (y=38, outside box): still background/shadow only, NOT popup box */
    CHECK((fb[39 * 360 + 50] & 0xffffffu) != (u.theme.surface & 0xffffffu));

    /* Settle popup to 1.0 */
    CHECK(cp_scene_begin(sc, &c));
    cp_ui_begin(&u, &c, &in, 0.20f, 0.20f);
    pt = cp_popup_begin(&u, 600, pop_r, &pop_open, false);
    if (pt.open) cp_popup_end(&u, pt);
    cp_ui_end(&u);
    CHECK(cp_scene_end(sc, NULL));
    CHECK(fb[42 * 360 + 50] == u.theme.surface);

    /* 3. Modal dialog uses POPUP_REVEAL (5/3 * 0.12s = 0.20s) + 8px rise */
    bool dlg_open = true;
    CHECK(cp_scene_begin(sc, &c));
    cp_ui_begin(&u, &c, &in, 0.30f, 0.016f);
    cp_alert_dialog(&u, 601, "Confirm", "Body", "No", "Yes", false, &dlg_open);
    cp_ui_end(&u);
    CHECK(cp_scene_end(sc, NULL));
    CHECK(u.repaint);

    /* At dt total = 0.016 + 0.12 = 0.136s < 0.20s, dialog must STILL be animating (unlike 0.12s floating) */
    CHECK(cp_scene_begin(sc, &c));
    cp_ui_begin(&u, &c, &in, 0.42f, 0.12f);
    cp_alert_dialog(&u, 601, "Confirm", "Body", "No", "Yes", false, &dlg_open);
    cp_ui_end(&u);
    CHECK(cp_scene_end(sc, NULL));
    CHECK(u.repaint);
    dlg_open = false;
    CHECK(cp_scene_begin(sc, &c));
    cp_ui_begin(&u, &c, &in, 0.70f, 0.30f);
    cp_alert_dialog(&u, 601, "Confirm", "Body", "No", "Yes", false, &dlg_open);
    cp_ui_end(&u);
    CHECK(cp_scene_end(sc, NULL));

    /* 4. Right Sheet slides from right edge horizontally */
    bool sheet_open = true;
    CHECK(cp_scene_begin(sc, &c));
    cp_ui_begin(&u, &c, &in, 1.0f, 0.02f);
    cp_panel_token st = cp_sheet_begin(&u, 602, CP_SIDE_RIGHT, 140, "Sheet", &sheet_open);
    if (st.popup.open) cp_panel_end(&u, st);
    cp_ui_end(&u);
    CHECK(cp_scene_end(sc, NULL));
    CHECK(u.repaint);
    /* Left edge of settled right sheet (x = 360-140-8 + 4 = 216) should NOT yet have opaque surface when sliding from right */
    CHECK(fb[120 * 360 + 216] != u.theme.surface);
    CHECK(cp_scene_begin(sc, &c));
    cp_ui_begin(&u, &c, &in, 1.30f, 0.30f);
    st = cp_sheet_begin(&u, 602, CP_SIDE_RIGHT, 140, "Sheet", &sheet_open);
    if (st.popup.open) cp_panel_end(&u, st);
    cp_ui_end(&u);
    CHECK(cp_scene_end(sc, NULL));
    CHECK(fb[120 * 360 + 216] == u.theme.surface);

    /* Close sheet and clean modal before testing tooltip */
    sheet_open = false;
    CHECK(cp_scene_begin(sc, &c));
    cp_ui_begin(&u, &c, &in, 1.60f, 0.30f);
    st = cp_sheet_begin(&u, 602, CP_SIDE_RIGHT, 140, "Sheet", &sheet_open);
    if (st.popup.open) cp_panel_end(&u, st);
    cp_ui_end(&u);
    CHECK(cp_scene_end(sc, NULL));

    /* 5. Tooltip fades out smoothly on leave */
    cp_rect anchor = {20, 20, 80, 24};
    cp_input over = {.mouse_x = 40, .mouse_y = 30};
    CHECK(cp_scene_begin(sc, &c));
    cp_ui_begin(&u, &c, &over, 2.0f, 0.02f);
    cp_tooltip(&u, 603, anchor, "Hint", 0.0f);
    cp_ui_end(&u);
    CHECK(cp_scene_end(sc, NULL));

    CHECK(cp_scene_begin(sc, &c));
    cp_ui_begin(&u, &c, &over, 2.20f, 0.20f);
    cp_tooltip(&u, 603, anchor, "Hint", 0.0f);
    cp_ui_end(&u);
    CHECK(cp_scene_end(sc, NULL));
    uint32_t tip_mid = fb[58 * 360 + 40];
    CHECK(tip_mid == u.theme.tooltip);

    /* Move pointer away: after 0.04s still fading out (repaint=true, not snapped off) */
    cp_input away = {.mouse_x = 300, .mouse_y = 200};
    CHECK(cp_scene_begin(sc, &c));
    cp_ui_begin(&u, &c, &away, 2.24f, 0.04f);
    cp_tooltip(&u, 603, anchor, "Hint", 0.0f);
    cp_ui_end(&u);
    CHECK(cp_scene_end(sc, NULL));
    CHECK(u.repaint && fb[58 * 360 + 40] != u.theme.background);

    /* After 0.25s fade completes back to background */
    CHECK(cp_scene_begin(sc, &c));
    cp_ui_begin(&u, &c, &away, 2.50f, 0.26f);
    cp_tooltip(&u, 603, anchor, "Hint", 0.0f);
    cp_ui_end(&u);
    CHECK(cp_scene_end(sc, NULL));
    CHECK(fb[58 * 360 + 40] == u.theme.background);

    /* 6. Accordion starts expanding on the SAME frame clicked (no 1-frame lag) */
    const char *acc_l[2] = {"A", "B"};
    const char *acc_b[2] = {"Body A", "Body B"};
    int acc_open = -1;
    cp_input acc_click = {.mouse_x = 40, .mouse_y = 20, .pressed = true, .down = true, .released = true};
    CHECK(cp_scene_begin(sc, &c));
    cp_ui_begin(&u, &c, &acc_click, 3.0f, 0.04f);
    bool acc_ch = cp_accordion_ex(&u, 604, (cp_rect){10, 10, 200, 140}, acc_l, acc_b, 2, &acc_open);
    cp_ui_end(&u);
    CHECK(cp_scene_end(sc, NULL));
    CHECK(acc_ch && acc_open == 0 && u.repaint);

    cp_ui_dispose(&u);
    cp_scene_dispose(sc);
    free(fb);
}

typedef struct {
    bool found;
    float x0, y0;
} scroll_text_probe;

static float scroll_probe_text(void *user, cp_canvas *c, cp_rect r, const char *s, float size, uint32_t color, bool draw) {
    (void)c; (void)size; (void)color;
    scroll_text_probe *p = user;
    if (p && draw && s && strncmp(s, "Line", 4) == 0 && s[4] >= '0' && s[4] <= '9' && !p->found) {
        int idx = atoi(s + 4) - 1;
        p->found = true;
        p->x0 = r.x;
        p->y0 = r.y - (float)idx * r.h;
    }
    return s ? (float)strlen(s) * 8.0f : 0.0f;
}

static bool find_access_by_name(const cp_ui *u, const char *name, cp_access_node *out) {
    size_t n = cp_access_count(u);
    for (size_t i = 0; i < n; i++) {
        cp_access_node node;
        if (cp_access_get(u, i, &node) && node.name && strcmp(node.name, name) == 0) {
            if (out) *out = node;
            return true;
        }
    }
    return false;
}

static void dummy_vlist_row(cp_ui *u, size_t i, cp_rect r, void *user) {
    (void)u; (void)i; (void)r; (void)user;
}

static void test_unified_scroll_glide_and_gesture_lock(void) {
    uint32_t *fb = calloc(480 * 320, sizeof(uint32_t));
    CHECK(fb != NULL);
    if (!fb) return;
    cp_canvas c;
    CHECK(cp_canvas_init(&c, fb, 480, 320, 480, 1.0f));

    /* 1. cp_virtual_list smooth quintic wheel glide + secondary/middle settle */
    {
        cp_ui u;
        cp_ui_init(&u, probe_text, NULL);
        u.theme.motion = 0.12f;
        float offset = 0.0f;
        cp_rect vr = {10, 10, 200, 120};
        cp_ui_begin(&u, &c, &(cp_input){.mouse_x = 50, .mouse_y = 50}, 0.016f, 0.016f);
        cp_virtual_list(&u, 700, vr, 50, 24.0f, &offset, dummy_vlist_row, NULL);
        cp_ui_end(&u);

        cp_ui_begin(&u, &c, &(cp_input){.mouse_x = 50, .mouse_y = 50, .wheel = -1.0f}, 0.032f, 0.016f);
        cp_virtual_list(&u, 700, vr, 50, 24.0f, &offset, dummy_vlist_row, NULL);
        cp_ui_end(&u);
        CHECK(offset > 0.0f && offset < 40.0f && u.repaint);

        for (int f = 0; f < 12; f++) {
            cp_ui_begin(&u, &c, &(cp_input){.mouse_x = 50, .mouse_y = 50}, 0.048f + (float)f * 0.016f, 0.016f);
            cp_virtual_list(&u, 700, vr, 50, 24.0f, &offset, dummy_vlist_row, NULL);
            cp_ui_end(&u);
        }
        CHECK(fabsf(offset - 40.0f) < 0.5f);

        cp_ui_begin(&u, &c, &(cp_input){.mouse_x = 50, .mouse_y = 50, .wheel = -1.0f}, 1.000f, 0.016f);
        cp_virtual_list(&u, 700, vr, 50, 24.0f, &offset, dummy_vlist_row, NULL);
        cp_ui_end(&u);
        CHECK(offset > 40.0f && offset < 80.0f);

        cp_ui_begin(&u, &c, &(cp_input){.mouse_x = 50, .mouse_y = 50, .secondary_pressed = true}, 1.016f, 0.016f);
        cp_virtual_list(&u, 700, vr, 50, 24.0f, &offset, dummy_vlist_row, NULL);
        cp_ui_end(&u);
        float stopped_sec = offset;
        cp_ui_begin(&u, &c, &(cp_input){.mouse_x = 50, .mouse_y = 50}, 1.032f, 0.016f);
        cp_virtual_list(&u, 700, vr, 50, 24.0f, &offset, dummy_vlist_row, NULL);
        cp_ui_end(&u);
        CHECK(fabsf(offset - stopped_sec) < 1e-4f);

        cp_ui_begin(&u, &c, &(cp_input){.mouse_x = 50, .mouse_y = 50, .wheel = -1.0f}, 2.000f, 0.016f);
        cp_virtual_list(&u, 700, vr, 50, 24.0f, &offset, dummy_vlist_row, NULL);
        cp_ui_end(&u);
        cp_ui_begin(&u, &c, &(cp_input){.mouse_x = 50, .mouse_y = 50, .middle_pressed = true}, 2.016f, 0.016f);
        cp_virtual_list(&u, 700, vr, 50, 24.0f, &offset, dummy_vlist_row, NULL);
        cp_ui_end(&u);
        float stopped_mid = offset;
        cp_ui_begin(&u, &c, &(cp_input){.mouse_x = 50, .mouse_y = 50}, 2.032f, 0.016f);
        cp_virtual_list(&u, 700, vr, 50, 24.0f, &offset, dummy_vlist_row, NULL);
        cp_ui_end(&u);
        CHECK(fabsf(offset - stopped_mid) < 1e-4f);
        cp_ui_dispose(&u);
    }

    /* 2. Multiline unwrapped cp_text_input_ex quintic glide (V + H) + fractional immediate + RMB stop */
    {
        scroll_text_probe sp = {0};
        cp_ui u;
        cp_ui_init(&u, scroll_probe_text, &sp);
        u.theme.motion = 0.12f;
        char text[1024] = "Line01_0123456789_ABCDEFGHIJKLMNOPQRSTUVWXYZ_long_line_content\n"
                          "Line02\nLine03\nLine04\nLine05\nLine06\nLine07\nLine08\nLine09\nLine10\nLine11\nLine12";
        cp_edit_options opt = {.multiline = true, .wrap = false};
        cp_rect er = {10, 10, 180, 80};

        sp.found = false;
        cp_ui_begin(&u, &c, &(cp_input){.mouse_x = 60, .mouse_y = 40}, 0.016f, 0.016f);
        cp_text_input_ex(&u, 701, er, text, sizeof text, opt);
        cp_ui_end(&u);
        CHECK(sp.found);
        float base_x = sp.x0, base_y = sp.y0;

        /* Vertical notch glides over multiple frames */
        sp.found = false;
        cp_ui_begin(&u, &c, &(cp_input){.mouse_x = 60, .mouse_y = 40, .wheel = -1.0f}, 0.032f, 0.016f);
        cp_text_input_ex(&u, 701, er, text, sizeof text, opt);
        cp_ui_end(&u);
        CHECK(sp.found && sp.y0 < base_y && u.repaint);
        float y_after_1 = sp.y0;

        for (int f = 0; f < 12; f++) {
            sp.found = false;
            cp_ui_begin(&u, &c, &(cp_input){.mouse_x = 60, .mouse_y = 40}, 0.048f + (float)f * 0.016f, 0.016f);
            cp_text_input_ex(&u, 701, er, text, sizeof text, opt);
            cp_ui_end(&u);
        }
        CHECK(sp.found && sp.y0 < y_after_1);
        float y_settled = sp.y0;

        /* Fractional wheel scrolls in 1 frame with no extra motion next frame */
        sp.found = false;
        cp_ui_begin(&u, &c, &(cp_input){.mouse_x = 60, .mouse_y = 40, .wheel = -0.25f}, 1.000f, 0.016f);
        cp_text_input_ex(&u, 701, er, text, sizeof text, opt);
        cp_ui_end(&u);
        CHECK(sp.found && sp.y0 < y_settled);
        float y_frac = sp.y0;
        sp.found = false;
        cp_ui_begin(&u, &c, &(cp_input){.mouse_x = 60, .mouse_y = 40}, 1.016f, 0.016f);
        cp_text_input_ex(&u, 701, er, text, sizeof text, opt);
        cp_ui_end(&u);
        CHECK(sp.found && fabsf(sp.y0 - y_frac) < 1e-4f);

        /* Horizontal wheel notch glides left smoothly */
        sp.found = false;
        cp_ui_begin(&u, &c, &(cp_input){.mouse_x = 60, .mouse_y = 40, .wheel_x = -1.0f}, 1.500f, 0.016f);
        cp_text_input_ex(&u, 701, er, text, sizeof text, opt);
        cp_ui_end(&u);
        CHECK(sp.found && sp.x0 < base_x && sp.x0 > base_x - 40.0f && u.repaint);
        for (int f = 0; f < 12; f++) {
            sp.found = false;
            cp_ui_begin(&u, &c, &(cp_input){.mouse_x = 60, .mouse_y = 40}, 1.516f + (float)f * 0.016f, 0.016f);
            cp_text_input_ex(&u, 701, er, text, sizeof text, opt);
            cp_ui_end(&u);
        }
        CHECK(sp.found && fabsf((base_x - sp.x0) - 40.0f) < 0.5f);

        /* Secondary click stops active vertical glide */
        sp.found = false;
        cp_ui_begin(&u, &c, &(cp_input){.mouse_x = 60, .mouse_y = 40, .wheel = -1.0f}, 2.000f, 0.016f);
        cp_text_input_ex(&u, 701, er, text, sizeof text, opt);
        cp_ui_end(&u);
        sp.found = false;
        cp_ui_begin(&u, &c, &(cp_input){.mouse_x = 60, .mouse_y = 40, .secondary_pressed = true}, 2.016f, 0.016f);
        cp_text_input_ex(&u, 701, er, text, sizeof text, opt);
        cp_ui_end(&u);
        float y_rmb = sp.y0;
        sp.found = false;
        cp_ui_begin(&u, &c, &(cp_input){.mouse_x = 60, .mouse_y = 40}, 2.032f, 0.016f);
        cp_text_input_ex(&u, 701, er, text, sizeof text, opt);
        cp_ui_end(&u);
        CHECK(sp.found && fabsf(sp.y0 - y_rmb) < 1e-4f);
        cp_ui_dispose(&u);
    }

    /* 3. cp_table_ex + cp_tabs_ex horizontal wheel quintic glide */
    {
        cp_ui u;
        cp_ui_init(&u, probe_text, NULL);
        u.theme.motion = 0.12f;
        float scroll_y = 0.0f, scroll_x = 0.0f;
        htable_probe hp = {0};
        cp_table_column cols[3] = {
            {"ColA", 180, true, false, CP_CELL_START, 0, 0},
            {"ColB", 180, true, false, CP_CELL_START, 0, 0},
            {"ColC", 180, true, false, CP_CELL_START, 0, 0}
        };
        cp_table_options opts = cp_table_default_options();
        opts.scroll_x = &scroll_x;
        cp_rect tr = {0, 0, 320, 120};

        cp_ui_begin(&u, &c, &(cp_input){.mouse_x = 80, .mouse_y = 60, .wheel_x = -1.0f}, 0.032f, 0.016f);
        cp_table_ex(&u, 702, tr, cols, 3, 20, 24.0f, &scroll_y, opts, htable_cell, &hp);
        cp_ui_end(&u);
        CHECK(scroll_x > 0.0f && scroll_x < 40.0f && u.repaint);

        for (int f = 0; f < 12; f++) {
            cp_ui_begin(&u, &c, &(cp_input){.mouse_x = 80, .mouse_y = 60}, 0.048f + (float)f * 0.016f, 0.016f);
            cp_table_ex(&u, 702, tr, cols, 3, 20, 24.0f, &scroll_y, opts, htable_cell, &hp);
            cp_ui_end(&u);
        }
        CHECK(fabsf(scroll_x - 40.0f) < 0.5f);

        const char *tlabels[5] = {"FirstTabLong", "SecondTabLong", "ThirdTabLong", "FourthTabLong", "FifthTabLong"};
        size_t tsel = 0;
        cp_rect tab_r = {0, 150, 200, 32};
        cp_ui_begin(&u, &c, &(cp_input){.mouse_x = 50, .mouse_y = 166}, 0.500f, 0.016f);
        cp_tabs_ex(&u, 703, tab_r, tlabels, 5, &tsel, (cp_tabs_options){0});
        cp_ui_end(&u);
        cp_access_node n0 = {0};
        CHECK(find_access_by_name(&u, "FirstTabLong", &n0));
        float tab0_start = n0.rect.x;

        cp_ui_begin(&u, &c, &(cp_input){.mouse_x = 50, .mouse_y = 166, .wheel_x = -1.0f}, 0.516f, 0.016f);
        cp_tabs_ex(&u, 703, tab_r, tlabels, 5, &tsel, (cp_tabs_options){0});
        cp_ui_end(&u);
        CHECK(find_access_by_name(&u, "FirstTabLong", &n0));
        CHECK(n0.rect.x < tab0_start && n0.rect.x > tab0_start - 40.0f && u.repaint);

        for (int f = 0; f < 12; f++) {
            cp_ui_begin(&u, &c, &(cp_input){.mouse_x = 50, .mouse_y = 166}, 0.532f + (float)f * 0.016f, 0.016f);
            cp_tabs_ex(&u, 703, tab_r, tlabels, 5, &tsel, (cp_tabs_options){0});
            cp_ui_end(&u);
        }
        CHECK(find_access_by_name(&u, "FirstTabLong", &n0));
        CHECK(fabsf((tab0_start - n0.rect.x) - 40.0f) < 0.5f);
        cp_ui_dispose(&u);
    }

    /* 4. Nested scroll gesture lock (0.30s): prevents edge leak mid-gesture, allows after pause */
    {
        cp_ui u;
        cp_ui_init(&u, probe_text, NULL);
        u.theme.motion = 0.12f;
        float outer = 0.0f, inner = 270.0f; /* max_inner = 400 - 120 = 280 */
        cp_scroll_options opt = {.smooth_wheel = true};
        cp_rect out_r = {0, 0, 200, 200}, in_r = {20, 20, 120, 120};

        /* Prime hit list */
        cp_ui_begin(&u, &c, &(cp_input){.mouse_x = 50, .mouse_y = 50}, 0.016f, 0.016f);
        cp_scroll_token ta = cp_scroll_begin_ex(&u, 710, out_r, 500.0f, &outer, opt);
        cp_scroll_token tb = cp_scroll_begin_ex(&u, 711, in_r, 400.0f, &inner, opt);
        cp_scroll_end(&u, tb);
        cp_scroll_end(&u, ta);
        cp_ui_end(&u);

        /* Scroll inner down past 280 at t = 0.100 */
        cp_ui_begin(&u, &c, &(cp_input){.mouse_x = 50, .mouse_y = 50, .wheel = -1.0f}, 0.100f, 0.016f);
        ta = cp_scroll_begin_ex(&u, 710, out_r, 500.0f, &outer, opt);
        tb = cp_scroll_begin_ex(&u, 711, in_r, 400.0f, &inner, opt);
        cp_scroll_end(&u, tb);
        cp_scroll_end(&u, ta);
        cp_ui_end(&u);

        for (int f = 0; f < 10; f++) {
            cp_ui_begin(&u, &c, &(cp_input){.mouse_x = 50, .mouse_y = 50}, 0.116f + (float)f * 0.016f, 0.016f);
            ta = cp_scroll_begin_ex(&u, 710, out_r, 500.0f, &outer, opt);
            tb = cp_scroll_begin_ex(&u, 711, in_r, 400.0f, &inner, opt);
            cp_scroll_end(&u, tb);
            cp_scroll_end(&u, ta);
            cp_ui_end(&u);
        }
        CHECK(fabsf(inner - 280.0f) < 0.01f && outer == 0.0f);

        /* Additional notch at t = 0.290 (< 0.30s since last notch): stays locked on inner, outer unchanged */
        cp_ui_begin(&u, &c, &(cp_input){.mouse_x = 50, .mouse_y = 50, .wheel = -1.0f}, 0.290f, 0.016f);
        ta = cp_scroll_begin_ex(&u, 710, out_r, 500.0f, &outer, opt);
        tb = cp_scroll_begin_ex(&u, 711, in_r, 400.0f, &inner, opt);
        cp_scroll_end(&u, tb);
        cp_scroll_end(&u, ta);
        cp_ui_end(&u);
        CHECK(outer == 0.0f && u.input.wheel == 0.0f);

        /* Notch after >= 0.30s quiet pause (t = 0.700): routes to outer */
        cp_ui_begin(&u, &c, &(cp_input){.mouse_x = 50, .mouse_y = 50, .wheel = -1.0f}, 0.700f, 0.016f);
        ta = cp_scroll_begin_ex(&u, 710, out_r, 500.0f, &outer, opt);
        tb = cp_scroll_begin_ex(&u, 711, in_r, 400.0f, &inner, opt);
        cp_scroll_end(&u, tb);
        cp_scroll_end(&u, ta);
        cp_ui_end(&u);
        CHECK(outer > 0.0f);

        cp_ui_dispose(&u);
    }

    free(fb);
}

int main(void) {
    test_icon_and_rule_snapping();
    test_response_focus_release_clear_and_menu_escape();
    test_tabs_ex();
    test_disabled_select_combobox_calendar();
    test_edit_mono_unwrap_max_rows_ime();
    test_table_horizontal_scroll_and_resize();
    test_resizable_ex();
    test_overlay_animations_and_swar_layer();
    test_unified_scroll_glide_and_gesture_lock();
    printf("upstream sync checks=%d failures=%d\n", checks, failures);
    return failures ? 1 : 0;
}
