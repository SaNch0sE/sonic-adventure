#include "scene.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>

struct scene_counts scene_counts;

/* ---- things by their id. ids only rise and few live at once, so they hash to their low bits ---- */
struct ids {
    uint32_t *keys; /* 0: an empty place. an id is kept as id + 1 */
    void **things;
    uint32_t size, held; /* size is a power of two */
};
static struct ids meshes, materials, lists, shades;

static uint32_t ids_home(const struct ids *t, uint32_t id)
{
    uint32_t at = id & (t->size - 1);

    while (t->keys[at] && t->keys[at] != id + 1) {
        at = (at + 1) & (t->size - 1);
    }
    return at;
}

static void *ids_find(const struct ids *t, uint32_t id)
{
    return t->size ? t->things[ids_home(t, id)] : NULL;
}

/* the old thing under id, or null */
static void *ids_put(struct ids *t, uint32_t id, void *thing)
{
    if (t->held * 2 >= t->size) {
        struct ids old = *t;

        t->size = old.size ? old.size * 2 : 1024;
        t->keys = calloc(t->size, sizeof *t->keys);
        t->things = calloc(t->size, sizeof *t->things);
        if (!t->keys || !t->things) {
            abort();
        }
        for (uint32_t i = 0; i < old.size; i++) {
            if (old.keys[i]) {
                uint32_t at = ids_home(t, old.keys[i] - 1);

                t->keys[at] = old.keys[i];
                t->things[at] = old.things[i];
            }
        }
        free(old.keys);
        free(old.things);
    }
    uint32_t at = ids_home(t, id);
    void *before = t->things[at];

    t->held += !t->keys[at];
    t->keys[at] = id + 1;
    t->things[at] = thing;
    return before;
}

static void *ids_take(struct ids *t, uint32_t id)
{
    uint32_t at, next;
    void *thing;

    if (!t->size || !t->keys[at = ids_home(t, id)]) {
        return NULL;
    }
    thing = t->things[at];
    t->held--;
    /* each later one of the run that may move into the gap does */
    for (next = (at + 1) & (t->size - 1); t->keys[next]; next = (next + 1) & (t->size - 1)) {
        uint32_t home = (t->keys[next] - 1) & (t->size - 1);

        if (((next - home) & (t->size - 1)) >= ((next - at) & (t->size - 1))) {
            t->keys[at] = t->keys[next];
            t->things[at] = t->things[next];
            at = next;
        }
    }
    t->keys[at] = 0;
    t->things[at] = NULL;
    return thing;
}

/* ---- a mesh: an NJS_MODEL in the record's bytes, as the SH-4 lays it out ---- */
enum { MODEL_SIZE = 40, SET_SIZE = 24, STRIP_REVERSED = 0x8000, STRIP_COUNT = 0x7fff, MATERIAL_ID = 0x3fff };

static uint16_t u16(const uint8_t *at) { uint16_t v; memcpy(&v, at, 2); return v; }
static uint32_t u32(const uint8_t *at) { uint32_t v; memcpy(&v, at, 4); return v; }

/* the place of address in the bytes where count more lie there, else size */
static uint32_t place(uint32_t address, uint32_t count, uint32_t size)
{
    uint32_t at = address - SA_CAP_INLINE_BASE;

    return at <= size && count <= size - at ? at : size;
}

/* count each set's corners and triangles. 0 where a set leaves the bytes */
static int sizes(const uint8_t *b, uint32_t size, uint32_t sets, uint32_t count, uint32_t *corners, uint32_t *triangles)
{
    *corners = *triangles = 0;
    for (uint32_t s = 0; s < count; s++) {
        const uint8_t *set = b + sets + s * SET_SIZE;
        uint32_t kind = u16(set) >> 14, polygons = u16(set + 2), own = 0;
        uint32_t at = place(u32(set + 4), 0, size);

        for (uint32_t p = 0; p < polygons; p++) {
            uint32_t n = kind == 0 ? 3 : 4;

            if (kind > 1) {
                if (size - at < 2) {
                    return 0;
                }
                n = u16(b + at) & STRIP_COUNT;
                at += 2;
            }
            if (size - at < n * 2) {
                return 0;
            }
            at += n * 2;
            own += n;
            *triangles += n > 2 ? n - 2 : 0;
        }
        if (u32(set + 20) && place(u32(set + 20), own * 4, size) == size && own) {
            return 0;
        }
        *corners += own;
    }
    return 1;
}

