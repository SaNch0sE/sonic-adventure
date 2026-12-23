/* engine/vita/order.c, the order the Vita draws its see-through triangles in, held to the merge sort gxm.c had: farther
 * first, those as far in the order given, and those of the screen after all the rest. the depths are drawn from a few
 * values, so many tie, with -0 beside 0 and some below 0 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "order.h"

#define SCREEN 0x80000000U
#define MOST 24000

static int goes_before(const struct order_place *a, const struct order_place *b)
{
    return (a->item ^ b->item) & SCREEN ? (b->item & SCREEN) != 0 : a->z >= b->z;
}

static const struct order_place *merged(struct order_place *from, struct order_place *to, uint32_t count)
{
    for (uint32_t w = 1; w < count; w *= 2) {
        for (uint32_t at = 0; at < count; at += 2 * w) {
            uint32_t a = at, a_end = at + w < count ? at + w : count;
            uint32_t b = a_end, b_end = at + 2 * w < count ? at + 2 * w : count;

            for (uint32_t k = at; k < b_end; k++) {
                to[k] = b >= b_end || (a < a_end && goes_before(&from[a], &from[b])) ? from[a++] : from[b++];
            }
        }
        struct order_place *swap = from;

        from = to;
        to = swap;
    }
    return from;
}

static struct order_place given[MOST], want_a[MOST], want_b[MOST], got_a[MOST], got_b[MOST];

int main(void)
{
    static const uint32_t counts[] = {0, 1, 2, 3, 7, 100, 3818, MOST};
    static const float depths[] = {1.0F, 2.5F, 2.5F, 1e4F, 0.0F, -0.0F, -3.0F, 7.125F, 1e-3F, 400.0F};

    srand(7);
    for (size_t c = 0; c < sizeof counts / sizeof counts[0]; c++) {
        for (int round = 0; round < 3; round++) {
            uint32_t count = counts[c];
            const struct order_place *want, *got;

            for (uint32_t i = 0; i < count; i++) {
                float z = round == 2 ? (float)rand() / 1000.0F : depths[rand() % 10];

                given[i] = (struct order_place){.z = z, .item = i | (rand() % 5 == 0 ? SCREEN : 0)};
            }
            memcpy(want_a, given, count * sizeof *given);
            memcpy(got_a, given, count * sizeof *given);
            want = merged(want_a, want_b, count);
            got = order_places(got_a, got_b, count, SCREEN);
            for (uint32_t i = 0; i < count; i++) {
                if (got[i].item != want[i].item) {
                    fprintf(stderr, "vita_order: %u places, round %d: %u is item %x, not %x\n", count, round, i, got[i].item,
                            want[i].item);
                    return 1;
                }
            }
        }
    }
    return 0;
}
