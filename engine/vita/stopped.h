#ifndef VITA_STOPPED_H
#define VITA_STOPPED_H
#include <stddef.h>
/* what stopped a game that had begun, told by the app's next start: a crashed game's memory and graphics are no place
 * to show a message from. the words wait in a file, so where the app can't start itself again, the player's own next
 * start tells them */
void stopped_keep(const char *path, const char *words);
/* the kept words, which are then forgotten. it gives 0 where there are none */
int stopped_take(const char *path, char *words, size_t size);
#endif
