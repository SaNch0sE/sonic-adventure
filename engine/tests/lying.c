/* engine/sa1/lying.c on pieces of the test's own: a sign on its wall is found, and one behind the wall, one that faces
 * away, one beside it, one in its plane and one far before it are not */
#include "lying.h"

#include <stdio.h>
#include <string.h>

static uint32_t failed;
static float leans; /* how far off the wall a square rises, for each step up it */
static char models[16];

#define CHECK(true_one, ...)                                                                                                   \
    do {                                                                                                                       \
        if (!(true_one)) {                                                                                                     \
            printf("lying: " __VA_ARGS__);                                                                                     \
            printf("\n");                                                                                                      \
            failed++;                                                                                                          \
        }                                                                                                                      \
    } while (0)

/* a square of side size with its low corner at x and y, before a wall that leans: its place is z off the wall's plane, and
 * it looks out of the wall or into it. it is cut in cuts by cuts squares, whose triangles wind both ways */
static void square(float x, float y, float size, float z, float looks, int cuts)
{
    const float step = size / (float)cuts, out[3] = {0.6F, 0, 0.8F}, along[3] = {0.8F, 0, -0.6F};
    const float normal[3] = {out[0] * looks, 0, out[2] * looks};

    for (int i = 0; i < cuts * cuts; i++) {
        float at[4][3];

        for (int k = 0; k < 4; k++) {
            float u = x + step * (float)(i % cuts + (k & 1)), v = y + step * (float)(i / cuts + (k >> 1));

            for (int j = 0; j < 3; j++) {
                at[k][j] = 100 + along[j] * u + out[j] * (z + leans * (v - y)) + (j == 1 ? v : 0);
            }
        }
        const float one[3][3] = {{at[0][0], at[0][1], at[0][2]}, {at[1][0], at[1][1], at[1][2]}, {at[2][0], at[2][1], at[2][2]}};
        const float two[3][3] = {{at[1][0], at[1][1], at[1][2]}, {at[2][0], at[2][1], at[2][2]}, {at[3][0], at[3][1], at[3][2]}};

        lying_triangle(one, normal);
        lying_triangle(two, normal);
    }
}

static float lean;
static uint64_t beside_wall(float x, float z, float looks, int cuts, int wall_cuts, int blends)
{
    uint64_t lies;

    lying_piece(&models[0], 0, 0);
    square(0, 0, 200, 0, 1, wall_cuts);
    lying_piece(&models[1], 3, blends);
    leans = lean;
    square(x, 20, 30, z, looks, cuts);
    leans = 0;
    lying_find();
    CHECK(lying_of(&models[0]) == 0, "the wall lies on its sign, at %g", z);
    CHECK(lying_of(&models[2]) == 0, "a model never given lies on something");
    lies = lying_of(&models[1]);
    lying_clear();
    CHECK(lying_of(&models[1]) == 0, "a land that is gone still has a sign");
    return lies;
}

