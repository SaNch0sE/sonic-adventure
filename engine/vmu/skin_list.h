/* the skins there are: the files of a player's folder, and the app's own beneath them (skin_list.c) */
#ifndef VMU_SKIN_LIST_H
#define VMU_SKIN_LIST_H

#include "skin.h"

#define SKIN_NAME 24 /* a file's name without .skin, and a 0 after it: small letters, numbers, - and _ */
#define SKIN_MANY 64
/* own: the folder the app brings, which is only read. player: the one the skins are taken from, made where it is missing.
 * the app's own are copied there, and a later app's take their place while the player has not changed them */
void skins_open(const char *own, const char *player);
/* the name after this one (way 1) or before it (-1), of those with a body for the way the Vita is held or that are wrong.
 * "off" lies between the last and the first */
void skins_step(const char *name, int upright, int way, char to[SKIN_NAME]);
/* the skin of that name, or NULL: for "off", and where its file is missing or wrong, which trouble then tells. both stay
 * until the next call. it reads the file again only where that has changed */
const struct skin *skins_get(const char *name, int upright, const char **trouble);
/* 1 where the file of the last skins_get is another than it was then */
int skins_changed(void);

#endif
