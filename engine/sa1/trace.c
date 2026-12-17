/* where play stands, bit for bit, so two hosts' runs can be held together: the first player's place and speed and
 * rand's seed, as the report of each ten seconds gives them */
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include <ninja.h>

#include "player/player.h"
#include "system/task.h"

#include "native.h"

extern uint32_t _rnext;

static uint32_t bits(float value)
{
    uint32_t word;

    memcpy(&word, &value, sizeof word);
    return word;
}

void sa1_trace(FILE *stream)
{
    struct task *task = player_tasks[0];

    fprintf(stream, "sa1: trace %lu", native_vsyncs);
    if (task && task->work) {
        /* a task_work as the SH-4 lays it out, whose pointers are 32 bits,
         * where this source's own on a PC are not */
        const char *work = (const char *)task->work;
        uint32_t turned;
        float at[3];

        memcpy(&turned, work + 24, sizeof turned);
        memcpy(at, work + 32, sizeof at);
        fprintf(stream, " place %08x %08x %08x (%.2f %.2f %.2f) turned %x",
                (unsigned)bits(at[0]), (unsigned)bits(at[1]),
                (unsigned)bits(at[2]), (double)at[0], (double)at[1],
                (double)at[2], (unsigned)turned & 0xffff);
    }
    fprintf(stream, " seed %08x\n", (unsigned)_rnext);
}
