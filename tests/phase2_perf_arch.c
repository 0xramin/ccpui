#include "c_port.h"
#include "c_port_draw.h"
#include "c_port_layout.h"
#include "c_port_rich.h"
#include "c_port_scene.h"
#include "c_port_widgets.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int checks, failures;
#define CHECK(x) do{checks++;if(!(x)){if(failures<20)fprintf(stderr,"FAIL line=%d: %s\n",__LINE__,#x);failures++;}}while(0)

typedef struct {
    unsigned measures, draws;
    cp_rect first_draw_rect;
    bool has_draw_rect;
} trace_ctx;

static float trace_text(void *user, cp_canvas *c, cp_rect r, const char *s, float size, uint32_t color, bool draw) {
    trace_ctx *ctx = user;
    (void)c; (void)color; (void)size;
    if (!s) return 0.0f;
    if (ctx) {
        if (draw) {
            ctx->draws++;
            if (!ctx->has_draw_rect) {
                ctx->first_draw_rect = r;
                ctx->has_draw_rect = true;
            }
        } else {
            ctx->measures++;
        }
    }
    return (float)strlen(s) * 8.0f;
}

static void test_color_picker_cached(void) {
    uint32_t *buf = calloc((size_t)300 * 300, sizeof(uint32_t));
    CHECK(buf != NULL);
    if (!buf) return;
    cp_canvas c;
    CHECK(cp_canvas_init(&c, buf, 300, 300, 300, 1.0f));
    cp_scene *scene = cp_scene_create();
    CHECK(scene != NULL);
    cp_ui u;
    trace_ctx tc = {0};
    cp_ui_init(&u, trace_text, &tc);

    cp_color col = {0.9f, 0.1f, 0.1f, 1.0f};
    cp_scene_stats stats = {0};
    CHECK(cp_scene_begin(scene, &c));
    cp_ui_begin(&u, &c, NULL, 0.0f, 0.0f);
    cp_color_picker(&u, 100, (cp_rect){20, 20, 200, 200}, &col);
    cp_ui_end(&u);
    CHECK(cp_scene_end(scene, &stats));
    CHECK(!u.failed);
    CHECK(stats.commands <= 32);

    uint32_t tl = buf[25 * 300 + 25];
    uint32_t tr = buf[25 * 300 + 210];
    uint32_t bl = buf[145 * 300 + 25];
    CHECK(tl != tr && tr != bl && tl != bl);

    col = (cp_color){0.1f, 0.1f, 0.9f, 1.0f};
    CHECK(cp_scene_begin(scene, &c));
    cp_ui_begin(&u, &c, NULL, 0.016f, 0.016f);
    cp_color_picker(&u, 100, (cp_rect){20, 20, 200, 200}, &col);
    cp_ui_end(&u);
    CHECK(cp_scene_end(scene, &stats));
    uint32_t tr2 = buf[25 * 300 + 210];
    CHECK(tr2 != tr);

    cp_scene_dispose(scene);
    cp_ui_dispose(&u);
    free(buf);
}

