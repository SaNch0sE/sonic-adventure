/* the screen filter on the Vita (engine/sa1/filters.h names them). with a filter on, gxm.c draws each picture into an
 * offscreen colour and depth/stencil surface of its own, as vita2d's frame has them, and at the picture's end draws that
 * to vita2d's frame through the filter's shader in one pass. with the filter Off none of this runs.
 *
 * the draw thread calls filter_active, filter_begin and filter_present; filter_set may come from another thread */
#ifndef VITA_FILTER_H
#define VITA_FILTER_H
#include <psp2/gxm.h>
#include <vita2d.h>

#include "../sa1/filters.h"

/* the render target, its surfaces and texture, the shaders, made once and kept. filter_active calls it on the draw
 * thread when a filter first comes on; with the filter Off nothing is made. 0 on failure, which the log explains and
 * which gives back what was made: the filter then stays Off */
int filter_init(void);
/* the choice the next picture takes up, at its on_picture */
void filter_set(const struct filter_choice *c);
/* once at each picture's start: takes up what filter_set gave, and says whether this picture goes offscreen */
int filter_active(void);
/* the offscreen colour surface, and the scene on it: begin as vita2d_start_drawing would, end with vita2d_end_drawing */
SceGxmColorSurface *filter_surface(void);
void filter_begin(void);
/* inside a vita2d drawing pass: the whole screen, black, and the offscreen picture's x..x+width, 0..544 through the
 * filter's shader at the same place. c NULL: the choice filter_active took up. 0 when it drew nothing: no offscreen
 * picture, the filter Off, or its shader not compiled */
int filter_present(float x, float width, const struct filter_choice *c);
/* mark folded with the filters' shader sources, for shaders.bin's mark: a change to one makes them all again */
uint32_t filter_source_mark(uint32_t mark);
/* the last picture drawn offscreen, unfiltered, or NULL before filter_init */
vita2d_texture *filter_picture(void);

#endif
