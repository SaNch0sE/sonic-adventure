/* the records of a picture (sa_capture.h), read for a renderer: each draw comes with its mesh, materials, shade and view
 * found, not named. a mesh comes as vertices and indices a GPU takes as they are. nothing here knows the GPU, so
 * engine/tests/vita_scene.cpp holds it to the PC's reading */
#ifndef VITA_SCENE_H
#define VITA_SCENE_H
#include <stddef.h>
#include <stdint.h>

#include "sa_capture.h"

#ifdef __cplusplus
extern "C" {
#endif

struct scene_vertex {
    float at[3];
    float normal[3];
    int16_t uv[2]; /* in 255ths */
    uint16_t point; /* its place among the model's points, which its unlit offset goes by */
    uint16_t own; /* the renderer's, 0 as read */
};
/* a meshset's triangles: count indices from first, each into the mesh's vertices. its vertices are its own, and lie
 * together */
struct scene_set {
    uint32_t first, count;
    uint32_t vertex, vertices; /* the first of them, and how many */
    float middle[3], reach[3]; /* the box they fill: its middle, and half its sides */
    uint16_t material; /* its place in a draw's list */
    uint16_t has_uv;
};
struct scene_mesh {
    uint32_t id;
    struct scene_vertex *vertices;
    uint16_t *indices;
    struct scene_set *sets;
    uint32_t vertex_count, index_count, set_count, point_count, materials;
    int has_normals;
    void *held; /* what the renderer keeps of it */
};
struct scene_list {
    uint32_t id, count;
    sa_cap_material materials[]; /* as they stood at the list's record */
};
struct scene_shade {
    sa_shade shade;
    sa_lights *lights; /* under SA_SHADE_LIGHTS, else null */
};

/* what a reader of the records does with them. any may be null */
struct scene_sink {
    /* a mesh's memory: count bytes a GPU may read, let go by gone */
    void *(*room)(size_t bytes);
    void (*gone)(struct scene_mesh *mesh);
    void (*picture)(const sa_cap_picture *picture);
    void (*palettes)(const uint32_t *words);
    void (*draw)(const sa_draw *draw, struct scene_mesh *mesh, const struct scene_list *list,
                 const struct scene_shade *shade, const sa_view *view);
    void (*sprite)(const sa_sprite *sprite, const sa_view *view);
    void (*triangles)(const sa_triangles *head, const sa_point *points, uint32_t count, const sa_view *view);
    void (*texture)(const sa_cap_texture *texture);
    void (*texels)(uint32_t texture, const uint8_t *bytes, uint32_t count);
    void (*texture_gone)(uint32_t texture);
    void (*end)(const sa_cap_end *end);
};

struct scene_counts {
    uint32_t meshes, meshes_most, lists, shades;
    /* draws left out: no such mesh, list or shade, or a mesh that can't be read or has no room */
    uint32_t refused;
    uint64_t draws, triangles;
};
extern struct scene_counts scene_counts;

void scene_take(const struct scene_sink *sink, const uint8_t *records, size_t bytes);

#ifdef __cplusplus
}
#endif
#endif
