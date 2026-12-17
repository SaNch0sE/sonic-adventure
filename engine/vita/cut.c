#include "cut.h"

#include <math.h>

/* from 1, where the GPU clips, each slab is an eighth of its depth thick, and 8 at least */
static float beyond(float z)
{
    return z + (z > 64.0F ? z * 0.125F : 8.0F);
}

int cut_wanted(float low, float high)
{
    low = low > 1.0F ? low : 1.0F;
    return high - low > 1.5F * (beyond(low) - low);
}

struct corner {
    struct scene_vertex v;
    float uv[2], z; /* uv is rounded once, in the pieces */
};

static struct corner between(const struct corner *a, const struct corner *b, float z)
{
    float f = (z - a->z) / (b->z - a->z);
    struct corner out = f < 0.5F ? *a : *b;

    for (int j = 0; j < 3; j++) {
        out.v.at[j] = a->v.at[j] + (b->v.at[j] - a->v.at[j]) * f;
        out.v.normal[j] = a->v.normal[j] + (b->v.normal[j] - a->v.normal[j]) * f;
    }
    for (int j = 0; j < 2; j++) {
        out.uv[j] = a->uv[j] + (b->uv[j] - a->uv[j]) * f;
    }
    out.z = z;
    return out;
}

static struct scene_vertex whole(const struct corner *c)
{
    struct scene_vertex out = c->v;

    out.uv[0] = (int16_t)lrintf(c->uv[0]);
    out.uv[1] = (int16_t)lrintf(c->uv[1]);
    return out;
}

/* the part of in, count corners round, on one side of plane z: past it, or short of it */
static uint32_t side(const struct corner *in, uint32_t count, float z, int past, struct corner *out)
{
    uint32_t made = 0;

    for (uint32_t i = 0; i < count; i++) {
        const struct corner *a = &in[i], *b = &in[(i + 1) % count];
        int a_in = past ? a->z >= z : a->z <= z, b_in = past ? b->z >= z : b->z <= z;

        if (a_in) {
            out[made++] = *a;
        }
        if (a_in != b_in && a->z != z && b->z != z) {
            out[made++] = between(a, b, z);
        }
    }
    return made;
}

uint32_t cut_triangle(const struct scene_vertex corner[3], const float z[3], struct scene_vertex *out, float *zs, uint32_t most)
{
    struct corner rest[8], slab[8], next[8];
    uint32_t count = 3, made = 0;
    float low = fminf(z[0], fminf(z[1], z[2])), high = fmaxf(z[0], fmaxf(z[1], z[2])), from = 1.0F;

    for (int i = 0; i < 3; i++) {
        rest[i].v = corner[i];
        rest[i].uv[0] = corner[i].uv[0];
        rest[i].uv[1] = corner[i].uv[1];
        rest[i].z = z[i];
    }
    if (low < 1.0F) {
        count = side(rest, 3, 1.0F, 1, next);
        for (uint32_t i = 0; i < count; i++) {
            rest[i] = next[i];
        }
    }
    while (beyond(from) <= low) {
        from = beyond(from);
    }
    while (count >= 3) {
        float to = beyond(from);
        uint32_t in = side(rest, count, to, 0, slab);

        for (uint32_t i = 2; i < in; i++) {
            if (made == most) {
                return made;
            }
            out[made * 3] = whole(&slab[0]);
            out[made * 3 + 1] = whole(&slab[i - 1]);
            out[made * 3 + 2] = whole(&slab[i]);
            zs[made++] = (slab[0].z + slab[i - 1].z + slab[i].z) / 3.0F;
        }
        if (high <= to) {
            break;
        }
        count = side(rest, count, to, 1, next);
        for (uint32_t i = 0; i < count; i++) {
            rest[i] = next[i];
        }
        from = to;
    }
    return made;
}
