/* the staff roll's skip, modules/summary/roll_skip.h. the first press of Start
 * shows a prompt, and a second one skips: not in the first half second, and
 * not once the prompt has gone. engine-test runs this. it returns 0, or prints
 * the line of the first check that fails and returns 1 */
#include <stdio.h>

#include <ninja.h>
#include <sg_xpt.h>

#include "summary/roll_skip.h"

#define CHECK(x)                                                               \
    do {                                                                       \
        if (!(x)) {                                                            \
            printf("roll_skip.c:%d: %s\n", __LINE__, #x);                      \
            return 1;                                                          \
        }                                                                      \
    } while (0)

/* steps with Start up. it returns TRUE where one of them skips */
static Bool wait(struct roll_skip *skip, int steps)
{
    Bool skips = FALSE;

    while (steps-- > 0) {
        skips |= roll_skip_step(skip, FALSE);
    }
    return skips;
}

int main(void)
{
    struct roll_skip skip = {0};
    int i;

    /* nothing shows, and nothing skips, until Start */
    CHECK(!wait(&skip, 1000));
    CHECK(roll_skip_prompt(&skip) == 0.0F && roll_skip_cover(&skip) == 0.0F);

    /* the first press shows the prompt alone, for four seconds */
    CHECK(!roll_skip_step(&skip, TRUE));
    CHECK(!wait(&skip, 120));
    CHECK(roll_skip_prompt(&skip) == 1.0F && roll_skip_cover(&skip) == 0.0F);
    CHECK(!wait(&skip, 121));
    CHECK(roll_skip_prompt(&skip) == 0.0F);

    /* once it has gone, a press is a first one again */
    CHECK(!roll_skip_step(&skip, TRUE));
    CHECK(!wait(&skip, 60));
    CHECK(roll_skip_prompt(&skip) == 1.0F && roll_skip_cover(&skip) == 0.0F);
    CHECK(!wait(&skip, 400));

    /* presses within half a second of the first skip nothing */
    for (i = 0; i < 15; i++) {
        CHECK(!roll_skip_step(&skip, TRUE));
        CHECK(!roll_skip_step(&skip, FALSE));
    }
    CHECK(!wait(&skip, 60));
    CHECK(roll_skip_cover(&skip) == 0.0F);

    /* a second press after that darkens the screen over half a second. it
     * skips once, where the screen is black, whatever is pressed meanwhile */
    CHECK(!roll_skip_step(&skip, TRUE));
    for (i = 0; i < 28; i++) {
        CHECK(!roll_skip_step(&skip, i & 1));
        CHECK(roll_skip_cover(&skip) > 0.0F && roll_skip_cover(&skip) < 1.0F);
    }
    CHECK(roll_skip_step(&skip, FALSE));
    CHECK(roll_skip_cover(&skip) == 1.0F);
    return 0;
}
