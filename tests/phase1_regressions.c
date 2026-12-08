#include "c_port.h"
#include "c_port_access.h"
#include "c_port_action.h"
#include "c_port_control_options.h"
#include "c_port_core.h"
#include "c_port_draw.h"
#include "c_port_edit.h"
#include "c_port_effects.h"
#include "c_port_i18n.h"
#include "c_port_intl.h"
#include "c_port_layout.h"
#include "c_port_locale.h"
#include "c_port_notify.h"
#include "c_port_platform.h"
#include "c_port_rich.h"
#include "c_port_scene.h"
#include "c_port_style.h"
#include "c_port_table.h"
#include "c_port_theme.h"
#include "c_port_touch.h"
#include "c_port_wallpaper.h"
#include "c_port_widgets.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

static int checks, failures;
#define CHECK(x) do{checks++;if(!(x)){if(failures<20)fprintf(stderr,"FAIL line=%d: %s\n",__LINE__,#x);failures++;}}while(0)

static uint32_t pixels[800 * 600];
static cp_canvas canvas;

static float fake_text(void *user, cp_canvas *c, cp_rect r, const char *s, float size, uint32_t color, bool draw) {
    (void)user; (void)c; (void)r; (void)size; (void)color; (void)draw;
    if (!s) return 0;
    size_t n = strlen(s), count = 0;
    for (size_t i = 0; i < n; i = cp_grapheme_next(s, n, i)) count++;
    return (float)count * 8.0f;
}

static void test_unified_cp_side(void) {
    cp_boxes boxes;
    CHECK(cp_boxes_init(&boxes, 16));
    CHECK(cp_boxes_begin(&boxes, (cp_rect){0, 0, 800, 600}));
    cp_box_style edge_style = cp_style(CP_ROW);
    edge_style.width = cp_fixed(100);
    edge_style.height = cp_fixed(50);
    edge_style.place = (cp_place){.kind = CP_WINDOW_EDGE, .side = CP_SIDE_RIGHT};
    uint32_t edge_ix = cp_box_leaf(&boxes, edge_style, 100, 50);
    cp_box_style anchor_style = cp_style(CP_ROW);
    anchor_style.width = cp_fixed(80);
    anchor_style.height = cp_fixed(40);
    anchor_style.place = (cp_place){.kind = CP_ANCHORED, .anchor = {100, 100, 50, 30}, .side = CP_SIDE_BOTTOM, .align = CP_START};
    uint32_t anchor_ix = cp_box_leaf(&boxes, anchor_style, 80, 40);
    CHECK(cp_boxes_layout(&boxes));
    const cp_box_node *edge_node = cp_box_get(&boxes, edge_ix);
    const cp_box_node *anchor_node = cp_box_get(&boxes, anchor_ix);
    CHECK(edge_node && fabsf(edge_node->rect.x - 700.0f) < 0.01f);
    CHECK(anchor_node && fabsf(anchor_node->rect.y - 134.0f) < 0.01f);
    cp_boxes_dispose(&boxes);

    cp_ui u; cp_ui_init(&u, fake_text, NULL);
    bool open = true;
    cp_ui_begin(&u, &canvas, NULL, 0, 0.016f);
    cp_panel_token tok = cp_sheet_begin(&u, 1, CP_SIDE_RIGHT, 200, "Sheet", &open);
    CHECK(tok.popup.open && fabsf(tok.panel.x - 592.0f) < 0.01f);
    cp_panel_end(&u, tok);
    cp_ui_end(&u);
    cp_ui_dispose(&u);
}

