/* the Vita's spare threads: see engine/native/spare.h. they run on the first
 * core, the game's, below the game's priority: the game never waits on one,
 * which takes the time the game waits out its vsyncs. the third core is left
 * to the sound's mixer */
#include <psp2/kernel/threadmgr.h>
#include <stdlib.h>

#include "spare.h"

/* below the game's thread, 0x10000100 (engine/vita/runner.c): a larger number comes later */
#define SPARE_PRIORITY 0x10000110
#define SPARE_STACK 0x10000

struct spare {
    SceUID thread;
    void (*run)(void *);
    void *arg;
};

static int spare_main(SceSize size, void *argp)
{
    struct spare *s = *(struct spare **)argp;

    (void)size;
    s->run(s->arg);
    return 0;
}

void *native_spare_start(const char *name, void (*run)(void *), void *arg)
{
    struct spare *s = malloc(sizeof *s);

    if (!s) {
        return NULL;
    }
    s->run = run;
    s->arg = arg;
    s->thread = sceKernelCreateThread(name, spare_main, SPARE_PRIORITY, SPARE_STACK, 0, SCE_KERNEL_CPU_MASK_USER_0, NULL);
    if (s->thread < 0 || sceKernelStartThread(s->thread, sizeof s, &s) < 0) {
        if (s->thread >= 0) {
            sceKernelDeleteThread(s->thread);
        }
        free(s);
        return NULL;
    }
    return s;
}

void native_spare_join(void *thread)
{
    struct spare *s = thread;

    if (s) {
        sceKernelWaitThreadEnd(s->thread, NULL, NULL);
        sceKernelDeleteThread(s->thread);
        free(s);
    }
}

void native_nap_us(unsigned int us)
{
    sceKernelDelayThread(us);
}
