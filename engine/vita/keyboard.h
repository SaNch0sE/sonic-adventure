#ifndef VITA_KEYBOARD_H
#define VITA_KEYBOARD_H

#include <stddef.h>

/* the system's keyboard, for a name (saves.h's sa1_name_ask and sa1_name_poll). its languages are English and the port's
 * (language.h): it has no Ukrainian, and the panel's font not every letter of the others */
int keyboard_ask(const char *title, const char *now);
int keyboard_poll(char *name, size_t size);
/* after a picture's last drawing, before its swap: the system draws the keyboard over it, where it is open */
void keyboard_draw(void);

#endif
