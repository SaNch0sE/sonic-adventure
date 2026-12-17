/* engine/vita/cut.c on triangles at random: the pieces cover what lies past the GPU's near plane, no more and no less,
 * turn as the whole does, and lie in slabs thin enough to sort */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include "cut.h"

static float some(float low, float high) { return low + (high - low) * (float)rand() / (float)RAND_MAX; }
static double turned(const struct scene_vertex *t)
{
    return ((double)t[1].at[0] - t[0].at[0]) * ((double)t[2].at[1] - t[0].at[1]) -
           ((double)t[1].at[1] - t[0].at[1]) * ((double)t[2].at[0] - t[0].at[0]);
}
int main(void)
{
    static struct scene_vertex out[900];
    static float zs[300];
    uint32_t turn = 0, thick = 0, place = 0, uv = 0, area = 0, pieces = 0, most = 0, cut = 0;

    srand(1);
    for (int n = 0; n < 200000; n++) {
        struct scene_vertex t[3] = {0};
        float z[3], reach = n % 4 ? 300.0F : 3000.0F;
        double whole, sum = 0, part = 0;

        /* depth is at[2] here, so each piece shows where it lies */
        for (int i = 0; i < 3; i++) {
            t[i].at[0] = some(-reach, reach);
            t[i].at[1] = some(-reach, reach);
            t[i].at[2] = z[i] = some(-reach / 2, reach);
            t[i].uv[0] = (int16_t)(t[i].at[0] * 10);
        }
        uint32_t count = cut_triangle(t, z, out, zs, 300);
        pieces += count;
        most = count > most ? count : most;
        cut += count > 1;
        whole = turned(t);
        /* the share past z = 1, by the corner that is alone on its side */
        int over = (z[0] > 1) + (z[1] > 1) + (z[2] > 1);
        if (over == 3) {
            part = 1;
        } else if (over) {
            int a = 0;
            for (int i = 0; i < 3; i++) {
                a = (z[i] > 1) == (over == 1) ? i : a;
            }
            int b = (a + 1) % 3, c = (a + 2) % 3;
            part = ((double)z[a] - 1) / ((double)z[a] - z[b]) * (((double)z[a] - 1) / ((double)z[a] - z[c]));
            part = over == 1 ? part : 1 - part;
        }
        for (uint32_t k = 0; k < count; k++) {
            const struct scene_vertex *p = &out[k * 3];
            float low = fminf(p[0].at[2], fminf(p[1].at[2], p[2].at[2])), high = fmaxf(p[0].at[2], fmaxf(p[1].at[2], p[2].at[2]));
            double own = turned(p);

            sum += own;
            turn += own * whole < -fabs(whole) * 2; /* floats leave a sliver a unit or so */
            thick += low < 0.99F || high - low > fmaxf(8, high / 8) * 1.01F;
            place += zs[k] < low - 0.01F || zs[k] > high + 0.01F;
            uv += fabsf((float)p[0].uv[0] - p[0].at[0] * 10) > 2;
        }
        area += fabs(sum - whole * part) > 1e-3 * fabs(whole) + 8;
    }
    printf("200000 triangles, %u cut, %u pieces, at most %u; bad: %u turned, %u thick, %u misplaced, %u uvs, %u areas\n", cut, pieces,
           most, turn, thick, place, uv, area);
    return turn || thick || place || uv || area;
}
