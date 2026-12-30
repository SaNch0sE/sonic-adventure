/* the Vita's own pad as the game's first (pad.c) */
#ifndef VITA_PAD_H
#define VITA_PAD_H

/* the pad's sticks are read, and the game's scans take the pad from now */
void vita_pad_open(void);
/* vmu.h's native_touch (touch.c) */
int vita_touch(int on, int *x, int *y);

#endif
