/* engine/vita/behind.c, held to each pixel's own order, as the PowerVR sorts: scenes of see-through triangles are put in
 * order by their middles and then by behind_apply, and at every place of the screen each pair that shows there is to be
 * drawn farther first */
#include "behind.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MOST 3000
#define SCREEN 0x80000000U

static struct triangle {
    float at[3][3]; /* as the GPU sees it: x and y from -z to z on the screen, and z */
    int kind, gone;
} all[MOST];
static uint32_t count, failed;

static int corners(uint32_t item, float corner[3][3])
{
    memcpy(corner, all[item & ~SCREEN].at, sizeof all[0].at);
    return !all[item & ~SCREEN].gone;
}

static void put(int kind, const float at[3][3])
{
    memcpy(all[count].at, at, sizeof all[count].at);
    all[count].gone = 0;
    all[count++].kind = kind;
}

/* four corners round a flat shape, as two triangles */
static void put_two(int kind, const float at[4][3])
{
    const float one[3][3] = {{at[0][0], at[0][1], at[0][2]}, {at[1][0], at[1][1], at[1][2]}, {at[2][0], at[2][1], at[2][2]}};
    const float two[3][3] = {{at[0][0], at[0][1], at[0][2]}, {at[2][0], at[2][1], at[2][2]}, {at[3][0], at[3][1], at[3][2]}};

    put(kind, one);
    put(kind, two);
}

static float middle(uint32_t i)
{
    return (all[i].at[0][2] + all[i].at[1][2] + all[i].at[2][2]) / 3.0F;
}

/* the depth of a triangle at a place of the screen, or 0 where it doesn't show */
static float depth_at(const struct triangle *t, float x, float y)
{
    float px[3], py[3], over[3], side[3], area;

    for (int i = 0; i < 3; i++) {
        over[i] = 1.0F / t->at[i][2];
        px[i] = t->at[i][0] * over[i];
        py[i] = t->at[i][1] * over[i];
    }
    for (int i = 0; i < 3; i++) {
        const int a = (i + 1) % 3, b = (i + 2) % 3;

        side[i] = (px[b] - px[a]) * (y - py[a]) - (py[b] - py[a]) * (x - px[a]);
    }
    area = side[0] + side[1] + side[2];
    if (fabsf(area) < 1e-7F || side[0] / area <= 0 || side[1] / area <= 0 || side[2] / area <= 0) {
        return 0;
    }
    return area / (side[0] * over[0] + side[1] * over[1] + side[2] * over[2]);
}

/* the pairs in the wrong order over a grid of the screen's places. two of a kind that need none are left out */
static uint32_t wrong(const struct order_place *order, uint32_t *shown)
{
    uint32_t bad = 0;

    *shown = 0;
    for (int gy = -13; gy <= 13; gy++) {
        for (int gx = -18; gx <= 18; gx++) {
            float seen[MOST];
            int kinds[MOST];
            uint32_t n = 0;

            for (uint32_t i = 0; i < count; i++) {
                const struct triangle *t = &all[order[i].item & ~SCREEN];
                const float z = depth_at(t, ((float)gx + 0.31F) / 18.5F, ((float)gy + 0.17F) / 13.5F);

                for (uint32_t j = 0; z > 0 && j < n; j++) {
                    if (!t->kind || t->kind != kinds[j]) {
                        ++*shown;
                        bad += z > seen[j] * 1.001F;
                    }
                }
                if (z > 0) {
                    kinds[n] = t->kind;
                    seen[n++] = z;
                }
            }
        }
    }
    return bad;
}

static int nearer(const void *a, const void *b)
{
    const struct order_place *p = a, *q = b;

    return p->z > q->z ? -1 : p->z < q->z ? 1 : p->item < q->item ? -1 : 1;
}

/* the order after behind_apply, and by the middles alone */
static struct order_place order[MOST], middles[MOST];
static uint8_t looked[MOST];

