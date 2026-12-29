/* engine/vita/cut.c on triangles at random: the pieces cover what lies past the GPU's near plane and inside the
 * screen's edges, no more and no less, turn as the whole does, lie in slabs thin enough to sort, and don't go through the
 * plane of a sheet: the sea, where foam slopes into it */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cut.h"
#include "texels.h"

static float some(float low, float high) { return low + (high - low) * (float)rand() / (float)RAND_MAX; }
static double turned(const struct scene_vertex *t)
{
    return ((double)t[1].at[0] - t[0].at[0]) * ((double)t[2].at[1] - t[0].at[1]) -
           ((double)t[1].at[1] - t[0].at[1]) * ((double)t[2].at[0] - t[0].at[0]);
}

/* the reference: the polygon p, count corners of x, y, z, on the side of plane where a x + b y + c z + d >= 0 */
static int keep(double p[][3], int count, double a, double b, double c, double d)
{
    double out[16][3];
    int made = 0;

    for (int i = 0; i < count; i++) {
        const double *s = p[i], *e = p[(i + 1) % count];
        double vs = a * s[0] + b * s[1] + c * s[2] + d, ve = a * e[0] + b * e[1] + c * e[2] + d;

        if (vs >= 0) {
            for (int j = 0; j < 3; j++) out[made][j] = s[j];
            made++;
        }
        if ((vs >= 0) != (ve >= 0)) {
            double f = vs / (vs - ve);
            for (int j = 0; j < 3; j++) out[made][j] = s[j] + (e[j] - s[j]) * f;
            made++;
        }
    }
    for (int i = 0; i < made; i++) {
        for (int j = 0; j < 3; j++) p[i][j] = out[i][j];
    }
    return made;
}

/* the part of the triangle past z = 1 and inside the screen's edges, as turned measures it */
static double inside(const struct scene_vertex *t)
{
    double p[16][3], sum = 0;
    int count = 3;

    for (int i = 0; i < 3; i++) {
        for (int j = 0; j < 3; j++) p[i][j] = t[i].at[j];
    }
    count = keep(p, count, 0, 0, 1, -1);
    count = keep(p, count, -1, 0, CUT_EDGE, 0);
    count = keep(p, count, 1, 0, CUT_EDGE, 0);
    count = keep(p, count, 0, -1, CUT_EDGE, 0);
    count = keep(p, count, 0, 1, CUT_EDGE, 0);
    for (int i = 0; i < count; i++) {
        sum += p[i][0] * p[(i + 1) % count][1] - p[(i + 1) % count][0] * p[i][1];
    }
    return sum;
}

/* cut_hides takes the title's water, and nothing that shows what lies behind */
static uint32_t hides_wrong(void)
{
    sa_cap_material water = {.flags = SA_MAT_TEXTURE | SA_MAT_BLEND, .src = SA_BLEND_SRC_ALPHA, .dst = SA_BLEND_INV_SRC_ALPHA};
    sa_cap_material plain = water, glow = water, solid = water;

    plain.flags = SA_MAT_BLEND;
    glow.dst = SA_BLEND_ONE;
    solid.flags = SA_MAT_TEXTURE;
    return !cut_hides(&water, 254, TEXELS_565) + !cut_hides(&water, 255, TEXELS_565) + !cut_hides(&plain, 254, TEXELS_4444) +
           cut_hides(&water, 253, TEXELS_565) + cut_hides(&water, 255, TEXELS_1555) + cut_hides(&water, 255, TEXELS_4444) +
           cut_hides(&water, 255, TEXELS_8888) + cut_hides(&glow, 255, TEXELS_565) + cut_hides(&solid, 255, TEXELS_565);
}

/* a shadow a little above a tilted floor lies on it. one under it, high over it, or beside a wall it passes through does
 * not. it returns the wrong answers */
