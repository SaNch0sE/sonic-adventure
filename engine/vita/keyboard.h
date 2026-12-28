#ifndef VITA_KEYBOARD_H
#define VITA_KEYBOARD_H

#include <stddef.h>

/* The French system keyboard edits UTF-8 backup names. */
int keyboard_ask(const char *title, const char *now);
int keyboard_poll(char *name, size_t size);
/* after a picture's last drawing, before its swap: the system draws the keyboard over it, where it is open */
void keyboard_draw(void);

#endif
