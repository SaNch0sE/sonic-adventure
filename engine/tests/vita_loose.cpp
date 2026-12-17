/* what the Vita's CPU places (engine/vita/loose.c) against the PC's scene (engine/pc/scene.cpp), corner for corner, for
 * every sprite, strip, line and fully lit model of a capture. vita_loose CAPTURE */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include <map>
#include <string>
#include <vector>

#include "basic.h"
#include "loose.h"
#include "rules.h"
#include "scene.h"

#include "../pc/scene.h"

static std::map<uint32_t, pc::Model> truth;
static uint64_t sprites, strips, lines, lit, dropped, corners, differ;
static pc::Scene pc_scene;
static float worst;

static void open_under(const sa_view *v)
{
    sa_picture picture = {};

    picture.view = *v;
    pc_scene.begin(picture);
}
static bool near_to(float a, float b, float size)
{
    float off = fabsf(a - b) / (size > 1.0F ? size : 1.0F);

    worst = off > worst && off < 2e-6F ? off : worst;
    return off < 2e-6F;
}
/* each of the PC's corners as draw.vert places it */
static void compare(const std::vector<loose_vertex> &got, const char *what, const sa_view *v)
{
    const std::vector<pc::Vertex> &want = pc_scene.vertices();
    const float *m = v->world_to_view;
    bool same = got.size() == want.size();
    size_t i = 0;

    for (const pc::Batch &b : pc_scene.batches()) {
        for (uint32_t k = 0; same && k < b.count; k++, i++) {
            const pc::Vertex &c = want[i];
            const loose_vertex &g = got[i];
            float x, y, z, a[3];

            if (b.state.flags & pc::BATCH_SCREEN) {
                x = c.at[0] * c.at[2], y = c.at[1] * c.at[2], z = c.at[2];
            } else {
                for (int j = 0; j < 3; j++) {
                    a[j] = m[j * 4] * c.at[0] + m[j * 4 + 1] * c.at[1] + m[j * 4 + 2] * c.at[2] + m[j * 4 + 3];
                }
                x = v->focal[0] * a[0] + v->center[0] * a[2], y = v->focal[1] * a[1] + v->center[1] * a[2], z = a[2];
            }
            float size = fabsf(x / 320) + fabsf(y / 240) + fabsf(z);
            uint32_t base = (g.base & 0xff00ff00U) | (g.base >> 16 & 0xff) | (g.base & 0xff) << 16;
            uint32_t offset = (g.offset & 0xff00ff00U) | (g.offset >> 16 & 0xff) | (g.offset & 0xff) << 16;
            same = near_to(g.at[0], x / 320 - z, size) && near_to(g.at[1], z - y / 240, size) && near_to(g.at[2], z, size) &&
                   near_to(g.uv[0], c.uv[0], fabsf(c.uv[0])) && near_to(g.uv[1], c.uv[1], fabsf(c.uv[1])) && base == c.base &&
                   offset == c.offset;
            corners++;
            if (!same && differ < 5) {
                printf("%s corner %zu: (%g %g %g) (%g %g) %08x %08x, the PC's (%g %g %g) (%g %g) %08x %08x\n", what, i,
                       (double)g.at[0], (double)g.at[1], (double)g.at[2], (double)g.uv[0], (double)g.uv[1], base, offset,
                       (double)(x / 320 - z), (double)(z - y / 240), (double)z, (double)c.uv[0], (double)c.uv[1], c.base, c.offset);
            }
        }
    }
    if (got.size() != want.size() && differ < 5) {
        printf("%s: %zu corners, the PC's %zu\n", what, got.size(), want.size());
    }
    differ += !same;
}