static uint32_t under_wrong(uint32_t *own)
{
    uint32_t wrong = 0;

    *own = 0;
    for (int n = 0; n < 20000; n++) {
        const float turn = some(0.2F, 1.4F), c = cosf(turn), s = sinf(turn), high = some(10, 200);
        const float lift = some(0.002F, 0.1F) * high, x = some(-50, 50), z = some(high, high * 3), wide = some(1, 5);
        const float flat[3][2] = {{-900, -300}, {900, -200}, {0, 1500}};
        const float spot[4][2] = {{x - wide, z - wide}, {x + wide, z - wide}, {x - wide, z + wide}, {x + wide, z + wide}};
        float floor_at[3][3], on[4][3], below[4][3], over[4][3], through[4][3], key = 0, mean = 0;

        for (int i = 0; i < 3; i++) {
            floor_at[i][0] = flat[i][0];
            floor_at[i][1] = -high * c + flat[i][1] * s;
            floor_at[i][2] = high * s + flat[i][1] * c;
            mean += floor_at[i][2] / 3;
        }
        for (int i = 0; i < 4; i++) {
            const float up[4] = {lift, -lift, high * 0.4F, i & 1 ? lift : -lift};
            float(*const to[4])[3] = {on, below, over, through};

            for (int k = 0; k < 4; k++) {
                to[k][i][0] = spot[i][0];
                to[k][i][1] = (up[k] - high) * c + spot[i][1] * s;
                to[k][i][2] = (high - up[k]) * s + spot[i][1] * c;
            }
            key += on[i][2] / 4;
        }
        *own += mean < key; /* the floor would be drawn over it */
        wrong += !cut_under((const float(*)[3])floor_at, (const float(*)[3])on, 4);
        wrong += cut_under((const float(*)[3])floor_at, (const float(*)[3])below, 4);
        wrong += cut_under((const float(*)[3])floor_at, (const float(*)[3])over, 4);
        wrong += cut_under((const float(*)[3])floor_at, (const float(*)[3])through, 4);
    }
    return wrong;
}

/* cut_finer: a triangle's uvs still fit 16 bits once made finer, and would not at twice that, or it is the most. it returns
 * the wrong answers */
static uint32_t finer_wrong(uint32_t tries)
{
    uint32_t wrong = 0;

    for (uint32_t n = 0; n < tries; n++) {
        const float reach = 32767.0F / (float)(1 << rand() % 12);
        struct scene_vertex t[3] = {0};
        long most = 0;
        uint32_t finer;

        for (int i = 0; i < 3; i++) {
            for (int j = 0; j < 2; j++) {
                t[i].uv[j] = (int16_t)some(-reach, reach);
                most = labs(t[i].uv[j]) > most ? labs(t[i].uv[j]) : most;
            }
        }
        finer = cut_finer(t);
        wrong += finer > CUT_FINEST || most << finer > INT16_MAX || (finer < CUT_FINEST && most << (finer + 1) <= INT16_MAX);
    }
    return wrong;
}

/* a sheet's plane: which sets make one and which go through it, by a sea and a strip of foam of Station Square's shore,
 * the models turned, moved and scaled at random. it returns the wrong answers of 11 a try and 3 more */
