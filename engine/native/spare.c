/* the PC's spare threads: see spare.h */
#include <pthread.h>
#include <stdlib.h>
#include <time.h>

#include "spare.h"

struct spare {
    pthread_t thread;
    void (*run)(void *);
    void *arg;
};

static void *spare_main(void *spare)
{
    struct spare *s = spare;

    s->run(s->arg);
    return NULL;
}

void *native_spare_start(const char *name, void (*run)(void *), void *arg)
{
    struct spare *s = malloc(sizeof *s);

    (void)name;
    if (!s) {
        return NULL;
    }
    s->run = run;
    s->arg = arg;
    if (pthread_create(&s->thread, NULL, spare_main, s) != 0) {
        free(s);
        return NULL;
    }
    return s;
}

void native_spare_join(void *thread)
{
    struct spare *s = thread;

    if (s) {
        pthread_join(s->thread, NULL);
        free(s);
    }
}

void native_nap_us(unsigned int us)
{
    struct timespec time = {(time_t)(us / 1000000), (long)(us % 1000000) * 1000};

    nanosleep(&time, NULL);
}