static const struct order_place *sorted(void)
{
    static int16_t box[MOST][4];
    static uint8_t size[MOST];
    static struct order_place other[MOST];
    uint8_t least;

    behind_clear();
    for (uint32_t i = 0; i < count; i++) {
        float low[2] = {1e9F, 1e9F}, high[2] = {-1e9F, -1e9F};

        for (int k = 0; k < 3; k++) {
            const float *p = all[i].at[k], at[2] = {p[0] / p[2] * 363.0F, p[1] / p[2] * 272.0F};

            for (int j = 0; j < 2; j++) {
                low[j] = fminf(low[j], at[j]);
                high[j] = fmaxf(high[j], at[j]);
            }
        }
        for (int j = 0; j < 2; j++) {
            box[i][j] = (int16_t)(fmaxf(low[j], -1000.0F) - 2.0F);
            box[i][j + 2] = (int16_t)(fminf(high[j], 1000.0F) + 2.0F);
        }
        order[i] = (struct order_place){.z = middle(i), .item = i};
    }
    behind_count(box[0], sizeof box[0], count, size);
    qsort(order, count, sizeof *order, nearer);
    memcpy(middles, order, sizeof middles);
    least = behind_wanted();
    for (uint32_t i = 0; i < count; i++) {
        const uint32_t k = order[i].item;
        const float (*at)[3] = (const float(*)[3])all[k].at;

        looked[k] = size[k] && size[k] >= least;
        if (looked[k]) {
            behind_add(i, box[k], all[k].kind, fminf(at[0][2], fminf(at[1][2], at[2][2])), fmaxf(at[0][2], fmaxf(at[1][2], at[2][2])));
        }
    }
    behind_apply(order, other, corners);
    return order;
}

/* every place once, whatever the scene, and those not looked at in the order they had */
static void whole(const char *name, const struct order_place *got)
{
    static uint8_t had[MOST];

    memset(had, 0, sizeof had);
    for (uint32_t i = 0; i < count; i++) {
        const uint32_t k = got[i].item;

        if (k >= count || had[k]++) {
            fprintf(stderr, "vita_behind: %s: item %u of place %u is not there or there twice\n", name, k, i);
            failed = 1;
            return;
        }
    }
    for (uint32_t i = 0, j = 0; i < count; i++, j++) {
        while (i < count && looked[got[i].item]) {
            i++;
        }
        while (j < count && looked[middles[j].item]) {
            j++;
        }
        if (i < count && got[i].item != middles[j].item) {
            fprintf(stderr, "vita_behind: %s: item %u wasn't looked at, and moved\n", name, got[i].item);
            failed = 1;
            return;
        }
    }
}

/* own: at least so many are wrong by the middles, or the scene shows nothing. left: at most so many after */
static uint32_t check(const char *name, uint32_t own, uint32_t left)
{
    uint32_t shown, by_middles, after;
    const struct order_place *got = sorted();

    whole(name, got);
    by_middles = wrong(middles, &shown);
    after = wrong(got, &shown);
    printf("vita_behind: %s: %u of %u pairs wrong by the middles, %u after; %u tests, %u moved, %u circles\n", name, by_middles,
           shown, after, behind_told.tests, behind_told.moved, behind_told.circles);
    if (by_middles < own || after > left) {
        fprintf(stderr, "vita_behind: %s: at least %u and at most %u were to be wrong\n", name, own, left);
        failed = 1;
    }
    count = 0;
    return by_middles;
}

static float any(float low, float high)
{
    return low + (high - low) * (float)rand() / (float)RAND_MAX;
}

/* a window a little in front of a long wall whose middle is nearer, on the left */
static void window(int wall, int glass)
{
    const float a[4][3] = {{-120, -100, 125}, {-120, 100, 125}, {-120, 100, 900}, {-120, -100, 900}};
    const float b[4][3] = {{-119, -60, 300}, {-119, 60, 300}, {-119, 60, 600}, {-119, -60, 600}};
    const float c[4][3] = {{-119, -60, 140}, {-119, 60, 140}, {-119, 60, 200}, {-119, -60, 200}};

    put_two(wall, a);
    put_two(glass, b);
    put_two(glass, c);
}

/* a triangle's size is the area of its box within the screen, four to each doubling, whatever lies between the boxes */
static void sizes(void)
{
    static struct {
        int32_t before;
        int16_t box[4];
        int32_t after[3];
    } boxes[MOST];
    static uint8_t size[MOST];

    for (int i = 0; i < MOST; i++) {
        const int far = i % 3 ? 400 : 1000, small = i % 5 ? far : 12;
        const int x = rand() % (2 * far) - far, y = rand() % (2 * far) - far;

        boxes[i].box[0] = (int16_t)(x - 2);
        boxes[i].box[1] = (int16_t)(y - 2);
        boxes[i].box[2] = (int16_t)((x + rand() % small > 1000 ? 1000 : x + rand() % small) + 2);
        boxes[i].box[3] = (int16_t)((y + rand() % small > 1000 ? 1000 : y + rand() % small) + 2);
    }
    behind_clear();
    behind_count(boxes[0].box, sizeof boxes[0], MOST - 3, size);
    for (int i = 0; i < MOST - 3; i++) {
        const int left = boxes[i].box[0] + 2, top = boxes[i].box[1] + 2, right = boxes[i].box[2] - 2, bottom = boxes[i].box[3] - 2;
        const int wide = (right < 363 ? right : 363) - (left > -363 ? left : -363);
        const int high = (bottom < 272 ? bottom : 272) - (top > -272 ? top : -272);
        const int area = wide > 0 && high > 0 ? wide * high : 0;
        const int want = area < BEHIND_LEAST ? 0 : (int)floor(log2(area)) * 4 + (int)((area / exp2(floor(log2(area))) - 1) * 4);

        if (size[i] != want) {
            fprintf(stderr, "vita_behind: a box of %d pixels has size %d, not %d\n", area, size[i], want);
            failed = 1;
            return;
        }
    }
}

