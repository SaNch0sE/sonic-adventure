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

/* the polygon rest, count corners round, as pieces from made on, in slabs of depth unless whole is set and it is thin enough
 * to sort. points from *used on are free, and next has as much room as rest. it returns the pieces' count */
static uint32_t slabs(uint16_t *rest, uint16_t *next, uint32_t count, int whole, struct cut_point *points, uint32_t *used,
                      struct cut_piece *pieces, uint32_t made)
{
    uint16_t slab[16];
    float low, high, from = 1.0F;

    low = high = points[rest[0]].z;
    for (uint32_t i = 1; i < count; i++) {
        low = fminf(low, points[rest[i]].z);
        high = fmaxf(high, points[rest[i]].z);
    }
    whole = whole && !cut_wanted(low, high);
    while (beyond(from) <= low) {
        from = beyond(from);
    }
    while (count >= 3) {
        const float to = whole ? high : beyond(from);
        uint32_t in = 0, past = 0;
        uint16_t *swap = rest;

        if (*used + count > CUT_POINTS || made + count > CUT_PIECES) {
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
                between(a, b, (to - a->z) / (b->z - a->z), &points[*used]);
                points[*used].z = to;
                slab[in++] = next[past++] = (uint16_t)(*used)++;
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
    return made;
}

uint32_t cut_triangle(const struct scene_vertex corner[3], const float at[3][3], const float *plane,
                      struct cut_point points[CUT_POINTS], uint32_t *point_count, struct cut_piece pieces[CUT_PIECES])
{
    /* a triangle cut by five planes has at most eight corners, one side of a sheet's nine, and a slab of that eleven */
    uint16_t ring[3][16];
    uint32_t count = 3, made = 0, near = 0, far = 0;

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
    *point_count = count;
    if (count < 3) {
        return 0;
    }
    for (uint32_t i = 0, all = count; i < all; i++) {
        const uint32_t n = i + 1 < all ? i + 1 : 0;
        const float a = plane ? cut_past(plane, points[i].at) : 0, b = plane ? cut_past(plane, points[n].at) : 0;

        if (a <= 0) {
            ring[0][near++] = (uint16_t)i;
        }
        if (a > 0 || (a == 0 && plane)) {
            ring[1][far++] = (uint16_t)i;
        }
        if ((a < 0 && b > 0) || (a > 0 && b < 0)) {
            between(&points[i], &points[n], a / (a - b), &points[*point_count]);
            ring[0][near++] = ring[1][far++] = (uint16_t)(*point_count)++;
        }
    }
    if (near >= 3) {
        made = slabs(ring[0], ring[2], near, plane != NULL, points, point_count, pieces, made);
    }
    if (far >= 3) {
        made = slabs(ring[1], ring[2], far, plane != NULL, points, point_count, pieces, made);
    }
    return made;
}

uint32_t cut_sheet_add(struct cut_sheet sheets[CUT_SHEETS], uint32_t count, const float middle[3], const float reach[3],
                       const float world[12])
{
    struct cut_sheet s;
    int thin = -1;
    float square = 0;

    for (int i = 0; i < 3; i++) {
        if (reach[i] <= 1e-3F) {
            thin = i;
        } else if (reach[i] < CUT_SHEET_LEAST / 2) {
            return count;
        }
    }
    if (thin < 0) {
        return count;
    }
    /* a model's axis stands square to the other two, whatever each one's scale */
    for (int i = 0; i < 3; i++) {
        s.plane[i] = world[i * 4 + thin];
        square += s.plane[i] * s.plane[i];
    }
    if (square < 1e-12F) {
        return count;
    }
    s.plane[3] = 0;
    for (int i = 0; i < 3; i++) {
        const float *w = &world[i * 4], at = w[0] * middle[0] + w[1] * middle[1] + w[2] * middle[2] + w[3];
        const float wide = fabsf(w[0]) * reach[0] + fabsf(w[1]) * reach[1] + fabsf(w[2]) * reach[2];

        s.plane[i] /= sqrtf(square);
        s.plane[3] -= s.plane[i] * at;
        s.low[i] = at - wide;
        s.high[i] = at + wide;
    }
    for (uint32_t k = 0; k < count; k++) {
        struct cut_sheet *o = &sheets[k];
        const float same = o->plane[0] * s.plane[0] + o->plane[1] * s.plane[1] + o->plane[2] * s.plane[2];

        if (fabsf(same) > 0.99999F && fabsf(o->plane[3] - (same < 0 ? -s.plane[3] : s.plane[3])) < CUT_THROUGH) {
            for (int i = 0; i < 3; i++) {
                o->low[i] = fminf(o->low[i], s.low[i]);
                o->high[i] = fmaxf(o->high[i], s.high[i]);
            }
            return count;
        }
    }
    if (count < CUT_SHEETS) {
        sheets[count++] = s;
    }
    return count;
}

int cut_sheet_through(const struct cut_sheet *sheets, uint32_t count, const float middle[3], const float reach[3],
                      const float world[12], float plane[4])
{
    float at[3], wide[3];

    if (!count) {
        return 0;
    }
    for (int i = 0; i < 3; i++) {
        const float *w = &world[i * 4];

        at[i] = w[0] * middle[0] + w[1] * middle[1] + w[2] * middle[2] + w[3];
        wide[i] = fabsf(w[0]) * reach[0] + fabsf(w[1]) * reach[1] + fabsf(w[2]) * reach[2];
    }
    for (const struct cut_sheet *s = sheets; s < sheets + count; s++) {
        float across = 0;

        if (at[0] - wide[0] > s->high[0] || at[0] + wide[0] < s->low[0] || at[1] - wide[1] > s->high[1] ||
            at[1] + wide[1] < s->low[1] || at[2] - wide[2] > s->high[2] || at[2] + wide[2] < s->low[2]) {
            continue;
        }
        for (int j = 0; j < 3; j++) {
            plane[j] = s->plane[0] * world[j] + s->plane[1] * world[4 + j] + s->plane[2] * world[8 + j];
            across += fabsf(plane[j]) * reach[j];
        }
        plane[3] = s->plane[0] * world[3] + s->plane[1] * world[7] + s->plane[2] * world[11] + s->plane[3];
        if (across - fabsf(cut_past(plane, middle)) > CUT_THROUGH) {
            return 1;
        }
    }
    return 0;
}
