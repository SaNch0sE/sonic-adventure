/* engine/vita/fog.c, the fog by plain distance, held to the PowerVR's rule as engine/pc/shaders/draw.frag has it: the
 * entry by the logarithm of 1 over the distance, and the rest between it and the next. the tables are of the shapes the
 * game makes: even from a near to a far distance, thicker and thicker, and none. the GPU's look between two steps, of
 * 8 bits, is done here too */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "fog.h"

static double rule(const uint8_t table[128], double distance)
{
    double z = fmin(fmax(1 / distance, 1), 255.9999), e = floor(log2(z)), m = z * 16 / exp2(e) - 16;
    int at = (int)(floor(m) + e * 16);

    return table[at] + (table[at < 127 ? at + 1 : 127] - table[at]) * (m - floor(m));
}

static double looked(const uint8_t steps[FOG_STEPS], double distance)
{
    double at = fmin(fmax(distance, 0), 1) * FOG_STEPS - 0.5, low = floor(at);
    int a = low < 0 ? 0 : (int)low, b = low + 1 > FOG_STEPS - 1 ? FOG_STEPS - 1 : (int)low + 1;

    return steps[a] + (steps[b] - steps[a]) * floor((at - low) * 256) / 256;
}

int main(void)
{
    static const double ends[][2] = {{0, 1}, {0.1, 0.9}, {0.5, 1}, {0.02, 0.3}, {0.004, 0.06}, {0.9, 1}};
    static uint8_t steps[FOG_STEPS];
    double worst = 0;
    int failed = 0;

    for (int k = 0; k < 8; k++) {
        uint8_t table[128];

        for (int i = 0; i < 128; i++) {
            double away = 1 / (exp2(i / 16) * (1 + (i % 16) / 16.0)), fog;

            fog = k < 6 ? (away - ends[k][0]) / (ends[k][1] - ends[k][0]) : k == 6 ? 1 - exp(-3 * away) : 0;
            table[i] = (uint8_t)(fmin(fmax(fog, 0), 1) * 255);
        }
        fog_by_distance(table, steps);
        for (double d = 1.0 / 300; d < 1.2; d *= 1.0007) {
            double off = fabs(looked(steps, d) - rule(table, d));

            worst = off > worst ? off : worst;
            if (off > 1) {
                printf("vita_fog: table %d at %.5f: %.2f for %.2f\n", k, d, looked(steps, d), rule(table, d));
                failed = 1;
                break;
            }
        }
    }
    printf("vita_fog: %s, at most %.2f of 255 off\n", failed ? "FAILED" : "ok", worst);
    return failed;
}
