/* which of two see-through triangles lies behind where both show, for the pairs whose depths can't say. the PowerVR sorts
 * each pixel, where this renderer sorts triangles by their middles: a wall and the window in front of it, a waterfall and
 * its lake. nothing here knows the GPU: engine/tests/vita_behind.c holds it to each pixel's own order */
#ifndef VITA_BEHIND_H
#define VITA_BEHIND_H
#include <stdint.h>

#include "order.h"

#ifdef __cplusplus
extern "C" {
#endif
/* the kinds of triangles. two of one kind keep the order of their depths, but for BEHIND_ANY's */
enum {
    BEHIND_ANY,
    BEHIND_SOLID, /* its solid pixels are drawn ahead of the list, so only soft ones could come out of order */
    BEHIND_ADDS /* it adds to what it covers: two of them come to the same either way */
};
#define BEHIND_LEAST 48 /* the least area of its box, in pixels, for a triangle to be looked at */
#define BEHIND_WANTED 450 /* about the most looked at in a picture: the largest */
#define BEHIND_MOST 2048
#define BEHIND_TESTS 6000 /* the most pairs held against each other in a picture. the rest go by their depths */
#define BEHIND_SIZES 96 /* four to each doubling of the area */
/* start a picture's list */
void behind_clear(void);
/* count the picture's triangles by their boxes on the screen: left, top, right, bottom, with 2 pixels to each side for the
 * filter. box is the first one's, and each next lies stride bytes on. sizes gets each one's size, for behind_wanted: 0 for
 * the small. it writes four at a time, so it needs room for count rounded up, as the boxes do */
void behind_count(const int16_t *box, uint32_t stride, uint32_t count, uint8_t *sizes);
/* once all are counted: the least size to be added */
uint8_t behind_wanted(void);
/* the triangle at place of the order, the next one from the farthest: its box, its kind and its nearest and farthest depths,
 * both above 0 */
void behind_add(uint32_t place, const int16_t box[4], int kind, float low, float high);
/* order's count places again, each triangle after those that lie behind it. at gives an item's corners as the GPU sees
 * them: x, y and the depth, or returns 0 where they are gone. it returns order itself with fewer than two added, else to */
const struct order_place *behind_apply(const struct order_place *order, struct order_place *to, uint32_t count,
                                       int (*at)(uint32_t item, float corner[3][3]));
extern struct behind_told {
    uint32_t looked, tests, clips, moved, circles; /* in the last picture */
} behind_told;
#ifdef __cplusplus
}
#endif
#endif
