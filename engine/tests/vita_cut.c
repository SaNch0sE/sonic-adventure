/* engine/vita/cut.c on triangles at random: the pieces cover what lies past the GPU's near plane and inside the
 * screen's edges, no more and no less, turn as the whole does, and lie in slabs thin enough to sort */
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

int main(void)
{
    static struct cut_point points[CUT_POINTS];
    static struct cut_piece out[CUT_PIECES];
    uint32_t turn = 0, thick = 0, place = 0, uv = 0, area = 0, edge = 0, twice = 0, corners = 0, pieces = 0, most = 0, cut = 0;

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
        }
        uint32_t used, count = cut_triangle(t, at, points, &used, out);
        corners += used;
        for (uint32_t i = 0; i < used; i++) {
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

            sum += own;
            turn += own * whole < -fabs(whole) * 2; /* floats leave a sliver a unit or so */
            thick += low < 0.99F || high - low > fmaxf(8, high / 8) * 1.01F;
            place += out[k].z < low - 0.01F || out[k].z > high + 0.01F;
            uv += fabsf((float)p[0].uv[0] - p[0].at[0] * 10) > 2;
            for (int j = 0; j < 3; j++) {
                float reach_at = CUT_EDGE * p[j].at[2] * 1.0001F + 0.01F;

                edge += fabsf(p[j].at[0]) > reach_at || fabsf(p[j].at[1]) > reach_at;
            }
        }
        area += fabs(sum - inside(t)) > 1e-3 * fabs(whole) + 8;
    }
    printf("200000 triangles, %u cut, %u pieces, at most %u; bad: %u turned, %u thick, %u misplaced, %u uvs, %u areas, "
           "%u past the edges, %u points twice of %u\n",
           cut, pieces, most, turn, thick, place, uv, area, edge, twice, corners);
    uint32_t hides = hides_wrong();
    printf("cut_hides: %u wrong of 9\n", hides);
    uint32_t drawn_over, under = under_wrong(&drawn_over);
    printf("cut_under: %u wrong of 80000, %u of 20000 floors nearer than their shadow by the triangle's own depth\n", under,
           drawn_over);
    return under || !drawn_over || hides || turn || thick || place || uv || area || edge || twice;
}
