/* the Vita's reading of a capture (engine/vita/scene.c) against the PC's own (engine/sa1/basic.cpp): every mesh corner
 * for corner, and every draw of every picture found. vita_scene CAPTURE */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include <map>
#include <string>
#include <vector>

#include "basic.h"
#include "rules.h"
#include "scene.h"

static std::map<uint32_t, pc::Model> truth;
static uint64_t compared, differ, draws, ended, lost, triangles;
static uint32_t in_picture;

static void draw(const sa_draw *d, struct scene_mesh *mesh, const struct scene_list *, const struct scene_shade *,
                 const sa_view *)
{
    const pc::Model &m = truth.at(static_cast<uint32_t>(d->mesh));
    uint32_t i = 0;

    in_picture++;
    draws++;
    for (const pc::Meshset &set : m.meshsets) {
        triangles += set.corners.size() / 3;
    }
    if (mesh->held) {
        return; /* compared already */
    }
    mesh->held = mesh;
    compared++;
    bool same = mesh->set_count == m.meshsets.size() && mesh->materials == m.materials;
    for (uint32_t s = 0; same && s < mesh->set_count; s++) {
        const pc::Meshset &want = m.meshsets[s];
        const scene_set &got = mesh->sets[s];

        same = got.count == want.corners.size() && got.first == i && got.material == want.material;
        for (uint32_t c = 0; same && c < got.count; c++, i++) {
            const scene_vertex &v = mesh->vertices[mesh->indices[i]];
            uint32_t p = want.corners[c];

            same = v.point == p && memcmp(v.at, &m.points[p * 3], 12) == 0 &&
                   (m.normals.empty() || memcmp(v.normal, &m.normals[p * 3], 12) == 0);
            if (same && !want.uv.empty()) {
                same = static_cast<float>(v.uv[0]) * INV_255 == want.uv[c * 2] &&
                       static_cast<float>(v.uv[1]) * INV_255 == want.uv[c * 2 + 1];
            }
            /* a set's vertices lie together, and in its box, by which the drawing skips it */
            same = same && mesh->indices[i] >= got.vertex && mesh->indices[i] < got.vertex + got.vertices;
            for (int j = 0; same && j < 3; j++) {
                /* to the rounding of the middle, half of two sums */
                same = fabsf(v.at[j] - got.middle[j]) <= got.reach[j] + 2e-7F * (fabsf(got.middle[j]) + got.reach[j]);
            }
        }
    }
    differ += !same;
}
static void sprite(const sa_sprite *, const sa_view *) { in_picture++; }
static void strip(const sa_triangles *, const sa_point *, uint32_t, const sa_view *) { in_picture++; }
static void end(const sa_cap_end *e)
{
    lost += e->draws - in_picture;
    in_picture = 0;
    ended++;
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
    sink.draw = draw;
    sink.sprite = sprite;
    sink.triangles = strip;
    sink.end = end;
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
            if (!pc::ninja_model(bytes, SA_CAP_INLINE_BASE, 0, truth[id], why)) {
                printf("mesh %u: %s\n", id, why.c_str());
            }
        }
        scene_take(&sink, &all[at], head[1]);
        at += head[1];
    }
    printf("%llu pictures, %llu draws, %llu triangles; %llu meshes compared, %llu differ; %u refused, %llu lost\n",
           (unsigned long long)ended, (unsigned long long)draws, (unsigned long long)triangles,
           (unsigned long long)compared, (unsigned long long)differ, scene_counts.refused, (unsigned long long)lost);
    printf("at most %u meshes at once; triangles by the reader %llu\n", scene_counts.meshes_most,
           (unsigned long long)scene_counts.triangles);
    return !draws || differ || lost || scene_counts.refused || scene_counts.triangles != triangles;
}
