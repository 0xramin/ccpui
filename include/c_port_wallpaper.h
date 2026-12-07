#ifndef C_PORT_WALLPAPER_H
#define C_PORT_WALLPAPER_H
#include "c_port.h"
#ifdef __cplusplus
extern "C" {
#endif
typedef enum {CP_WALL_FILL,CP_WALL_FIT,CP_WALL_STRETCH,CP_WALL_TILE} cp_wall_fit;
typedef struct cp_wallpaper cp_wallpaper;
cp_wallpaper *cp_wallpaper_create(int width,int height,const uint8_t *rgba,size_t bytes,float opacity,cp_wall_fit);
void cp_wallpaper_destroy(cp_wallpaper *);
/* Image mapping is relative to the whole canvas; surfaces at different positions
 * reveal the same background. The wallpaper must remain alive until scene end and any later scene replay.
 * Surface color is opaque; image alpha contributes black like upstream CPUI. */
bool cp_wallpaper_surface(cp_canvas *,cp_wallpaper *,cp_rect,float radius,uint32_t surface);
#ifdef __cplusplus
}
#endif
#endif