static void test_rich_text_cache(void) {
    uint32_t *buf = calloc((size_t)400 * 300, sizeof(uint32_t));
    CHECK(buf != NULL);
    if (!buf) return;
    cp_canvas c;
    CHECK(cp_canvas_init(&c, buf, 400, 300, 400, 1.0f));
    cp_ui u;
    trace_ctx tc = {0};
    cp_ui_init(&u, trace_text, &tc);
    cp_rich_run runs[] = {
        {.text = "Hello ", .kind = CP_RICH_TEXT},
        {.text = "world!", .kind = CP_RICH_LINK, .key = 42}
    };
    cp_rich_options opt = {.wrap = true, .size = 16.0f, .line_height = 24.0f};

    /* Frame 1: cold cache */
    tc = (trace_ctx){0};
    cp_ui_begin(&u, &c, NULL, 0.0f, 0.0f);
    cp_rich_text(&u, 200, (cp_rect){20, 30, 200, 100}, runs, 2, opt);
    cp_ui_end(&u);
    CHECK(!u.failed && tc.measures > 0 && tc.draws > 0 && tc.has_draw_rect);
    cp_rect orig = tc.first_draw_rect;

    /* Frame 2: identical parameters -> zero measurements */
    tc = (trace_ctx){0};
    cp_ui_begin(&u, &c, NULL, 0.016f, 0.016f);
    cp_rich_text(&u, 200, (cp_rect){20, 30, 200, 100}, runs, 2, opt);
    cp_ui_end(&u);
    CHECK(!u.failed && tc.measures == 0 && tc.draws > 0 && tc.has_draw_rect);
    CHECK(fabsf(tc.first_draw_rect.x - orig.x) < 1e-4f && fabsf(tc.first_draw_rect.y - orig.y) < 1e-4f);

    /* Frame 3: translated origin -> zero measurements, shifted piece positions */
    tc = (trace_ctx){0};
    cp_ui_begin(&u, &c, NULL, 0.032f, 0.016f);
    cp_rich_text(&u, 200, (cp_rect){45, 70, 200, 100}, runs, 2, opt);
    cp_ui_end(&u);
    CHECK(!u.failed && tc.measures == 0 && tc.draws > 0 && tc.has_draw_rect);
    CHECK(fabsf(tc.first_draw_rect.x - (orig.x + 25.0f)) < 1e-4f && fabsf(tc.first_draw_rect.y - (orig.y + 40.0f)) < 1e-4f);

    /* Frame 4: width change invalidates layout */
    tc = (trace_ctx){0};
    cp_ui_begin(&u, &c, NULL, 0.048f, 0.016f);
    cp_rich_text(&u, 200, (cp_rect){45, 70, 120, 100}, runs, 2, opt);
    cp_ui_end(&u);
    CHECK(!u.failed && tc.measures > 0);

    /* Frame 5: text_revision bump invalidates layout */
    u.text_revision++;
    tc = (trace_ctx){0};
    cp_ui_begin(&u, &c, NULL, 0.064f, 0.016f);
    cp_rich_text(&u, 200, (cp_rect){45, 70, 120, 100}, runs, 2, opt);
    cp_ui_end(&u);
    CHECK(!u.failed && tc.measures > 0);

    cp_ui_dispose(&u);
    free(buf);
}

static void draw_4k_scroll(cp_canvas *c, float scroll_y) {
    cp_clear(c, 0xff101820);
    cp_rect vp = {100.0f, 100.0f, 400.0f, 300.0f};
    cp_irect old = cp_clip_push(c, vp);
    void *tok = cp_scene_scroll_begin(c, 77, vp, 0.0f, scroll_y);
    for (int i = 0; i < 30; i++) {
        float y = vp.y + i * 24.0f - scroll_y;
        if (y + 20.0f < vp.y || y > vp.y + vp.h) continue;
        uint32_t color = 0xff224466u + (uint32_t)i * 0x010305u;
        cp_rounded(c, (cp_rect){vp.x + 8.0f, y, vp.w - 16.0f, 18.0f}, 4.0f, color);
    }
    cp_scene_scroll_end(c, tok);
    cp_clip_pop(c, old);
}

