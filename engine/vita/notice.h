#ifndef VITA_NOTICE_H
#define VITA_NOTICE_H
/* a message of the system's own look, up to 511 bytes, until the player closes it: for what stops the game before it
 * starts. it needs neither kubridge nor the shader compiler. it gives 0 where the system shows none */
int notice_show(const char *words);
#endif