static void test_tabs_and_tree_navigation(void) {
    cp_ui u; cp_ui_init(&u, fake_text, NULL);
    const char *tabs[] = {"A", "B", "C"};
    size_t tab = 0;
    u.focus = cp_id_u64(10, 1);
    cp_input in = {0};
    in.right = true;
    cp_ui_begin(&u, &canvas, &in, 0, 0.016f);
    CHECK(cp_tabs(&u, 10, (cp_rect){0, 0, 300, 32}, tabs, 3, &tab));
    cp_ui_end(&u);
    CHECK(tab == 1 && u.focus == cp_id_u64(10, 2));

    cp_tree_item items[] = {
        {1, "Root", 0, true, true, true},
        {2, "Child", 1, false, false, false},
        {3, "Tail", 0, false, false, false},
    };
    float scroll = 0;
    u.focus = cp_id_u64(20, 1);
    in = (cp_input){0};
    in.down_key = true;
    cp_ui_begin(&u, &canvas, &in, 0, 0.016f);
    CHECK(cp_tree(&u, 20, (cp_rect){0, 0, 200, 120}, items, 3, 28, &scroll));
    cp_ui_end(&u);
    CHECK(!items[0].selected && items[1].selected && !items[2].selected);
    CHECK(u.focus == cp_id_u64(20, 2));

    /* Keyboard activate with mouse_x=0 must select branch row, not toggle chevron. */
    u.focus = cp_id_u64(20, 1);
    in = (cp_input){0};
    in.activate = true;
    in.mouse_x = 0;
    cp_ui_begin(&u, &canvas, &in, 0, 0.016f);
    CHECK(cp_tree(&u, 20, (cp_rect){0, 0, 200, 120}, items, 3, 28, &scroll));
    cp_ui_end(&u);
    CHECK(items[0].open == true && items[0].selected == true);

    /* access_toggle toggles multi-select without mutating input.ctrl. */
    in = (cp_input){0};
    in.access_invoke = cp_id_u64(20, 3);
    in.access_toggle = true;
    cp_ui_begin(&u, &canvas, &in, 0, 0.016f);
    CHECK(cp_tree(&u, 20, (cp_rect){0, 0, 200, 120}, items, 3, 28, &scroll));
    cp_ui_end(&u);
    CHECK(items[0].selected && items[2].selected && !u.input.ctrl);
    cp_ui_dispose(&u);
}

static void test_calendar_keyboard_renders_all_days(void) {
    cp_ui u; cp_ui_init(&u, fake_text, NULL);
    cp_date month = {2024, 3, 1}, selected = {2024, 3, 1};
    cp_ui_begin(&u, &canvas, NULL, 0, 0.016f);
    cp_calendar(&u, 30, (cp_rect){0, 0, 280, 280}, &month, &selected);
    cp_ui_end(&u);
    uint64_t day1_id = cp_id_u64(30, (uint64_t)cp_date_days((cp_date){2024, 3, 1}) + UINT64_C(1000000));
    u.focus = day1_id;
    cp_input in = {0}; in.right = true;
    cp_ui_begin(&u, &canvas, &in, 0, 0.016f);
    CHECK(cp_calendar(&u, 30, (cp_rect){0, 0, 280, 280}, &month, &selected));
    cp_ui_end(&u);
    CHECK(selected.day == 2);
    size_t day_buttons = 0;
    for (size_t i = 0; i < cp_access_count(&u); i++) {
        cp_access_node n;
        if (cp_access_get(&u, i, &n) && n.role == CP_ACCESS_BUTTON && strncmp(n.name, "2024-03-", 8) == 0) day_buttons++;
    }
    CHECK(day_buttons == 31);
    cp_ui_dispose(&u);
}

static void test_arc_past_three_pi(void) {
    cp_canvas c;
    CHECK(cp_canvas_init(&c, pixels, 100, 100, 100, 1.0f));
    cp_clear(&c, 0xff000000);
    cp_stroke arc = {CP_STROKE_ARC, 50.0f, 50.0f, 20.0f, 10.0f, 14.0f};
    CHECK(cp_stroke_draw(&c, &arc, 1, 3.0f, 0xffffffff));
    /* Midpoint of [10.0, 14.0] is 12.0 rad (~1.91 * tau). */
    int mx = (int)roundf(50.0f + 20.0f * cosf(12.0f));
    int my = (int)roundf(50.0f + 20.0f * sinf(12.0f));
    CHECK(pixels[my * 100 + mx] != 0xff000000);
}

typedef struct { bool select_open; size_t selected; } nested_dialog_state;
static void nested_dialog_body(cp_ui *u, size_t idx, cp_rect r, void *user) {
    (void)idx;
    nested_dialog_state *st = user;
    const char *items[] = {"One", "Two", "Three"};
    cp_select(u, 500, (cp_rect){r.x, r.y, 160, 32}, items, 3, &st->selected, &st->select_open);
}

