/* what the CPU places: sprites, strips, lines and the full drawer's lit models, by engine/pc/scene.cpp's and ninja.cpp's
 * rules. nothing here knows the GPU: engine/tests/vita_loose.cpp holds it to the PC's */
#ifndef VITA_LOOSE_H
#define VITA_LOOSE_H
#include <stdint.h>

#include "scene.h"

#ifdef __cplusplus
extern "C" {
#endif
struct loose_vertex {
    float at[3]; /* the clip space's x, y and w. its z is 1, as depth is 1/w */
    float uv[2];
    uint32_t base, offset; /* ARGB */
};
/* two triangles, or none where Ninja drops it. z gets its depth for the sort. it returns the count of vertices */
uint32_t loose_sprite(const sa_sprite *s, const sa_view *v, struct loose_vertex out[6], float *z);
/* the most vertices t makes */
uint32_t loose_room(const sa_triangles *t);
/* t's triangles, or its lines as two each. zs gets each triangle's depth */
uint32_t loose_triangles(const sa_triangles *t, const sa_point *points, const sa_view *v, struct loose_vertex *out, float *zs);
/* a meshset under SA_SHADE_LIGHTS: count vertices. lights may be null */
void loose_lit(const sa_draw *d, const struct scene_vertex *vertices, const uint16_t *indices, uint32_t count,
               const sa_cap_material *m, const sa_lights *lights, const sa_view *v, struct loose_vertex *out);
#ifdef __cplusplus
}
#endif
#endif
