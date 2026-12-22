/* engine/vita/pace.h on frames of two vsyncs, as the game's fields run: the game works, then waits out its two
 * vsyncs, as frame.c's frame_wait calls the runner. the Dreamcast's vsync ticks on while the game works, so a frame
 * whose work runs past one vsync but not two still keeps 30 a second */
#include <stdio.h>

#include "pace.h"

/* the time after count frames of work microseconds each, from the first frame's start */
static unsigned long long frames(unsigned long long work, int count, unsigned long *late)
{
    unsigned long long at = 0, due = 0;

    for (int i = 0; i < count; i++) {
        at += work;
        for (int k = 0; k < 2; k++) {
            *late += pace_late(due, at);
            if (due && at < due) {
                at = due;
            }
            due = pace_next(due, at);
        }
    }
    return at;
}

int main(void)
{
    int bad = 0;
    unsigned long late = 0;
    /* the game's frames at the heaviest spot measured, in Mystic Ruins: 19.7 ms of work */
    unsigned long long heavy = frames(19700, 300, &late), each = heavy / 300;

    printf("frames of 19.7 ms: %.3f ms each, %lu vsyncs late\n", (double)each / 1000, late);
    bad += each > 2 * PACE_VSYNC + 100 || late != 0;

    /* light frames wait out both vsyncs */
    late = 0;
    each = frames(5000, 300, &late) / 300;
    printf("frames of 5 ms: %.3f ms each, %lu late\n", (double)each / 1000, late);
    bad += each > 2 * PACE_VSYNC + 100 || each < 2 * PACE_VSYNC - 100 || late != 0;

    /* a frame of 40 ms ran past both of its vsyncs: the next, if light, ends with the beat, as on the Dreamcast,
     * three frames after the first in six vsyncs. the beat starts at the first frame's end */
    {
        unsigned long long at = 0, due = 0, first = 0;

        late = 0;
        for (int i = 0; i < 4; i++) {
            at += i == 2 ? 40000 : 19700;
            for (int k = 0; k < 2; k++) {
                late += pace_late(due, at);
                at = due && at < due ? due : at;
                due = pace_next(due, at);
            }
            first = i == 0 ? at : first;
        }
        printf("a frame of 40 ms among frames of 19.7: three take %.3f ms, %lu late\n", (double)(at - first) / 1000, late);
        bad += at - first > 6 * PACE_VSYNC + 100 || late == 0;
    }

    /* a stall of a third of a second, as a disc read makes, starts the beat afresh: the frames after it do not race */
    {
        unsigned long long at = 0, due = 0, start;

        for (int i = 0; i < 3; i++) {
            at += i == 1 ? 346000 : 5000;
            for (int k = 0; k < 2; k++) {
                at = due && at < due ? due : at;
                due = pace_next(due, at);
            }
        }
        start = at;
        at += 5000;
        for (int k = 0; k < 2; k++) {
            at = due && at < due ? due : at;
            due = pace_next(due, at);
        }
        printf("the frame after a stall: %.3f ms\n", (double)(at - start) / 1000);
        bad += at - start < 2 * PACE_VSYNC - 100;
    }
    /* the count since a vsync, whose next is due at 100000: a vsync is 13034 counts, and late work counts on */
    {
        unsigned at_vsync = pace_past(100000, 100000 - PACE_VSYNC), whole = pace_past(100000, 100000),
                 over = pace_past(100000, 100000 + PACE_VSYNC), none = pace_past(0, 5000);

        printf("counts past a vsync: %u at it, %u a vsync on, %u two on, %u with no beat\n", at_vsync, whole, over, none);
        bad += at_vsync != 0 || whole < 13033 || whole > 13034 || over < 26066 || over > 26068 || none != 0;
    }
    printf("%s\n", bad ? "bad" : "good");
    return bad != 0;
}