static void test_nested_popups_and_right_click(void) {
    cp_ui u; cp_ui_init(&u, fake_text, NULL);
    bool dialog_open = true;
    nested_dialog_state st = {true, 0};
    cp_ui_begin(&u, &canvas, NULL, 0, 0.016f);
    cp_dialog(&u, 400, (cp_rect){100, 100, 400, 300}, "Dlg", &dialog_open, nested_dialog_body, &st);
    cp_ui_end(&u);
    CHECK(dialog_open && st.select_open && u.modal_id != 0 && u.modal_id != 400);

    /* Escape closes inner select, leaving outer dialog open and modal. */
    cp_input in = {0}; in.escape = true;
    cp_ui_begin(&u, &canvas, &in, 0, 0.016f);
    cp_dialog(&u, 400, (cp_rect){100, 100, 400, 300}, "Dlg", &dialog_open, nested_dialog_body, &st);
    cp_ui_end(&u);
    CHECK(dialog_open && !st.select_open && u.modal_id == 400);

    /* Right-click outside non-modal popup closes it. */
    bool pop = true;
    cp_ui_begin(&u, &canvas, NULL, 0, 0.016f);
    cp_popup_token pt = cp_popup_begin(&u, 600, (cp_rect){50, 50, 120, 80}, &pop, false);
    cp_popup_end(&u, pt);
    cp_ui_end(&u);
    CHECK(pop);

    in = (cp_input){0}; in.secondary_pressed = true; in.mouse_x = 10; in.mouse_y = 10;
    cp_ui_begin(&u, &canvas, &in, 0, 0.016f);
    pt = cp_popup_begin(&u, 600, (cp_rect){50, 50, 120, 80}, &pop, false);
    cp_popup_end(&u, pt);
    cp_ui_end(&u);
    CHECK(!pop);
    cp_ui_dispose(&u);
}

static void table_cell(cp_ui *u, size_t row, size_t col, cp_rect r, void *user) {
    (void)row; (void)col; (void)user;
    cp_table_text(u, r, "Cell", u->theme.text);
}

static void test_table_internal_selected_and_scroll_tab_skip(void) {
    cp_ui u; cp_ui_init(&u, fake_text, NULL);
    cp_table_column cols[] = {{"Col", 120, false, false, CP_CELL_START, 0, 0}};
    float scroll = 0;
    cp_table_options opts = cp_table_default_options();
    opts.selected = NULL;

    /* Click row 1 (header is 0..24, row 0 is 24..48, row 1 is 48..72). */
    cp_input in = {0}; in.mouse_x = 40; in.mouse_y = 60; in.pressed = in.released = true;
    cp_ui_begin(&u, &canvas, &in, 0, 0.016f);
    cp_table_result res = cp_table_ex(&u, 700, (cp_rect){0, 0, 200, 120}, cols, 1, 10, 24, &scroll, opts, table_cell, NULL);
    cp_ui_end(&u);
    CHECK(res.clicked == 1 && res.changed && u.focus == 700);

    /* Down arrow moves from row 1 -> row 2; Enter activates row 2. */
    in = (cp_input){0}; in.down_key = true;
    cp_ui_begin(&u, &canvas, &in, 0, 0.016f);
    res = cp_table_ex(&u, 700, (cp_rect){0, 0, 200, 120}, cols, 1, 10, 24, &scroll, opts, table_cell, NULL);
    cp_ui_end(&u);
    CHECK(res.changed);

    in = (cp_input){0}; in.enter = true;
    cp_ui_begin(&u, &canvas, &in, 0, 0.016f);
    res = cp_table_ex(&u, 700, (cp_rect){0, 0, 200, 120}, cols, 1, 10, 24, &scroll, opts, table_cell, NULL);
    cp_ui_end(&u);
    CHECK(res.activated == 2);

    /* Scrollbar track is skipped by Tab. */
    cp_ui_begin(&u, &canvas, NULL, 0, 0.016f);
    cp_button(&u, 801, (cp_rect){0, 0, 100, 30}, "A");
    cp_scroll_token st = cp_scroll_begin(&u, 802, (cp_rect){0, 40, 200, 100}, 400, &scroll);
    cp_scroll_end(&u, st);
    cp_button(&u, 803, (cp_rect){0, 150, 100, 30}, "B");
    cp_ui_end(&u);

    u.focus = 801;
    in = (cp_input){0}; in.tab = true;
    cp_ui_begin(&u, &canvas, &in, 0, 0.016f);
    cp_button(&u, 801, (cp_rect){0, 0, 100, 30}, "A");
    st = cp_scroll_begin(&u, 802, (cp_rect){0, 40, 200, 100}, 400, &scroll);
    cp_scroll_end(&u, st);
    cp_button(&u, 803, (cp_rect){0, 150, 100, 30}, "B");
    cp_ui_end(&u);
    CHECK(u.focus == 803);
    cp_ui_dispose(&u);
}