int main(void)
{
    CHECK(beside_wall(50, 0.01F, 1, 1, 1, 0) == 8, "a sign on its wall isn't found");
    CHECK(beside_wall(50, 0.01F, 1, 4, 1, 0) == 8, "a sign of many triangles isn't found");
    CHECK(beside_wall(50, 0.01F, 1, 1, 40, 0) == 8, "a sign on a wall of many triangles isn't found");
    CHECK(beside_wall(50, -0.01F, 1, 1, 1, 0) == 0, "a square behind the wall is found");
    CHECK(beside_wall(50, 0.01F, -1, 1, 1, 0) == 0, "a square that faces the wall is found");
    CHECK(beside_wall(50, -0.01F, -1, 1, 1, 0) == 0, "the wall's own other side is found");
    CHECK(beside_wall(250, 0.01F, 1, 1, 1, 0) == 0, "a square beside the wall is found");
    CHECK(beside_wall(200, 0.01F, 1, 1, 1, 0) == 0, "a square that touches the wall's side is found");
    CHECK(beside_wall(50, 0, 1, 1, 1, 0) == 0, "a square in the wall's plane is found");
    CHECK(beside_wall(50, 0.2F, 1, 1, 1, 0) == 0, "a square well before the wall is found");

    /* see-through foam lies on the sand from in its very plane */
    CHECK(beside_wall(50, 0, 1, 1, 1, 1) == 8, "foam in the sand's plane isn't found");
    CHECK(beside_wall(50, 0, 1, 1, 40, 1) == 8, "foam in the plane of much sand isn't found");
    CHECK(beside_wall(50, 0.01F, 1, 1, 1, 1) == 8, "foam before the sand isn't found");
    CHECK(beside_wall(50, -0.01F, 1, 1, 1, 1) == 0, "foam behind the sand is found");
    CHECK(beside_wall(50, 0, -1, 1, 1, 1) == 0, "foam that faces the sand is found");
    CHECK(beside_wall(0, 0, 1, 40, 1, 1) == 8, "foam of many triangles isn't found");

    /* foam that leans on the sand touches it along one side only. what leans may be a solid thing's side too */
    lean = 0.02F;
    CHECK(beside_wall(50, 0, 1, 1, 1, 1) == 8, "foam that leans on the sand isn't found");
    CHECK(beside_wall(50, 0, 1, 1, 1, 0) == 0, "a solid square that leans on the wall is found");
    CHECK(beside_wall(50, 0.2F, 1, 1, 1, 1) == 0, "foam that leans but never touches is found");
    CHECK(beside_wall(50, -0.3F, 1, 1, 1, 1) == 0, "foam that sinks into the sand is found");
    lean = -0.02F;
    CHECK(beside_wall(50, 0, 1, 1, 1, 1) == 0, "foam that leans away behind the sand is found");
    lean = 0;

    /* a material that also draws much else stays where it is */
    lying_piece(&models[0], 0, 0);
    square(0, 0, 200, 0, 1, 1);
    lying_piece(&models[1], 3, 0);
    square(50, 20, 30, 0.01F, 1, 1);
    lying_piece(&models[1], 3, 0);
    square(500, 20, 40, 0.01F, 1, 1);
    lying_piece(&models[1], 5, 0);
    square(100, 20, 30, 0.01F, 1, 1);
    lying_piece(&models[3], 0, 0);
    CHECK(lying_find() == 1, "not one material was found");
    CHECK(lying_of(&models[1]) == 1U << 5, "a material that seldom lies is found, or one that does is not");

    /* a pond's ripples: a strip in the plane of the rock, and a larger one that slopes behind it. only the first lies */
    lying_piece(&models[0], 0, 0);
    square(0, 0, 200, 0, 1, 1);
    lying_piece(&models[1], 3, 1);
    lying_strip(7);
    square(20, 20, 40, 0, 1, 1);
    lying_strip(8);
    square(100, 20, 60, -0.3F, 1, 1);
    CHECK(lying_find() == 1, "a material of which a strip lies isn't found");
    CHECK(lying_of(&models[1]) == 0, "all of a material is found for a strip of it");
    CHECK(lying_partly(&models[1]) == 1U << 3, "the material of a strip that lies isn't found");
    CHECK(lying_strip_of(&models[1], 7), "a strip that lies isn't found");
    CHECK(!lying_strip_of(&models[1], 8), "a strip behind the rock is found");
    CHECK(!lying_strip_of(&models[0], 7) && lying_partly(&models[0]) == 0, "the rock lies on its ripples");
    lying_clear();
    CHECK(lying_partly(&models[1]) == 0 && !lying_strip_of(&models[1], 7), "a land that is gone still has a strip");
    lying_strip(0);

    /* one strip placed twice, on the rock and off it, goes by the larger */
    lying_piece(&models[0], 0, 0);
    square(0, 0, 200, 0, 1, 1);
    lying_piece(&models[1], 3, 1);
    square(20, 20, 40, 0, 1, 1);
    lying_piece(&models[1], 3, 1);
    square(500, 20, 60, 0, 1, 1);
    lying_find();
    CHECK(lying_partly(&models[1]) == 0, "a strip that seldom lies is found");

    /* a land of more than the search has time for ends all the same */
    for (int i = 0; i < 8000; i++) {
        lying_piece(&models[i % 16], 0, 0);
        square(0, 0, 200, 0.01F * (float)(i % 2), 1, 2);
    }
    lying_find();
    lying_clear();
    CHECK(lying_find() == 0 && lying_of(&models[1]) == 0, "a land of nothing has a sign");
    return failed != 0;
}
