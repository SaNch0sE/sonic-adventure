/* the fog table by plain distance. the PowerVR finds its entry by the logarithm of 1 over the distance, which took the
 * Vita's GPU 8 ms of a picture with see-through walls behind one another. here every step of the distance has its fog
 * ready, and a pixel is one look away from it. engine/tests/vita_fog.c holds it to the PowerVR's rule */
#ifndef VITA_FOG_H
#define VITA_FOG_H
#include <stdint.h>

#define FOG_STEPS 4096 /* 16 in the nearest octave, as many as the table's own entries there. the GPU takes no more */

/* table: the 128 entries, nearer ones later. out: the fog at (i + 0.5) / FOG_STEPS of the farthest distance */
void fog_by_distance(const uint8_t table[128], uint8_t out[FOG_STEPS]);
#endif
