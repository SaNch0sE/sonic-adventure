#include "cut.h"

#include "texels.h"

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

int cut_hides(const sa_cap_material *m, uint32_t alpha, uint32_t format)
{
    return m->flags & SA_MAT_BLEND && m->src == SA_BLEND_SRC_ALPHA && m->dst == SA_BLEND_INV_SRC_ALPHA && alpha >= 254 &&
           (!(m->flags & SA_MAT_TEXTURE) || format == TEXELS_565);
}

struct corner {
    struct scene_vertex v;
    float uv[2], x, y, z; /* uv is rounded once, in the pieces. x, y and z are where the GPU sees it */
};

/* the point f of the way from a to b */
static struct corner between(const struct corner *a, const struct corner *b, float f)
{
    struct corner out = f < 0.5F ? *a : *b;

    for (int j = 0; j < 3; j++) {
        out.v.at[j] = a->v.at[j] + (b->v.at[j] - a->v.at[j]) * f;
        out.v.normal[j] = a->v.normal[j] + (b->v.normal[j] - a->v.normal[j]) * f;
    }
    for (int j = 0; j < 2; j++) {
        out.uv[j] = a->uv[j] + (b->uv[j] - a->uv[j]) * f;
    }
    out.x = a->x + (b->x - a->x) * f;
    out.y = a->y + (b->y - a->y) * f;
    out.z = a->z + (b->z - a->z) * f;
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
            out[made] = between(a, b, (z - a->z) / (b->z - a->z));
            out[made++].z = z;
        }
    }
    return made;
}

/* the part of in, count corners round, inside one of the screen's edges: where sign * x (or y, across) is at most
 * CUT_EDGE times the depth */
static uint32_t edge(const struct corner *in, uint32_t count, int across, float sign, struct corner *out)
{
    uint32_t made = 0;

    for (uint32_t i = 0; i < count; i++) {
        const struct corner *a = &in[i], *b = &in[(i + 1) % count];
        float va = CUT_EDGE * a->z - sign * (across ? a->y : a->x), vb = CUT_EDGE * b->z - sign * (across ? b->y : b->x);

        if (va >= 0.0F) {
            out[made++] = *a;
        }
        if ((va >= 0.0F) != (vb >= 0.0F) && va != 0.0F && vb != 0.0F) {
            out[made++] = between(a, b, va / (va - vb));
        }
    }
    return made;
}

uint32_t cut_triangle(const struct scene_vertex corner[3], const float at[3][3], struct scene_vertex *out, float *zs,
                      uint32_t most)
{
    /* a triangle cut by five planes has at most eight corners, and a slab of it ten */
    struct corner rest[16], slab[16], next[16];
    uint32_t count = 3, made = 0;
    float low = fminf(at[0][2], fminf(at[1][2], at[2][2])), high, from = 1.0F;

    for (int i = 0; i < 3; i++) {
        rest[i].v = corner[i];
        rest[i].uv[0] = corner[i].uv[0];
        rest[i].uv[1] = corner[i].uv[1];
        rest[i].x = at[i][0];
        rest[i].y = at[i][1];
        rest[i].z = at[i][2];
    }
    if (low < 1.0F) {
        count = side(rest, 3, 1.0F, 1, next);
        for (uint32_t i = 0; i < count; i++) {
            rest[i] = next[i];
        }
    }
    /* what lies off the screen is never seen, so it makes no pieces: a leaf beside the eye reaches far to the sides */
    for (int k = 0; k < 4 && count >= 3; k++) {
        count = edge(rest, count, k / 2, k % 2 ? 1.0F : -1.0F, next);
        for (uint32_t i = 0; i < count; i++) {
            rest[i] = next[i];
        }
    }
    if (count < 3) {
        return 0;
    }
    low = high = rest[0].z;
    for (uint32_t i = 1; i < count; i++) {
        low = fminf(low, rest[i].z);
        high = fmaxf(high, rest[i].z);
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
