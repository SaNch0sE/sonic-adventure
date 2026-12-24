#ifndef VITA_DISC_H
#define VITA_DISC_H
#include <stddef.h>
#include <stdio.h>
/* the disc a played game reads, looked for and checked before the game starts */
enum disc_found {
    DISC_READY,
    DISC_NO_FOLDER, /* no folder */
    DISC_NO_GDI,    /* no .gdi in it */
    DISC_BAD_GDI,   /* a .gdi with no row for the data track at sector 45000 */
    DISC_NO_TRACK,  /* no file of the name the .gdi gives that track */
    DISC_CUT,       /* the track ends before the disc's volume does */
    DISC_UNREADABLE, /* no Dreamcast disc's volume in the track's raw sectors */
    DISC_OTHER      /* another game, or another version of this one */
};
/* looks in folder. track gets the data track's path. name gets what a message can name: the .gdi, the track's file, or
 * the product and version of another disc; it is empty where there is nothing to name */
enum disc_found disc_find(const char *folder, char *track, size_t track_size, char *name, size_t name_size);
/* a message for the player on what was found, for any but DISC_READY */
void disc_tell(enum disc_found found, const char *name, char *words, size_t size);
/* for the log: each file in folder with its size, and each track of its .gdi files, with what is wrong with it. it goes
 * by names and sizes alone, and reads no track */
void disc_list(const char *folder, FILE *to);
#endif
