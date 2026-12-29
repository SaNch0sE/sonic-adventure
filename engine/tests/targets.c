/* the list of E-102's targets, src/object/target.c, on a host with a game of
 * the test's own. a target enters the list where it starts, and stays until
 * target_reset. his part of Hot Shelter has 70, and the original's list has
 * room for 64. the test starts as many as an act can place, shoots them down
 * three by three and asks after each id. engine-test runs this, and
 * tests/test_targets.py builds it again for make test. it links with names
 * left unresolved: those of what a target does once started, which no check
 * runs. it returns 0, or prints the line of the first check that fails and
 * returns 1 */
#include <stdio.h>

#define main game_main
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Weverything"
#include "object/placement.h"
#include "object/target.c"
#pragma clang diagnostic pop
#undef main

static struct task tasks[PLACEMENT_COUNT];
static struct task_work works[PLACEMENT_COUNT];

void collision_init(struct task *task, const struct collision_shape *shapes,
                    Uint8 kind, int unused, Uint8 count)
{
    (void)task, (void)shapes, (void)kind, (void)unused, (void)count;
}
void *heap_calloc(int count, int size)
{
    (void)count, (void)size;
    return NULL;
}
struct task *task_create_child(Uint16 flags, void (*step)(struct task *task),
                               struct task *parent)
{
    (void)flags, (void)step, (void)parent;
    return NULL;
}

#define CHECK(c)                                                               \
    do {                                                                       \
        if (!(c)) {                                                            \
            printf("targets: line %d, %d targets: %s\n", __LINE__, count, #c); \
            return 1;                                                          \
        }                                                                      \
    } while (0)

/* count targets, three to an id */
static int check(int count)
{
    target_reset();
    for (int i = 0; i < count; i++) {
        tasks[i].work = &works[i];
        works[i].flags = 0;
        works[i].scl.x = (Float)(i / 3);
        target_start(&tasks[i]);
    }
    for (int i = 0; i < count; i++) {
        CHECK(!target_cleared(i / 3));
        works[i].flags |= TARGET_DOWN;
    }
    for (int i = 0; i < count; i++) {
        CHECK(target_cleared(i / 3));
    }
    CHECK(!target_cleared(count));
    target_reset();
    CHECK(!target_cleared(0));
    return 0;
}

int main(void)
{
    return check(64) || check(70) || check(PLACEMENT_COUNT);
}
