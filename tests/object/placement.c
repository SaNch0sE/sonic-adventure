/* an act change keeps a held placement whole, whether or not it moves. a
 * restart then finds an entry in each active placement */
#include <assert.h>

#include "../../src/object/placement.c"

static struct set_entry entries[3];
static struct task tasks[3];

static void change_with_held(int held)
{
    int i;

    placement_count = 3;
    for (i = 0; i < 3; i++) {
        placements[i].flags = PLACEMENT_ACTIVE | PLACEMENT_LIVE;
        placements[i].entry = &entries[i];
        placements[i].task = &tasks[i];
        tasks[i].placement = &placements[i];
    }
    placements[held].flags |= PLACEMENT_HELD;
    release_placements();
    compact_placements();
    assert(placement_count == 1);
    assert(placements[0].entry == &entries[held]);
    assert(placements[0].task == &tasks[held]);
    assert(tasks[held].placement == &placements[0]);
    assert(placements[0].flags == (Sint16)(PLACEMENT_ACTIVE | PLACEMENT_LIVE));
    assert(placements[1].entry == NULL && placements[1].flags == 0);
    assert(placements[2].entry == NULL && placements[2].flags == 0);
}

int main(void)
{
    change_with_held(1);
    change_with_held(0);
    return 0;
}
