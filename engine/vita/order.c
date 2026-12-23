/* a radix sort: see order.h. each place's key is its depth's bits turned so that a farther place's key is smaller, and
 * four passes of 8 bits, each stable, order the keys; a last stable pass moves the screen's places after the rest. a
 * merge sort, as before, compared and branched on each place in each of its 12 passes over 3818 places, which the
 * Cortex-A9 guessed wrong at about half the time */
#include "order.h"

#include <string.h>

/* farther first: the bits of z as a number that grows as z shrinks. -0 is 0, as a comparison has them alike. it stays
 * among the integers, since a float's comparison holds the Cortex-A9 up for some 20 cycles */
static uint32_t key_of(float z)
{
    uint32_t bits;

    memcpy(&bits, &z, sizeof bits);
    if (bits << 1 == 0) {
        bits = 0;
    }
    return bits & 0x80000000U ? bits : ~bits & 0x7fffffffU;
}

const struct order_place *order_places(struct order_place *places, struct order_place *other, uint32_t count,
                                       uint32_t screen)
{
    uint32_t counts[4][256], screens = 0;
    struct order_place *from = places, *to = other;

    if (count < 2) {
        return places;
    }
    memset(counts, 0, sizeof counts);
    for (uint32_t i = 0; i < count; i++) {
        uint32_t key = key_of(places[i].z);

        places[i].key = key;
        counts[0][key & 0xff]++;
        counts[1][key >> 8 & 0xff]++;
        counts[2][key >> 16 & 0xff]++;
        counts[3][key >> 24]++;
        screens += (places[i].item & screen) != 0;
    }
    for (int pass = 0; pass < 4; pass++) {
        uint32_t *c = counts[pass], at = 0, shift = (uint32_t)pass * 8;

        if (c[places[0].key >> shift & 0xff] == count) {
            continue; /* every key alike in these bits */
        }
        for (int b = 0; b < 256; b++) {
            uint32_t n = c[b];

            c[b] = at;
            at += n;
        }
        for (uint32_t i = 0; i < count; i++) {
            to[c[from[i].key >> shift & 0xff]++] = from[i];
        }
        struct order_place *swap = from;

        from = to;
        to = swap;
    }
    if (screens == 0 || screens == count) {
        return from;
    }
    for (uint32_t i = 0, rest = 0, last = count - screens; i < count; i++) {
        to[from[i].item & screen ? last++ : rest++] = from[i];
    }
    return to;
}