static uint32_t sheets_wrong(uint32_t tries)
{
    const float sea_middle[3] = {220, 0, 4420}, sea_reach[3] = {2830, 0, 2751}, small[3] = {2830, 0, 40}, thick[3] = {2830, 1, 2751};
    const float foam_middle[3] = {78, 0.4F, 1809}, foam_reach[3] = {315, 2.1F, 141}, shoe[3] = {1, 1, 1};
    const float under[3] = {78, -30, 1809}, inland[3] = {78, 0.4F, 1200}, tide[3] = {220, 0.01F, 4420}, lower[3] = {220, -3, 4420};
    uint32_t wrong = 0;

    for (uint32_t n = 0; n < tries; n++) {
        const float a = some(-3, 3), b = some(-0.5F, 0.5F), size = some(1, 2), ca = cosf(a), sa = sinf(a), cb = cosf(b), sb = sinf(b);
        const float world[12] = {size * ca, size * -sa * cb, size * sa * sb, some(-900, 900), size * sa, size * ca * cb,
                                 size * -ca * sb, some(-900, 900), 0, size * sb, size * cb, some(-900, 900)};
        struct cut_sheet sheets[CUT_SHEETS];
        float plane[4], far = 0;

        wrong += cut_sheet_add(sheets, 0, sea_middle, small, world) != 0;
        wrong += cut_sheet_add(sheets, 0, sea_middle, thick, world) != 0;
        wrong += cut_sheet_add(sheets, 0, sea_middle, sea_reach, world) != 1;
        wrong += cut_sheet_add(sheets, 1, tide, sea_reach, world) != 1; /* the same plane again */
        wrong += cut_sheet_through(sheets, 0, foam_middle, foam_reach, world, plane) != 0;
        wrong += cut_sheet_through(sheets, 1, sea_middle, sea_reach, world, plane) != 0;
        wrong += !cut_sheet_through(sheets, 1, foam_middle, shoe, world, plane); /* a small one too */
        wrong += cut_sheet_through(sheets, 1, under, foam_reach, world, plane) != 0;
        wrong += cut_sheet_add(sheets, 1, lower, sea_reach, world) != 2;
        /* 7 up in the model, whichever way the plane was turned, is 7 times its size away */
        wrong += !cut_sheet_through(sheets, 1, foam_middle, foam_reach, world, plane);
        far = cut_past(plane, (const float[3]){some(-50, 50), 7, some(-50, 50)});
        wrong += fabsf(fabsf(far) - 7 * size) > 0.02F;
    }
    /* the plane goes on under the land, and the sea does not */
    const float level[12] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0};
    struct cut_sheet sea[CUT_SHEETS];
    float plane[4];

    wrong += cut_sheet_add(sea, 0, sea_middle, sea_reach, level) != 1;
    wrong += !cut_sheet_through(sea, 1, foam_middle, foam_reach, level, plane);
    wrong += cut_sheet_through(sea, 1, inland, foam_reach, level, plane) != 0;
    return wrong;
}

/* whether a piece has corners on both sides of plane */
static int through(const float plane[4], const struct cut_point *points, const struct cut_piece *p)
{
    float low = 1e30F, high = -1e30F;

    for (int j = 0; j < 3; j++) {
        const float past = cut_past(plane, points[p->at[j]].at);

        low = fminf(low, past);
        high = fmaxf(high, past);
    }
    return low < -0.01F && high > 0.01F;
}

