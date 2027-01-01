#include "fog.h"

void fog_by_distance(const uint8_t table[128], uint8_t out[FOG_STEPS])
{
    for (int i = 0; i < FOG_STEPS; i++) {
        float z = FOG_STEPS / ((float)i + 0.5F), part;
        int entry = 0, at;

        while (z >= 2.0F && entry < 128) {
            z *= 0.5F;
            entry += 16;
        }
        if (entry == 128) { /* nearer than the table goes */
            out[i] = table[127];
            continue;
        }
        part = (z - 1.0F) * 16.0F;
        at = (int)part;
        part -= (float)at;
        at += entry;
        out[i] = (uint8_t)((float)table[at] + (float)(table[at < 127 ? at + 1 : 127] - table[at]) * part + 0.5F);
    }
}
