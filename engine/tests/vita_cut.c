/* engine/vita/cut.c on triangles at random: the pieces cover what lies past the GPU's near plane and inside the
 * screen's edges, no more and no less, turn as the whole does, and lie in slabs thin enough to sort. and what lies just
 * over or under a sheet of them sorts before or after them */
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

/* the piece of a sheet that a ray from the eye meets, or -1 */
static int met(const struct cut_point *points, const struct cut_piece *pieces, uint32_t count, float x, float y)
{
    for (uint32_t i = 0; i < count; i++) {
        float side[3];

        for (int j = 0; j < 3; j++) {
            const struct cut_point *a = &points[pieces[i].at[j]], *b = &points[pieces[i].at[(j + 1) % 3]];

            side[j] = (b->x / b->z - a->x / a->z) * (y - a->y / a->z) - (b->y / b->z - a->y / a->z) * (x - a->x / a->z);
        }
        if ((side[0] > 0 && side[1] > 0 && side[2] > 0) || (side[0] < 0 && side[1] < 0 && side[2] < 0)) {
            return (int)i;
        }
    }
    return -1;
}

static float beside(float key, float *least, const float n[3], const float t[3][3])
{
    float past[3], meets[3];
    int32_t past_bits[3], meets_bits[3];

    for (int i = 0; i < 3; i++) {
        past[i] = n[0] * t[i][0] + n[1] * t[i][1] + n[2] * t[i][2];
        meets[i] = past[i] > 0 ? t[i][2] / past[i] : CUT_NEVER;
    }
    memcpy(past_bits, past, sizeof past);
    memcpy(meets_bits, meets, sizeof meets);
    return cut_beside(key, least, past_bits, meets_bits);
}

/* a sea seen from above it, and triangles just over it and just under: each is to be sorted before or after the pieces
 * it is seen with, as each pixel's depth has it. own counts those its own depth puts wrong */
static uint32_t beside_wrong(uint32_t *own, uint32_t *seen)
{
    static struct cut_point points[CUT_POINTS];
    static struct cut_piece pieces[CUT_PIECES];
    uint32_t wrong = 0;

    *own = *seen = 0;
    for (int n = 0; n < 4000; n++) {
        /* the eye is high over the sea and looks down by an angle */
        const float high = some(20, 300), down = some(0.1F, 1.4F), c = cosf(down), s = sinf(down), low = some(1, 15);
        const float flat[3][2] = {{-4000, -3000}, {4000, -3000}, {0, 6000}};
        struct scene_vertex corner[3] = {0};
        float at[3][3], plane[3], deep[3], floor_at[3][3], floor_plane[3];
        uint32_t used, count;

        for (int i = 0; i < 3; i++) {
            at[i][0] = floor_at[i][0] = flat[i][0];
            at[i][1] = -high * c + flat[i][1] * s;
            at[i][2] = high * s + flat[i][1] * c;
            floor_at[i][1] = -(high + low) * c + flat[i][1] * s;
            floor_at[i][2] = (high + low) * s + flat[i][1] * c;
        }
        count = cut_triangle(corner, (const float(*)[3])at, points, &used, pieces);
        wrong += !cut_sheet((const float(*)[3])at, plane) || !cut_sheet((const float(*)[3])floor_at, floor_plane);
        for (int k = 0; k < 50; k++) {
            const int under = k & 1;
            const float x = some(-200, 200), z = some(0, 400), wide = some(2, 60);
            float t[3][3], key = 0, moved, least = 0;

            for (int i = 0; i < 3; i++) {
                const float y = under ? -some(0.05F, low) : some(0.05F, 15), tz = z + some(-wide, wide);

                t[i][0] = x + some(-wide, wide);
                t[i][1] = (y - high) * c + tz * s;
                t[i][2] = (high - y) * s + tz * c;
                deep[i] = t[i][2];
                key += deep[i] / 3;
            }
            float highest = fmaxf(deep[0], fmaxf(deep[1], deep[2])), lowest = fminf(deep[0], fminf(deep[1], deep[2]));
            if (lowest < 1 || cut_wanted(lowest, highest)) {
                continue;
            }
            moved = beside(key, &least, plane, (const float(*)[3])t);
            if (under) { /* a second sheet under both changes nothing */
                moved = beside(moved, &least, floor_plane, (const float(*)[3])t);
            }
            for (int j = 0; j < 8; j++) {
                const float a = some(0, 1), b = some(0, 1 - a), e = 1 - a - b;
                const float pz = a * t[0][2] + b * t[1][2] + e * t[2][2];
                const int i = met(points, pieces, count, (a * t[0][0] + b * t[1][0] + e * t[2][0]) / pz,
                                  (a * t[0][1] + b * t[1][1] + e * t[2][1]) / pz);

                if (i >= 0) {
                    ++*seen;
                    *own += under ? key < pieces[i].z : key > pieces[i].z;
                    wrong += under ? moved < pieces[i].z : moved > pieces[i].z;
                }
            }
        }
    }
    return wrong;
}