static void test_scroll_cache_4k(void) {
    const int W = 3840, H = 2160;
    uint32_t *buf_scene = calloc((size_t)W * H, sizeof(uint32_t));
    uint32_t *buf_ref = calloc((size_t)W * H, sizeof(uint32_t));
    CHECK(buf_scene && buf_ref);
    if (!buf_scene || !buf_ref) { free(buf_scene); free(buf_ref); return; }

    cp_canvas c_scene, c_ref;
    CHECK(cp_canvas_init(&c_scene, buf_scene, W, H, W, 1.0f));
    CHECK(cp_canvas_init(&c_ref, buf_ref, W, H, W, 1.0f));
    cp_scene *scene = cp_scene_create();
    CHECK(scene != NULL);

    draw_4k_scroll(&c_ref, 0.0f);
    CHECK(cp_scene_begin(scene, &c_scene));
    draw_4k_scroll(&c_scene, 0.0f);
    cp_scene_stats stats = {0};
    CHECK(cp_scene_end(scene, &stats));
    CHECK(stats.scroll_cache_bytes > 0 && stats.scroll_cache_bytes < 1024u * 1024u);

    draw_4k_scroll(&c_ref, 4.0f);
    CHECK(cp_scene_begin(scene, &c_scene));
    draw_4k_scroll(&c_scene, 4.0f);
    CHECK(cp_scene_end(scene, &stats));
    CHECK(stats.scroll_reused == 1 && stats.scroll_copied_pixels > 0);
    CHECK(stats.scroll_cache_bytes > 0 && stats.scroll_cache_bytes < 1024u * 1024u);

    bool equal = true;
    for (int y = 100; y < 400; y++) {
        if (memcmp(buf_scene + (size_t)y * W + 100, buf_ref + (size_t)y * W + 100, 400 * sizeof(uint32_t)) != 0) {
            equal = false;
            break;
        }
    }
    CHECK(equal);

    cp_scene_dispose(scene);
    free(buf_scene);
    free(buf_ref);
}

static void test_ui_boxes_integration(void) {
    uint32_t *buf = calloc((size_t)640 * 480, sizeof(uint32_t));
    CHECK(buf != NULL);
    if (!buf) return;
    cp_canvas c;
    CHECK(cp_canvas_init(&c, buf, 640, 480, 640, 1.0f));
    cp_ui u;
    trace_ctx tc = {0};
    cp_ui_init(&u, trace_text, &tc);

    for (int frame = 0; frame < 2; frame++) {
        cp_ui_begin(&u, &c, NULL, frame * 0.016f, 0.016f);
        CHECK(cp_ui_boxes_begin(&u, (cp_rect){20, 20, 400, 60}));
        cp_box_style row = cp_style(CP_ROW);
        row.width = cp_grow(1);
        row.height = cp_grow(1);
        row.gap = 10.0f;
        uint32_t row_id = cp_ui_box_open(&u, row);
        CHECK(row_id != CP_BOX_NONE);
        cp_box_style leaf = cp_style(CP_COLUMN);
        leaf.width = cp_grow(1);
        leaf.height = cp_fixed(40.0f);
        uint32_t leaf_id = cp_ui_box_leaf(&u, leaf, 80.0f, 40.0f);
        cp_box_style text_s = cp_style(CP_COLUMN);
        uint32_t text_id = cp_ui_box_text(&u, text_s, "Hello world", 16.0f, 24.0f);
        CHECK(leaf_id != CP_BOX_NONE && text_id != CP_BOX_NONE);
        CHECK(cp_ui_box_close(&u));
        CHECK(cp_ui_boxes_layout(&u));

        cp_rect leaf_r = cp_ui_box_rect(&u, leaf_id);
        cp_rect text_r = cp_ui_box_rect(&u, text_id);
        CHECK(leaf_r.w > 0.0f && text_r.w > 0.0f);
        CHECK(leaf_r.x + leaf_r.w + 10.0f <= text_r.x + 0.1f);
        CHECK(fabsf((leaf_r.w + 10.0f + text_r.w) - 400.0f) < 0.5f);

        cp_button(&u, 10, leaf_r, "Action");
        cp_label(&u, text_r, "Hello world", u.theme.text);
        cp_ui_end(&u);
        CHECK(!u.failed);
    }

    cp_ui_dispose(&u);
    CHECK(u.boxes_store == NULL);
    free(buf);
}

int main(void) {
    test_color_picker_cached();
    test_rich_text_cache();
    test_scroll_cache_4k();
    test_ui_boxes_integration();
    printf("phase2 perf/arch checks=%d failures=%d\n", checks, failures);
    return failures ? 1 : 0;
}
