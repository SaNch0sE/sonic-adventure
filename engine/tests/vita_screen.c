/* engine/vita/loose.c on a strip of the screen's own nearer than 1, as the title draws its logo at z 0.6: the GPU keeps
 * depths of 1 and less, so the strip's w is at least 1. it lies on the same pixels, and its triangles' depths for the
 * sort stay the strip's own. vita_screen, no arguments */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "loose.h"

static int failed;

static void check(int ok, const char *what, float got)
{
    if (!ok) {
        printf("vita_screen: %s (%g)\n", what, got);
        failed = 1;
    }
}

/* a 256 by 256 texture's quad at depth z, its top left at 64, 110 */
static void quad(float z)
{
    sa_point points[4] = {{{64, 110, z}, {0, 0}, 0xffffffff},
                          {{64, 366, z}, {0, 1}, 0xffffffff},
                          {{320, 110, z}, {1, 0}, 0xffffffff},
                          {{320, 366, z}, {1, 1}, 0xffffffff}};
    sa_triangles t;
    sa_view v;
    struct loose_vertex out[6];
    float zs[2];
    uint32_t count;

    memset(&t, 0, sizeof t);
    memset(&v, 0, sizeof v);
    t.count = 2;
    t.form = SA_TRIANGLES_STRIP;
    t.flags = SA_TRIANGLES_TEXTURE | SA_TRIANGLES_BLEND | SA_TRIANGLES_SCREEN;
    count = loose_triangles(&t, points, &v, out, zs);
    check(count == 6, "a quad is two triangles", (float)count);
    for (uint32_t i = 0; i < count; i++) {
        const float w = out[i].at[2];
        /* each corner is one of the four, so its pixel is one of theirs */
        const float x = (out[i].at[0] / w + 1.0F) * 320.0F, y = (1.0F - out[i].at[1] / w) * 240.0F;

        check(w >= 1.0F, "w is 1 or more, as the GPU keeps 1/w", w);
        check(fabsf(x - 64.0F) < 1e-3F || fabsf(x - 320.0F) < 1e-3F, "x stays on its pixel", x);
        check(fabsf(y - 110.0F) < 1e-3F || fabsf(y - 366.0F) < 1e-3F, "y stays on its pixel", y);
    }
    for (int i = 0; i < 2; i++) {
        check(fabsf(zs[i] - z) < 1e-6F, "the sort takes the strip's own depth", zs[i]);
    }
}

int main(void)
{
    quad(0.6F);
    quad(0.5F);
    quad(2.0F);
    if (!failed) {
        printf("vita_screen: ok\n");
    }
    return failed;
}
