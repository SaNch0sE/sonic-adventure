/* a see-through triangle too deep for one place in the blend list, cut where it crosses planes of depth. the PowerVR sorts
 * each pixel, where this renderer sorts triangles: the sea is two of them, from far behind the eye to the horizon */
#ifndef VITA_CUT_H
#define VITA_CUT_H
#include <stdint.h>

#include "scene.h"

#ifdef __cplusplus
extern "C" {
#endif
/* whether a triangle from depth low to high is to be cut */
int cut_wanted(float low, float high);
/* how far past the screen's edges a cut keeps: a point shows where |x| and |y| are at most its depth, and the pieces
 * reach a little beyond, for the filter's and the sort's margins */
#define CUT_EDGE 1.02F
/* cut corner, which the GPU sees at at: x, y and the depth. it gives the pieces ahead of the eye and inside the screen's
 * edges, three vertices each to out, and their depths to zs, and returns their count, at most most */
uint32_t cut_triangle(const struct scene_vertex corner[3], const float at[3][3], struct scene_vertex *out, float *zs,
                      uint32_t most);
/* whether a see-through set hides what lies behind it: blended by its alpha, which is 254 of 255 or more, under no
 * texture or one of format (texels.h) with no alpha of its own. the title's water is so, 4,000 triangles at 254. drawn
 * as the opaque are, it differs by a step of a color at most, and the sort never sees it. alpha is what the set's points
 * take, and format is any where it has no texture */
int cut_hides(const sa_cap_material *m, uint32_t alpha, uint32_t format);
#ifdef __cplusplus
}
#endif
#endif