static struct scene_mesh *mesh_read(const struct scene_sink *sink, uint32_t id, const uint8_t *b, uint32_t size)
{
    uint32_t points, normals, count, sets, set_count, corners, triangles;
    struct scene_mesh *mesh;
    uint8_t *room;

    if (size < MODEL_SIZE) {
        return NULL;
    }
    count = u32(b + 8);
    set_count = u16(b + 20);
    points = count <= 2048 ? place(u32(b), count * 12, size) : size;
    normals = u32(b + 4) && count <= 2048 ? place(u32(b + 4), count * 12, size) : 0;
    sets = place(u32(b + 12), set_count * SET_SIZE, size);
    if (points == size || normals == size || sets == size || !sizes(b, size, sets, set_count, &corners, &triangles) ||
        corners > 0xffff || !(mesh = calloc(1, sizeof *mesh + set_count * sizeof *mesh->sets))) {
        return NULL;
    }
    room = (sink->room ? sink->room : malloc)(corners * sizeof *mesh->vertices + triangles * 3 * sizeof *mesh->indices);
    if (!room) {
        free(mesh);
        return NULL;
    }
    mesh->id = id;
    mesh->vertices = (struct scene_vertex *)room;
    mesh->indices = (uint16_t *)(room + corners * sizeof *mesh->vertices);
    mesh->sets = (struct scene_set *)(mesh + 1);
    mesh->set_count = set_count;
    mesh->point_count = count;
    mesh->materials = u16(b + 22);
    mesh->has_normals = normals != 0;
    for (uint32_t s = 0; s < set_count; s++) {
        const uint8_t *set = b + sets + s * SET_SIZE;
        uint32_t kind = u16(set) >> 14, polygons = u16(set + 2);
        uint32_t at = place(u32(set + 4), 0, size);
        uint32_t uv = u32(set + 20) ? place(u32(set + 20), 0, size) : 0;
        struct scene_set *out = &mesh->sets[s];
        float low[3] = {INFINITY, INFINITY, INFINITY}, high[3] = {-INFINITY, -INFINITY, -INFINITY};

        out->first = mesh->index_count;
        out->vertex = mesh->vertex_count;
        out->material = u16(set) & MATERIAL_ID;
        out->has_uv = uv != 0;
        if (out->material >= mesh->materials) {
            mesh->materials = out->material + 1U;
        }
        for (uint32_t p = 0; p < polygons; p++) {
            uint32_t n = kind == 0 ? 3 : 4, reversed = 0, first = mesh->vertex_count;

            if (kind > 1) {
                n = u16(b + at);
                reversed = n >> 15;
                n &= STRIP_COUNT;
                at += 2;
            }
            for (uint32_t k = 0; k < n; k++, at += 2) {
                struct scene_vertex v = {.point = u16(b + at)};

                if (v.point >= count) {
                    if (sink->gone) {
                        sink->gone(mesh);
                    } else {
                        free(room);
                    }
                    free(mesh);
                    return NULL;
                }
                memcpy(v.at, b + points + v.point * 12U, 12);
                for (int j = 0; j < 3; j++) {
                    low[j] = fminf(low[j], v.at[j]);
                    high[j] = fmaxf(high[j], v.at[j]);
                }
                if (normals) {
                    memcpy(v.normal, b + normals + v.point * 12U, 12);
                }
                if (uv) {
                    memcpy(v.uv, b + uv, 4);
                    uv += 4;
                }
                mesh->vertices[mesh->vertex_count++] = v;
            }
            /* a strip's triangles turn by turns, and a reversed strip's the other way */
            for (uint32_t i = 0; i + 2 < n; i++) {
                uint32_t flip = (i & 1) ^ reversed;
                uint16_t *index = &mesh->indices[mesh->index_count];

                index[0] = (uint16_t)(first + i + flip);
                index[1] = (uint16_t)(first + i + !flip);
                index[2] = (uint16_t)(first + i + 2);
                mesh->index_count += 3;
            }
        }
        out->count = mesh->index_count - out->first;
        out->vertices = mesh->vertex_count - out->vertex;
        for (int j = 0; j < 3 && out->vertices; j++) {
            out->middle[j] = (low[j] + high[j]) / 2;
            out->reach[j] = (high[j] - low[j]) / 2;
        }
    }
    return mesh;
}

