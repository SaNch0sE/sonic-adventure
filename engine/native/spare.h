/* a thread of the port's own, on time the game leaves spare: on the Vita
 * the game's own core, below the game's priority; on a PC any core. engine/native/spare.c is
 * the PC's, engine/vita/spare.c the Vita's */
#ifndef NATIVE_SPARE_H
#define NATIVE_SPARE_H

/* run run(arg) on a thread of its own. null where none starts */
void *native_spare_start(const char *name, void (*run)(void *), void *arg);
/* wait for thread's run to return, and let it go */
void native_spare_join(void *thread);
/* give the core up for at least us microseconds */
void native_nap_us(unsigned int us);

#endif