static void sprite(const sa_sprite *s, const sa_view *v)
{
    std::vector<loose_vertex> got(6);
    float z;

    sprites++;
    got.resize(loose_sprite(s, v, got.data(), &z));
    dropped += got.empty();
    open_under(v);
    pc_scene.sprite(*s, 1);
    pc_scene.finish();
    compare(got, "sprite", v);
}
static void triangles(const sa_triangles *t, const sa_point *p, uint32_t, const sa_view *v)
{
    std::vector<loose_vertex> got(loose_room(t));
    std::vector<float> zs(got.size() / 3 + 1);

    (t->form == SA_TRIANGLES_LINES ? lines : strips)++;
    got.resize(loose_triangles(t, p, v, got.data(), zs.data()));
    /* as the opaque go, in the points' order */
    sa_triangles solid = *t;
    solid.flags &= static_cast<uint8_t>(~SA_TRIANGLES_BLEND);
    open_under(v);
    pc_scene.triangles(solid, p, 1);
    pc_scene.finish();
    compare(got, t->form == SA_TRIANGLES_LINES ? "line" : "strip", v);
}
static void draw(const sa_draw *d, struct scene_mesh *mesh, const struct scene_list *list, const struct scene_shade *shade,
                 const sa_view *v)
{
    if (shade->shade.mode != SA_SHADE_LIGHTS) {
        return;
    }
    const pc::Model &m = truth.at(static_cast<uint32_t>(d->mesh));
    std::vector<uint32_t> sets; /* words, so each set's floats lie aligned */
    std::vector<sa_material> materials(list->count);
    std::vector<uint32_t> textures(list->count, 1);
    std::vector<loose_vertex> got(mesh->index_count);
    pc::MeshView view;

    for (const pc::Meshset &set : m.meshsets) {
        sa_meshset head = {};

        head.corners = static_cast<decltype(head.corners)>(set.corners.size());
        head.material = static_cast<decltype(head.material)>(set.material);
        head.flags = set.uv.empty() ? 0 : SA_MESHSET_UV;
        size_t at = sets.size() * 4, uv_at = at + pc::meshset_uv_at(head);
        sets.resize((at + pc::meshset_bytes(head)) / 4);
        uint8_t *to = reinterpret_cast<uint8_t *>(sets.data());
        memcpy(to + at, &head, sizeof head);
        for (size_t c = 0; c < set.corners.size(); c++) {
            uint16_t corner = static_cast<uint16_t>(set.corners[c]);

            memcpy(to + at + sizeof head + c * 2, &corner, 2);
        }
        if (!set.uv.empty()) {
            memcpy(to + uv_at, set.uv.data(), set.uv.size() * 4);
        }
    }
    view.points = m.points.data();
    view.normals = m.normals.empty() ? nullptr : m.normals.data();
    view.sets = reinterpret_cast<const uint8_t *>(sets.data());
    view.count = static_cast<uint32_t>(m.points.size() / 3);
    view.meshsets = static_cast<uint32_t>(m.meshsets.size());
    view.materials = m.materials;
    view.triangles = mesh->index_count / 3;
    for (uint32_t i = 0; i < list->count; i++) {
        const sa_cap_material &from = list->materials[i];

        materials[i].specular = from.specular;
        materials[i].diffuse = from.diffuse;
        materials[i].exponent = from.exponent;
        /* as the opaque go, in the mesh's order */
        materials[i].flags = static_cast<uint16_t>(from.flags & ~SA_MAT_BLEND);
    }
    for (uint32_t i = 0; i < mesh->set_count; i++) {
        const scene_set &s = mesh->sets[i];

        loose_lit(d, mesh->vertices, mesh->indices + s.first, s.count, &list->materials[s.material], shade->lights, v,
                  got.data() + s.first);
    }
    lit++;
    open_under(v);
    pc_scene.draw(*d, view, materials.data(), textures.data(), shade->shade, shade->lights);
    pc_scene.finish();
    compare(got, "lit model", v);
}

int main(int argc, char **argv)
{
    FILE *file = argc == 2 ? fopen(argv[1], "rb") : nullptr;
    std::vector<uint8_t> all;
    struct scene_sink sink = {};

    if (!file) {
        return 2;
    }
    fseek(file, 0, SEEK_END);
    all.resize(static_cast<size_t>(ftell(file)));
    rewind(file);
    if (fread(all.data(), 1, all.size(), file) != all.size()) {
        return 2;
    }
    fclose(file);
    pc_scene.open(SA_PC_BLEND_PIXEL);
    sink.draw = draw;
    sink.sprite = sprite;
    sink.triangles = triangles;
    for (size_t at = 0; at + 4 <= all.size();) {
        uint16_t head[2];
        uint32_t id;

        memcpy(head, &all[at], 4);
        memcpy(&id, &all[at + 4], 4);
        if (head[0] == SA_CAP_MESH) {
            std::vector<uint8_t> bytes(all.begin() + static_cast<long>(at + sizeof(sa_cap_mesh)),
                                       all.begin() + static_cast<long>(at + head[1]));
            std::string why;

            truth[id] = pc::Model();
            pc::ninja_model(bytes, SA_CAP_INLINE_BASE, 0, truth[id], why);
        }
        scene_take(&sink, &all[at], head[1]);
        at += head[1];
    }
    printf("%llu sprites (%llu dropped), %llu strips, %llu runs of lines, %llu lit models; %llu corners; %llu differ; worst %g\n",
           (unsigned long long)sprites, (unsigned long long)dropped, (unsigned long long)strips, (unsigned long long)lines,
           (unsigned long long)lit, (unsigned long long)corners, (unsigned long long)differ, (double)worst);
    return !corners || differ;
}
