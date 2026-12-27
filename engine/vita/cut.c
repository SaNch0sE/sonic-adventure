#include "cut.h"

#include "texels.h"

#include <math.h>
#include <string.h>
#ifdef __ARM_NEON
#include <arm_neon.h>
#endif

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

/* the plane of at: n . p is 1 on it, less on the eye's side and more past it. 0 where the eye lies in the plane */
static int plane_of(const float at[3][3], float n[3])
{
    float a[3], b[3], away, square = 0;

    for (int i = 0; i < 3; i++) {
        a[i] = at[1][i] - at[0][i];
        b[i] = at[2][i] - at[0][i];
    }
    for (int i = 0; i < 3; i++) {
        const int j = (i + 1) % 3, k = (i + 2) % 3;

        n[i] = a[j] * b[k] - a[k] * b[j];
        square += n[i] * n[i];
    }
    away = n[0] * at[0][0] + n[1] * at[0][1] + n[2] * at[0][2];
    if (away * away <= square * 1e-4F) {
        return 0; /* the eye is a hundredth of a unit from the plane, or the corners lie in a line */
    }
    for (int i = 0; i < 3; i++) {
        n[i] /= away;
    }
    return 1;
}

int cut_under(const float at[3][3], const float (*corner)[3], uint32_t count)
{
    float n[3];

    if (!plane_of(at, n)) {
        return 0;
    }
    for (uint32_t i = 0; i < count; i++) {
        const float past = n[0] * corner[i][0] + n[1] * corner[i][1] + n[2] * corner[i][2];

        if (past > 1.0002F || past < 1.0F - CUT_LIFT) {
            return 0;
        }
    }
    return 1;
}

_Static_assert(sizeof(struct cut_point) == 48, "a cut's point is three vectors");

/* the point f of the way from a to b */
static void between(const struct cut_point *a, const struct cut_point *b, float f, struct cut_point *out)
{
    const uint32_t point = f < 0.5F ? a->point : b->point;

#ifdef __ARM_NEON
    for (int i = 0; i < 3; i++) {
        const float32x4_t from = vld1q_f32((const float *)a + i * 4), to = vld1q_f32((const float *)b + i * 4);

        vst1q_f32((float *)out + i * 4, vmlaq_n_f32(from, vsubq_f32(to, from), f));
    }
#else
    for (int j = 0; j < 3; j++) {
        out->at[j] = a->at[j] + (b->at[j] - a->at[j]) * f;
        out->normal[j] = a->normal[j] + (b->normal[j] - a->normal[j]) * f;
    }
    for (int j = 0; j < 2; j++) {
        out->uv[j] = a->uv[j] + (b->uv[j] - a->uv[j]) * f;
    }
    out->x = a->x + (b->x - a->x) * f;
    out->y = a->y + (b->y - a->y) * f;
    out->z = a->z + (b->z - a->z) * f;
#endif
    out->point = point;
}

/* how far inside one of the screen's edges a point is: where sign * x (or y, across) is at most CUT_EDGE times the
 * depth. the fifth is the GPU's near plane */
static float inside(const struct cut_point *p, int which)
{
    return which == 4 ? p->z - 1.0F : CUT_EDGE * p->z - (which % 2 ? 1.0F : -1.0F) * (which / 2 ? p->y : p->x);
}

/* the part of in, count corners round, inside one of the five planes */
static uint32_t trim(struct cut_point *in, uint32_t count, int which)
{
    struct cut_point out[16];
    float v[16];
    uint32_t made = 0, all = 1;

    for (uint32_t i = 0; i < count; i++) {
        v[i] = inside(&in[i], which);
        all &= v[i] >= 0.0F;
    }
    if (all) {
        return count;
    }
    for (uint32_t i = 0; i < count; i++) {
        const uint32_t n = i + 1 < count ? i + 1 : 0;

        if (v[i] >= 0.0F) {
            out[made++] = in[i];
        }
        if ((v[i] >= 0.0F) != (v[n] >= 0.0F) && v[i] != 0.0F && v[n] != 0.0F) {
            between(&in[i], &in[n], v[i] / (v[i] - v[n]), &out[made]);
            if (which == 4) {
                out[made].z = 1.0F;
            }
            made++;
        }
    }
    memcpy(in, out, made * sizeof *out);
    return made;
}

uint32_t cut_triangle(const struct scene_vertex corner[3], const float at[3][3], struct cut_point points[CUT_POINTS],
                      uint32_t *point_count, struct cut_piece pieces[CUT_PIECES])
{
    /* a triangle cut by five planes has at most eight corners, and a slab of it ten */
    uint16_t ring[2][16], slab[16], *rest = ring[0], *next = ring[1];
    uint32_t count = 3, made = 0, used;
    float low, high, from = 1.0F;

    for (int i = 0; i < 3; i++) {
        memcpy(points[i].at, corner[i].at, sizeof corner->at);
        memcpy(points[i].normal, corner[i].normal, sizeof corner->normal);
        points[i].uv[0] = corner[i].uv[0];
        points[i].uv[1] = corner[i].uv[1];
        points[i].point = corner[i].point;
        points[i].x = at[i][0];
        points[i].y = at[i][1];
        points[i].z = at[i][2];
    }
    /* what lies off the screen is never seen, so it makes no pieces: a leaf beside the eye reaches far to the sides */
    count = trim(points, count, 4);
    for (int k = 0; k < 4 && count >= 3; k++) {
        count = trim(points, count, k);
    }
    *point_count = used = count;
    if (count < 3) {
        return 0;
    }
    low = high = points[0].z;
    for (uint32_t i = 0; i < count; i++) {
        low = fminf(low, points[i].z);
        high = fmaxf(high, points[i].z);
        rest[i] = (uint16_t)i;
    }
    while (beyond(from) <= low) {
        from = beyond(from);
    }
    while (count >= 3) {
        const float to = beyond(from);
        uint32_t in = 0, past = 0;
        uint16_t *swap = rest;

        if (used + count > CUT_POINTS || made + count > CUT_PIECES) {
            break;
        }
        /* each edge goes short of the plane, past it, or through it at a point both sides share */
        for (uint32_t i = 0; i < count; i++) {
            const struct cut_point *a = &points[rest[i]], *b = &points[rest[i + 1 < count ? i + 1 : 0]];

            if (a->z <= to) {
                slab[in++] = rest[i];
            }
            if (a->z >= to) {
                next[past++] = rest[i];
            }
            if ((a->z < to && b->z > to) || (a->z > to && b->z < to)) {
                between(a, b, (to - a->z) / (b->z - a->z), &points[used]);
                points[used].z = to;
                slab[in++] = next[past++] = (uint16_t)used++;
            }
        }
        for (uint32_t i = 2; i < in; i++) {
            pieces[made++] = (struct cut_piece){(points[slab[0]].z + points[slab[i - 1]].z + points[slab[i]].z) / 3.0F,
                                                {slab[0], slab[i - 1], slab[i]}};
        }
        if (high <= to) {
            break;
        }
        rest = next;
        next = swap;
        count = past;
        from = to;
    }
    *point_count = used;
    return made;
}