/* two sheets, a pool's water and the floor under it, each cut: at every place of the screen the floor's piece is to go
 * before the water's, and the water's keep their depths. own counts the places the pieces' own depths put wrong */
static uint32_t sheets_wrong(uint32_t *own, uint32_t *seen)
{
    static struct cut_point points[2][CUT_POINTS];
    static struct cut_piece pieces[2][CUT_PIECES];
    static float key[2][CUT_PIECES];
    uint32_t wrong = 0;

    *own = *seen = 0;
    for (int n = 0; n < 4000; n++) {
        const float high = some(5, 300), low = some(1, 15), down = some(0.1F, 1.4F), c = cosf(down), s = sinf(down);
        const float flat[3][2] = {{-300, -200}, {300, -200}, {0, 400}};
        const struct scene_vertex corner[3] = {0};
        float at[2][3][3], plane[2][3];
        uint32_t used, count[2];

        for (int k = 0; k < 2; k++) {
            /* each is turned its own way, so their pieces differ */
            const float over = high + (k ? low : 0), turn = some(0, 6.28F), tc = cosf(turn), ts = sinf(turn);

            for (int i = 0; i < 3; i++) {
                const float x = flat[i][0] * tc - flat[i][1] * ts, z = flat[i][0] * ts + flat[i][1] * tc;

                at[k][i][0] = x;
                at[k][i][1] = -over * c + z * s;
                at[k][i][2] = over * s + z * c;
            }
            count[k] = cut_triangle(corner, (const float(*)[3])at[k], points[k], &used, pieces[k]);
            wrong += !cut_sheet((const float(*)[3])at[k], plane[k]);
        }
        for (int k = 0; k < 2; k++) {
            for (uint32_t i = 0; i < count[k]; i++) {
                float past[3], meets[3], least = 0;
                int32_t past_bits[3], meets_bits[3];

                for (int j = 0; j < 3; j++) {
                    const struct cut_point *p = &points[k][pieces[k][i].at[j]];

                    past[j] = plane[!k][0] * p->x + plane[!k][1] * p->y + plane[!k][2] * p->z;
                    meets[j] = past[j] > 0 ? p->z / past[j] : CUT_NEVER;
                }
                memcpy(past_bits, past, sizeof past);
                memcpy(meets_bits, meets, sizeof meets);
                key[k][i] = cut_sheet_beside(pieces[k][i].z, &least, past_bits, meets_bits);
                wrong += !k && key[k][i] != pieces[k][i].z;
            }
        }
        for (int j = 0; j < 50; j++) {
            const float x = some(-1, 1), y = some(-1, 1);
            const int water = met(points[0], pieces[0], count[0], x, y), under = met(points[1], pieces[1], count[1], x, y);

            if (water >= 0 && under >= 0) {
                ++*seen;
                *own += pieces[1][under].z < pieces[0][water].z;
                wrong += key[1][under] < key[0][water];
            }
        }
    }
    return wrong;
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
    uint32_t own, seen, beside = beside_wrong(&own, &seen);
    printf("cut_beside: %u wrong of %u places beside a sheet, %u by the triangle's own depth\n", beside, seen, own);
    uint32_t sheets_own, sheets_seen, sheets = sheets_wrong(&sheets_own, &sheets_seen);
    printf("cut_sheet_beside: %u wrong of %u places of a sheet over another, %u by the pieces' own depths\n", sheets,
           sheets_seen, sheets_own);
    uint32_t drawn_over, under = under_wrong(&drawn_over);
    printf("cut_under: %u wrong of 80000, %u of 20000 floors nearer than their shadow by the triangle's own depth\n", under,
           drawn_over);
    return sheets || !sheets_own || under || !drawn_over || beside || !own || hides || turn || thick || place || uv || area || edge || twice;
}
