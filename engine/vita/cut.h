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
/* how far past the screen's edges a cut keeps: a point shows where |x| and |y| are at most its depth, and the pieces
 * reach a little beyond, for the filter's and the sort's margins */
#define CUT_EDGE 1.02F
/* a corner of the pieces: a vertex, and where the GPU sees it: x, y and the depth z */
struct cut_point {
    float at[3], x;
    float normal[3], y;
    float uv[2], z; /* uv is not rounded yet */
    uint32_t point;
};
#define CUT_PIECES 1024 /* the most pieces of a triangle, and the most points they take */
#define CUT_POINTS 1024
struct cut_piece {
    float z; /* the mean of its corners' */
    uint16_t at[3]; /* among the points */
};
/* cut corner, which the GPU sees at at: x, y and the depth. it gives the pieces ahead of the eye and inside the screen's
 * edges to pieces, and their corners to points, each once. it returns the pieces' count, and gives the points' */
uint32_t cut_triangle(const struct scene_vertex corner[3], const float at[3][3], struct cut_point points[CUT_POINTS],
                      uint32_t *point_count, struct cut_piece pieces[CUT_PIECES]);
/* a flat set too deep to sort whole is a sheet: the sea, a pool. its pieces are up to an eighth of their depth thick, more
 * than what parts it from the ground under it, so their depths can't say which is the farther. its plane can. n is the
 * plane of at, three corners as the GPU sees them: n . p is 1 on it, less on the eye's side and more past it. 0 where
 * the eye lies in the plane */
int cut_sheet(const float at[3][3], float n[3]);
/* the depth to sort a triangle by, beside a sheet's pieces: past them where all of it lies past the plane, before them
 * where none does, and z, its own, where it crosses. past is n . p at each of its corners, and meets the depth at which
 * the ray through each meets the plane: its own depth over past, and CUT_NEVER where past is not above 0. least starts at
 * 0 for a triangle and goes from sheet to sheet: what one put it past, another under it does not bring back.
 *
 * both come as floats' bits: above 0 those compare as the floats do, and a core moves integers to its branches sooner */
#define CUT_NEVER 1e30F
static inline float cut_beside(float z, float *least, const int32_t past[3], const int32_t meets[3])
{
    /* 1, less and more a ten-thousandth: what lies in the plane goes by the rest of its triangle */
    const int32_t before = 0x3f7ff972, after = 0x3f800347;
    int32_t far = meets[0], near = meets[0];
    union {
        int32_t bits;
        float z;
    } at;

    if (past[0] >= before && past[1] >= before && past[2] >= before) {
        far = meets[1] > far ? meets[1] : far;
        at.bits = meets[2] > far ? meets[2] : far;
        /* a piece's own depth lies in its slab, so it is less than a slab's thickness from any place of it */
        at.z += at.z > 64.0F ? at.z * 0.125F : 8.0F;
        *least = at.z > *least ? at.z : *least;
        return at.z > z ? at.z : z;
    }
    if (past[0] <= after && past[1] <= after && past[2] <= after) {
        near = meets[1] < near ? meets[1] : near;
        at.bits = meets[2] < near ? meets[2] : near;
        at.z = at.z > 72.0F ? at.z * (1.0F / 1.125F) : at.z - 8.0F;
        at.z = at.z > *least ? at.z : *least;
        return at.z < z ? at.z : z;
    }
    return z;
}
/* the same for a piece of one sheet beside another, as a pool's floor lies under its water: past the other's pieces where
 * it lies past its plane, and else z. it is never brought nearer, so of two sheets only the farther one moves */
static inline float cut_sheet_beside(float z, float *least, const int32_t past[3], const int32_t meets[3])
{
    const float to = cut_beside(z, least, past, meets);

    return to > z ? to : z;
}
/* whether a shadow, count corners of it as the GPU sees them, lies on the triangle at: all of it on the eye's side of the
 * triangle's plane, and no higher than CUT_LIFT of the eye's own height over it. a floor so under a shadow is to be drawn
 * first, wherever the middle of its triangle lies */
#define CUT_LIFT 0.15F
int cut_under(const float at[3][3], const float (*corner)[3], uint32_t count);
/* whether a see-through set hides what lies behind it: blended by its alpha, which is 254 of 255 or more, under no
 * texture or one of format (texels.h) with no alpha of its own. the title's water is so, 4,000 triangles at 254. drawn
 * as the opaque are, it differs by a step of a color at most, and the sort never sees it. alpha is what the set's points
 * take, and format is any where it has no texture */
int cut_hides(const sa_cap_material *m, uint32_t alpha, uint32_t format);
#ifdef __cplusplus
}
#endif
#endif