static void mesh_drop(const struct scene_sink *sink, struct scene_mesh *mesh)
{
    if (!mesh) {
        return;
    }
    if (sink->gone) {
        sink->gone(mesh);
    } else {
        free(mesh->vertices);
    }
    free(mesh);
    scene_counts.meshes--;
}

static void shade_drop(struct scene_shade *shade)
{
    if (shade) {
        free(shade->lights);
        free(shade);
    }
}

/* ---- the records ---- */
static sa_view views[SA_VIEWS + 1]; /* the picture's own, then those its draws name */
static sa_lights *lights_next; /* an SA_REC_LIGHTS' goes just before its shade */

static void let_go(const struct scene_sink *sink, const sa_cap_life *life)
{
    switch (life->kind) {
    case SA_KIND_MESH:
        mesh_drop(sink, ids_take(&meshes, life->id));
        break;
    case SA_KIND_TEXTURE:
        if (sink->texture_gone) {
            sink->texture_gone(life->id);
        }
        break;
    case SA_KIND_MATERIAL:
        free(ids_take(&lists, life->id));
        break;
    case SA_CAP_MATERIAL:
        free(ids_take(&materials, life->id));
        break;
    case SA_REC_SHADE:
        shade_drop(ids_take(&shades, life->id));
        break;
    default:
        break;
    }
}

static void list_read(const uint8_t *at, uint32_t size)
{
    sa_cap_materials head;
    struct scene_list *list;

    memcpy(&head, at, sizeof head);
    if (size < sizeof head + head.count * 4U || !(list = malloc(sizeof *list + head.count * sizeof list->materials[0]))) {
        return;
    }
    list->id = head.materials;
    list->count = head.count;
    for (uint32_t i = 0; i < head.count; i++) {
        const sa_cap_material *material = ids_find(&materials, u32(at + sizeof head + i * 4));

        if (!material) {
            scene_counts.refused++;
            free(list);
            return;
        }
        list->materials[i] = *material;
    }
    free(ids_put(&lists, list->id, list));
}

static void draw_read(const struct scene_sink *sink, const uint8_t *at)
{
    sa_draw draw;
    struct scene_mesh *mesh;
    const struct scene_list *list;
    const struct scene_shade *shade;

    memcpy(&draw, at, sizeof draw);
    mesh = ids_find(&meshes, (uint32_t)draw.mesh);
    list = ids_find(&lists, (uint32_t)draw.materials);
    shade = ids_find(&shades, draw.shade);
    if (!mesh || !list || !shade || list->count < mesh->materials || draw.view > SA_VIEWS) {
        scene_counts.refused++;
        return;
    }
    scene_counts.draws++;
    scene_counts.triangles += mesh->index_count / 3;
    if (sink->draw) {
        sink->draw(&draw, mesh, list, shade, &views[draw.view]);
    }
}

static void *copied(const void *from, size_t bytes)
{
    void *to = malloc(bytes);

    if (!to) {
        abort();
    }
    return memcpy(to, from, bytes);
}

