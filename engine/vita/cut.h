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
/* cut corner, whose depths are z. it gives the pieces ahead of the eye, three vertices each to out, and their depths to zs,
 * and returns their count, at most most */
uint32_t cut_triangle(const struct scene_vertex corner[3], const float z[3], struct scene_vertex *out, float *zs, uint32_t most);
#ifdef __cplusplus
}
#endif
#endif
