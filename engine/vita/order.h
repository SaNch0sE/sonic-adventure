/* the order the Vita draws its see-through triangles in: farther first, those as far in the order given, and those
 * whose item holds the screen's bit after all the rest. engine/tests/vita_order.c holds it to a merge sort */
#ifndef VITA_ORDER_H
#define VITA_ORDER_H
#include <stdint.h>

struct order_place {
    union {
        float z; /* the depth: the larger, the farther */
        uint32_t key; /* what it is sorted by, once ordered */
    };
    uint32_t item;
};

/* order count places, with other's room as much. it returns whichever of the two then holds them in order,
 * their depths lost */
const struct order_place *order_places(struct order_place *places, struct order_place *other, uint32_t count,
                                       uint32_t screen);
#endif