void scene_take(const struct scene_sink *sink, const uint8_t *records, size_t bytes)
{
    size_t at = 0;

    while (bytes - at >= sizeof(sa_record_head)) {
        const uint8_t *r = records + at;
        uint32_t kind = u16(r), size = u16(r + 2);

        if (size < sizeof(sa_record_head) || size > bytes - at) {
            scene_counts.refused++;
            return;
        }
        at += size;
        switch (kind) {
        case SA_CAP_MESH: {
            uint32_t id = u32(r + 4);
            struct scene_mesh *mesh = mesh_read(sink, id, r + sizeof(sa_cap_mesh), size - (uint32_t)sizeof(sa_cap_mesh));

            if (!mesh) {
                scene_counts.refused++;
                break;
            }
            if (++scene_counts.meshes > scene_counts.meshes_most) {
                scene_counts.meshes_most = scene_counts.meshes;
            }
            mesh_drop(sink, ids_put(&meshes, id, mesh));
            break;
        }
        case SA_CAP_MATERIAL:
            free(ids_put(&materials, u32(r + 4), copied(r, sizeof(sa_cap_material))));
            break;
        case SA_CAP_MATERIALS:
            list_read(r, size);
            break;
        case SA_REC_LIGHTS:
            free(lights_next);
            lights_next = copied(r, sizeof(sa_lights));
            break;
        case SA_REC_SHADE: {
            struct scene_shade *shade = calloc(1, sizeof *shade);

            if (!shade) {
                abort();
            }
            memcpy(&shade->shade, r, sizeof shade->shade);
            if (shade->shade.mode == SA_SHADE_LIGHTS && lights_next && lights_next->shade == shade->shade.shade) {
                shade->lights = lights_next;
                lights_next = NULL;
            }
            shade_drop(ids_put(&shades, shade->shade.shade, shade));
            break;
        }
        case SA_CAP_PALETTES:
            if (sink->palettes) {
                sink->palettes((const uint32_t *)(const void *)(r + offsetof(sa_cap_palettes, words)));
            }
            break;
        case SA_CAP_PICTURE: {
            sa_cap_picture picture;

            memcpy(&picture, r, sizeof picture);
            views[0] = picture.view;
            if (sink->picture) {
                sink->picture(&picture);
            }
            break;
        }
        case SA_REC_VIEW: {
            uint32_t id = u32(r + 4);

            if (id >= 1 && id <= SA_VIEWS) {
                /* a further view is its matrix alone */
                views[id] = views[0];
                memcpy(views[id].world_to_view, r + offsetof(sa_picture_view, value) + offsetof(sa_view, world_to_view),
                       sizeof views[id].world_to_view);
            }
            break;
        }
        case SA_REC_DRAW:
            draw_read(sink, r);
            break;
        case SA_CAP_SPRITE:
            if (sink->sprite) {
                const sa_sprite *sprite = (const void *)r;

                sink->sprite(sprite, &views[sprite->view <= SA_VIEWS ? sprite->view : 0]);
            }
            break;
        case SA_CAP_TRIANGLES:
            if (sink->triangles) {
                const sa_triangles *head = (const void *)r;

                sink->triangles(head, (const void *)(head + 1), (size - (uint32_t)sizeof *head) / (uint32_t)sizeof(sa_point),
                                &views[head->view <= SA_VIEWS ? head->view : 0]);
            }
            break;
        case SA_CAP_TEXTURE:
            if (sink->texture) {
                sink->texture((const void *)r);
            }
            break;
        case SA_CAP_TEXELS:
            if (sink->texels) {
                sink->texels(u32(r + 4), r + sizeof(sa_cap_texels), size - (uint32_t)sizeof(sa_cap_texels));
            }
            break;
        case SA_CAP_FREE:
            let_go(sink, (const void *)r);
            break;
        case SA_CAP_END:
            if (sink->end) {
                sink->end((const void *)r);
            }
            break;
        default:
            break;
        }
    }
}