int main(void)
{
    const struct order_place *got;
    uint32_t own = 0;

    srand(7);
    sizes();
    window(BEHIND_ANY, BEHIND_ANY);
    check("windows on a wall", 1, 0);
    window(BEHIND_SOLID, BEHIND_ANY);
    check("windows on a wall with solid pixels", 1, 0);
    {
        /* a lake, and falls that end on it */
        const float lake[4][3] = {{-900, 100, 110}, {900, 100, 110}, {900, 100, 900}, {-900, 100, 900}};

        put_two(BEHIND_ANY, lake);
        for (int i = 0; i < 6; i++) {
            const float x = any(-300, 150), z = any(300, 800);
            const float fall[4][3] = {{x, -40, z}, {x + 150, -40, z}, {x + 150, 98, z}, {x, 98, z}};

            put_two(BEHIND_SOLID, fall);
        }
        check("falls over a lake", 1, 0);
    }
    /* many slabs, one over another in depth, each tilted: none crosses another */
    for (int round = 0; round < 40; round++) {
        for (int i = 0; i < 30; i++) {
            const float z = 100.0F + (float)i * 12.0F;
            float at[3][3];

            for (int k = 0; k < 3; k++) {
                const float x = any(-0.9F, 0.9F), y = any(-0.9F, 0.9F), deep = z / (1.0F - 0.25F * x - 0.35F * y);

                at[k][0] = x * deep;
                at[k][1] = y * deep;
                at[k][2] = deep;
            }
            put(rand() % 3, (const float(*)[3])at);
        }
        own += check("slabs", 0, 0);
    }
    if (own < 1000) {
        fprintf(stderr, "vita_behind: only %u pairs of the slabs were wrong by the middles\n", own);
        failed = 1;
    }
    /* three in a circle, each over the next: one pair has to be wrong, and it ends */
    for (int i = 0; i < 3; i++) {
        const float turn = 2.0943951F * (float)i, c = cosf(turn), s = sinf(turn);
        const float shape[4][3] = {{-0.8F, 0.25F, 100}, {-0.8F, 0.45F, 100}, {0.8F, 0.45F, 200}, {0.8F, 0.25F, 200}};
        float at[4][3];

        for (int k = 0; k < 4; k++) {
            at[k][0] = (shape[k][0] * c - shape[k][1] * s) * shape[k][2];
            at[k][1] = (shape[k][0] * s + shape[k][1] * c) * shape[k][2];
            at[k][2] = shape[k][2];
        }
        put_two(BEHIND_ANY, (const float(*)[3])at);
    }
    check("a circle", 0, 1000);
    /* two that only add keep the order of their depths */
    window(BEHIND_ADDS, BEHIND_ADDS);
    got = sorted();
    if (memcmp(got, middles, count * sizeof *order) != 0) {
        fprintf(stderr, "vita_behind: two that add changed places\n");
        failed = 1;
    }
    /* corners that are gone move nothing */
    for (uint32_t i = 0; i < count; i++) {
        all[i].kind = BEHIND_ANY;
        all[i].gone = 1;
    }
    got = sorted();
    if (memcmp(got, middles, count * sizeof *order) != 0) {
        fprintf(stderr, "vita_behind: triangles without corners changed places\n");
        failed = 1;
    }
    count = 0;
    /* more than it looks at, and more pairs than it tests: only the largest are looked at, and none is lost */
    for (int i = 0; i < MOST; i++) {
        float at[3][3];
        const float wide = i % 4 ? 0.05F : 0.6F, x = any(-0.9F, 0.9F), y = any(-0.9F, 0.9F);

        for (int k = 0; k < 3; k++) {
            at[k][2] = any(100, 300);
            at[k][0] = (x + any(-wide, wide)) * at[k][2];
            at[k][1] = (y + any(-wide, wide)) * at[k][2];
        }
        put(rand() % 3, (const float(*)[3])at);
    }
    got = sorted();
    whole("a crowd", got);
    if (behind_told.looked > BEHIND_WANTED || behind_told.looked < BEHIND_WANTED / 2 || behind_told.tests > BEHIND_TESTS) {
        fprintf(stderr, "vita_behind: a crowd: %u looked at, %u tests\n", behind_told.looked, behind_told.tests);
        failed = 1;
    }
    return (int)failed;
}
