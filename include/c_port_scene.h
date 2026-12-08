#ifndef C_PORT_SCENE_H
#define C_PORT_SCENE_H
#include "c_port.h"
#include "c_port_effects.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef struct cp_scene cp_scene;
typedef struct {size_t commands,executed,skipped;uint64_t allocations;cp_irect damage;bool fallback;
    size_t tiles,dirty_tiles,regions;uint64_t raster_pixels;
    unsigned workers; /* scheduled participants including caller; zero if unchanged */
    bool tile_fallback;
    size_t scroll_groups,scroll_reused,scroll_fallbacks,scroll_executed;
    uint64_t scroll_copied_pixels,scroll_raster_pixels;
    size_t scroll_cache_bytes,retained_bytes;
    size_t scroll_patch_regions;uint64_t scroll_patch_pixels;

} cp_scene_stats;
cp_scene *cp_scene_create(void);
void cp_scene_dispose(cp_scene *);
/* A complete frame must begin with cp_clear. Drawing commands copy their data;
 * custom callback user pointers must remain valid until end and any later replay.
 * Pixel storage must
 * remain alive and unmodified between frames. Resize/DPI changes invalidate it. */
bool cp_scene_begin(cp_scene *,cp_canvas *);
bool cp_scene_end(cp_scene *,cp_scene_stats *);
/* Replays the completed scene to another equal-size/scale canvas without
 * rerunning application code. Custom callbacks must honor the supplied canvas.
 * Scenes that used direct framebuffer access cannot be replayed. */
bool cp_scene_replay(cp_scene *,cp_canvas *);
void cp_scene_invalidate(cp_scene *);
/* Windows CPU bands: 0=automatic, 1=serial, 2..16=explicit worker count.
 * Custom callbacks stay serial unless recorded with the parallel extension. */
void cp_scene_set_threads(cp_scene *,unsigned threads);
/* Physical tile edge, 16..512; default 128. Zero selects one union rectangle.
 * Disjoint dirty tiles are coalesced; serial-only callbacks retain union replay.
 * Change outside an active frame. Returns false for invalid input. */
bool cp_scene_set_tile_size(cp_scene *,unsigned pixels);
/* Across all isolated opaque scroll groups. Default 32 MiB; zero disables.
 * Includes cached pixels and retained group commands, not main scene buffers. */
bool cp_scene_set_scroll_cache_budget(cp_scene *,size_t bytes);
/* Internal scoped scroll hooks. Opaque background must be proven from earlier
 * known commands; unknown callbacks and nested parent groups fall back safely. */
void *cp_scene_scroll_begin(cp_canvas *,uint64_t id,cp_rect viewport,float offset_x,float offset_y);
void cp_scene_scroll_end(cp_canvas *,void *token);

typedef struct {unsigned objects;uint64_t creations;} cp_scene_worker_stats;
/* Diagnostics for the shared bounded Windows helper pool (caller participates).
 * trim releases idle work objects. Never call trim from a draw callback. */
cp_scene_worker_stats cp_scene_workers_stats(void);
void cp_scene_workers_trim(void);
/* Flushes recorded commands and switches this frame to direct drawing. Call
 * before reading/writing canvas pixels outside the library (e.g. screenshots).
 * Capture, restore and scroll-copy primitives call this automatically. */
void cp_scene_direct(cp_canvas *);
void cp_scene_overlay_begin(cp_canvas *);
void cp_scene_overlay_end(cp_canvas *);
void cp_scene_overlay_set_owner(cp_canvas *,uint64_t owner);
bool cp_scene_has_recorder(const cp_canvas *);
size_t cp_scene_overlay_mark(const cp_canvas *);
bool cp_scene_overlay_capture_current(cp_canvas *,size_t from_cmd,cp_rect bounds,cp_layer *out,cp_rect *out_rect);
bool cp_scene_overlay_capture_previous(cp_canvas *,uint64_t owner,cp_rect bounds,cp_layer *out,cp_rect *out_rect);
/* Internal extension point for native text and drawing primitives. The bounds
 * must contain every written pixel; opaque=true requires a solid rectangular
 * overwrite over all bounds. Payload is aligned to 16 bytes, copied and compared
 * byte-for-byte; initialize struct padding. Callback must honor canvas clip. */
typedef void (*cp_scene_draw)(cp_canvas *,void *user,const void *payload,size_t bytes);
bool cp_scene_record(cp_canvas *,cp_scene_draw,void *user,cp_irect bounds,bool opaque,const void *data,size_t bytes,const void *extra,size_t extra_bytes);
bool cp_scene_record_parallel(cp_canvas *,cp_scene_draw,void *user,cp_irect bounds,bool opaque,const void *data,size_t bytes,const void *extra,size_t extra_bytes);
/* Private built-in recorder protocol. Comparison proves translated output only
 * in overlap, using exact physical shifts. Uniform succeeds only when this
 * command overwrites the entire tested rect with a single opaque color. */
typedef bool (*cp_scene_shift_equal)(const void *old_data,size_t old_bytes,const void *new_data,size_t new_bytes,int dx,int dy,float scale,cp_irect overlap);
typedef bool (*cp_scene_uniform)(const void *data,size_t bytes,float scale,cp_irect tested,uint32_t *color);
bool cp_scene_record_builtin(cp_canvas *,cp_scene_draw,void *,cp_irect,bool,const void *,size_t,const void *,size_t,cp_scene_shift_equal,cp_scene_uniform);
#ifdef __cplusplus
}
#endif
#endif
