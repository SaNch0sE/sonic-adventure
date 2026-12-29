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
 * edges to pieces, and their corners to points, each once. it returns the pieces' count, and gives the points'. no piece
 * goes through plane, a sheet's over corner's own places (cut_sheet_through), where there is one */
uint32_t cut_triangle(const struct scene_vertex corner[3], const float at[3][3], const float *plane,
                      struct cut_point points[CUT_POINTS], uint32_t *point_count, struct cut_piece pieces[CUT_PIECES]);
/* a vertex holds its uv in 255ths of a texture. a cut's corner lies between two, and rounded to those it moves the texture: a
 * leafy wall of the Mystic Ruins jungle has one texture over 177 units, and jumped by up to 0.4 pixels as the camera crept.
 * so its uv is in 255ths doubled this often, as fine as 16 bits hold for all three corners, and the vertex says how often
 * above its point's place */
#define CUT_FINEST 7
#define CUT_FINER_AT 12 /* the bit of scene_vertex's point it starts at. a model has at most 2048 points */
/* in the point of a cut's corner: its normal is its light and its offset color, packed, and the point the offset's alpha. a cut
 * goes over the solid pixels of its whole triangle, which are drawn ahead at the same depth, and either may win a pixel. so it
 * has to have the color the whole triangle has there. lit by its own normal it was 3% off, and patches of a leafy wall went from
 * the one to the other as the camera crept */
#define CUT_LIT 0x8000U
static inline uint32_t cut_finer(const struct scene_vertex corner[3])
{
    int most = 0;
    uint32_t finer = 0;

    for (int i = 0; i < 3; i++) {
        const int u = corner[i].uv[0], v = corner[i].uv[1];

        most = u > most ? u : -u > most ? -u : most;
        most = v > most ? v : -v > most ? -v : most;
    }
    while (finer < CUT_FINEST && most << (finer + 1) <= INT16_MAX) {
        finer++;
    }
    return finer;
}
/* a large flat see-through set: the sea, a pool. what is see-through itself and goes through it, foam on a beach, lies
 * before it on one side and behind it on the other, so no order of whole triangles is right: it is cut at the plane.
 * plane is a * x + b * y + c * z + d in the world, a unit of it a unit away, and low and high its box */
struct cut_sheet {
    float plane[4], low[3], high[3];
};
#define CUT_SHEETS 8
#define CUT_SHEET_LEAST 100.0F /* a sheet's shorter side */
#define CUT_THROUGH 0.05F /* how far a triangle reaches past both sides of a plane it goes through */
/* add a set, by its box and where its model stands in the world, to the count sheets where it is one. sets in one plane
 * make one sheet. it returns the count */
uint32_t cut_sheet_add(struct cut_sheet sheets[CUT_SHEETS], uint32_t count, const float middle[3], const float reach[3],
                       const float world[12]);
/* whether a set's box goes through one of count sheets. plane gets the sheet's, over the model's own points */
int cut_sheet_through(const struct cut_sheet *sheets, uint32_t count, const float middle[3], const float reach[3],
                      const float world[12], float plane[4]);
/* how far past plane a point lies, and whether a triangle goes through it */
static inline float cut_past(const float plane[4], const float at[3])
{
    return plane[0] * at[0] + plane[1] * at[1] + plane[2] * at[2] + plane[3];
}
static inline int cut_through(const float plane[4], const float a[3], const float b[3], const float c[3])
{
    const float x = cut_past(plane, a), y = cut_past(plane, b), z = cut_past(plane, c);

    return (x > CUT_THROUGH || y > CUT_THROUGH || z > CUT_THROUGH) &&
           (x < -CUT_THROUGH || y < -CUT_THROUGH || z < -CUT_THROUGH);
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