int main(void)
{
    static struct cut_point points[CUT_POINTS];
    static struct cut_piece out[CUT_PIECES];
    uint32_t turn = 0, thick = 0, place = 0, uv = 0, crossed = 0, crossing = 0, area = 0, edge = 0, twice = 0, share = 0, corners = 0, pieces = 0, most = 0, cut = 0;

    srand(1);
    for (int n = 0; n < 200000; n++) {
        struct scene_vertex t[3] = {0};
        float at[3][3], reach = n % 4 ? 300.0F : 3000.0F;
        double whole, sum = 0;

        /* the corners stand where the GPU sees them too, so each piece shows where it lies */
        for (int i = 0; i < 3; i++) {
            t[i].at[0] = at[i][0] = some(-reach, reach);
            t[i].at[1] = at[i][1] = some(-reach, reach);
            t[i].at[2] = at[i][2] = some(-reach / 2, reach);
            t[i].uv[0] = (int16_t)(t[i].at[0] * 10);
            t[i].normal[i] = 1; /* its share of the three corners, as deep_put has it */
        }
        /* every other one goes by a sheet as well, some way from the middle of the view */
        const float a = some(-3, 3), b = some(-1, 1);
        const float plane[4] = {cosf(a) * cosf(b), sinf(b), sinf(a) * cosf(b), some(-reach / 4, reach / 4)};
        const int by_sheet = n / 2 % 2 && cut_through(plane, t[0].at, t[1].at, t[2].at);
        uint32_t used, count = cut_triangle(t, at, by_sheet ? plane : NULL, points, &used, out);
        crossing += (uint32_t)by_sheet;
        corners += used;
        /* the slabs of a sheet's two sides each have the points along it */
        for (uint32_t i = 0; i < used && !by_sheet; i++) {
            for (uint32_t k = i + 1; k < used; k++) twice += memcmp(&points[i], &points[k], sizeof points[i]) == 0;
        }
        pieces += count;
        most = count > most ? count : most;
        cut += count > 1;
        whole = turned(t);
        for (uint32_t k = 0; k < count; k++) {
            struct scene_vertex p[3] = {0};
            for (int j = 0; j < 3; j++) {
                const struct cut_point *from = &points[out[k].at[j]];
                memcpy(p[j].at, from->at, sizeof from->at);
                p[j].uv[0] = (int16_t)lrintf(from->uv[0]);
                place += out[k].at[j] >= used || fabsf(from->x - from->at[0]) > 0.01F || fabsf(from->y - from->at[1]) > 0.01F ||
                         fabsf(from->z - from->at[2]) > 0.01F;
            }
            float low = fminf(p[0].at[2], fminf(p[1].at[2], p[2].at[2])), high = fmaxf(p[0].at[2], fmaxf(p[1].at[2], p[2].at[2]));
            double own = turned(p);

            crossed += by_sheet && through(plane, points, &out[k]);

            sum += own;
            turn += own * whole < -fabs(whole) * 2; /* floats leave a sliver a unit or so */
            thick += low < 0.99F || (by_sheet ? cut_wanted(low, high) : high - low > fmaxf(8, high / 8) * 1.01F);
            place += out[k].z < low - 0.01F || out[k].z > high + 0.01F;
            uv += fabsf((float)p[0].uv[0] - p[0].at[0] * 10) > 2;
            for (int j = 0; j < 3; j++) {
                float reach_at = CUT_EDGE * p[j].at[2] * 1.0001F + 0.01F;

                edge += fabsf(p[j].at[0]) > reach_at || fabsf(p[j].at[1]) > reach_at;
            }
        }
        for (uint32_t i = 0; i < used; i++) {
            const float *of = points[i].normal;

            for (int k = 0; k < 3; k++) {
                share += fabsf(of[0] * t[0].at[k] + of[1] * t[1].at[k] + of[2] * t[2].at[k] - points[i].at[k]) > 0.05F;
            }
            share += fabsf(of[0] + of[1] + of[2] - 1) > 1e-4F || fminf(of[0], fminf(of[1], of[2])) < -1e-4F;
        }
        area += fabs(sum - inside(t)) > 1e-3 * fabs(whole) + 8;
    }
    printf("200000 triangles, %u cut, %u pieces, at most %u; bad: %u turned, %u thick, %u misplaced, %u uvs, %u areas, "
           "%u past the edges, %u points twice of %u\n",
           cut, pieces, most, turn, thick, place, uv, area, edge, twice, corners);
    printf("%u points with a wrong share of the corners\n", share);
    printf("%u of them through a sheet, %u pieces still are\n", crossing, crossed);
    uint32_t finer = finer_wrong(100000);
    printf("cut_finer: %u wrong of 100000\n", finer);
    uint32_t sheets = sheets_wrong(20000);
    printf("cut_sheet_add, cut_sheet_through: %u wrong of 220003\n", sheets);
    uint32_t hides = hides_wrong();
    printf("cut_hides: %u wrong of 9\n", hides);
    uint32_t drawn_over, under = under_wrong(&drawn_over);
    printf("cut_under: %u wrong of 80000, %u of 20000 floors nearer than their shadow by the triangle's own depth\n", under,
           drawn_over);
    return crossed || !crossing || sheets || finer || under || !drawn_over || hides || turn || thick || place || uv || area || edge || twice || share;
}