static void test_cancel_and_edit_single_pass(void) {
    cp_ui u; cp_ui_init(&u, fake_text, NULL);
    cp_color col = {0.2f, 0.4f, 0.6f, 1.0f};
    cp_input in = {0}; in.mouse_x = 100; in.mouse_y = 60; in.pressed = in.down = true;
    cp_ui_begin(&u, &canvas, &in, 0, 0.016f);
    cp_color_picker(&u, 900, (cp_rect){0, 0, 200, 200}, &col);
    cp_ui_end(&u);
    cp_color after_press = col;

    in = (cp_input){0}; in.mouse_x = 199; in.mouse_y = 1; in.down = true; in.cancel = true;
    cp_ui_begin(&u, &canvas, &in, 0, 0.016f);
    CHECK(!cp_color_picker(&u, 900, (cp_rect){0, 0, 200, 200}, &col));
    cp_ui_end(&u);
    CHECK(memcmp(&col, &after_press, sizeof col) == 0);

    float frac = 0.5f; cp_rect a, b;
    in = (cp_input){0}; in.mouse_x = 100; in.mouse_y = 20; in.pressed = in.down = true;
    cp_ui_begin(&u, &canvas, &in, 0, 0.016f);
    cp_resizable(&u, 910, (cp_rect){0, 0, 208, 100}, true, &frac, 0.1f, 0.9f, &a, &b);
    cp_ui_end(&u);
    float frac_after = frac;

    in = (cp_input){0}; in.mouse_x = 190; in.mouse_y = 20; in.down = true; in.cancel = true;
    cp_ui_begin(&u, &canvas, &in, 0, 0.016f);
    CHECK(!cp_resizable(&u, 910, (cp_rect){0, 0, 208, 100}, true, &frac, 0.1f, 0.9f, &a, &b));
    cp_ui_end(&u);
    CHECK(fabsf(frac - frac_after) < 1e-6f);

    /* Single-pass cp_text_input_ex on text change: exact same scene commands as idle frame + 1 EDIT access node. */
    cp_scene *scene = cp_scene_create();
    CHECK(scene != NULL);
    char buf[64] = "a";
    cp_edit_options opts = {.clearable = true};
    u.focus = 920;

    cp_scene_begin(scene, &canvas);
    cp_ui_begin(&u, &canvas, NULL, 0, 0.016f);
    cp_text_input_ex(&u, 920, (cp_rect){10, 10, 200, 36}, buf, sizeof buf, opts);
    cp_ui_end(&u);
    cp_scene_stats idle_stats = {0};
    cp_scene_end(scene, &idle_stats);

    in = (cp_input){0}; strcpy(in.text, "b");
    cp_scene_begin(scene, &canvas);
    cp_ui_begin(&u, &canvas, &in, 0, 0.016f);
    CHECK(cp_text_input_ex(&u, 920, (cp_rect){10, 10, 200, 36}, buf, sizeof buf, opts));
    cp_ui_end(&u);
    cp_scene_stats edit_stats = {0};
    cp_scene_end(scene, &edit_stats);
    CHECK(strcmp(buf, "ab") == 0);
    CHECK(edit_stats.commands == idle_stats.commands);

    size_t edit_nodes = 0;
    for (size_t i = 0; i < cp_access_count(&u); i++) {
        cp_access_node n;
        if (cp_access_get(&u, i, &n) && n.id == 920 && n.role == CP_ACCESS_EDIT) edit_nodes++;
    }
    CHECK(edit_nodes == 1);
    cp_scene_dispose(scene);
    cp_ui_dispose(&u);
}

int main(void) {
    CHECK(cp_canvas_init(&canvas, pixels, 800, 600, 800, 1.0f));
    test_unified_cp_side();
    test_tabs_and_tree_navigation();
    test_calendar_keyboard_renders_all_days();
    test_arc_past_three_pi();
    test_nested_popups_and_right_click();
    test_table_internal_selected_and_scroll_tab_skip();
    test_cancel_and_edit_single_pass();
    printf("phase1 regressions checks=%d failures=%d\n", checks, failures);
    return failures ? 1 : 0;
}
