/* an event file as the game's download.c reads it, checked and made ready for this machine (download_file.c) */
#ifndef SA1_DOWNLOAD_FILE_H
#define SA1_DOWNLOAD_FILE_H

#include <stdint.h>

#define DOWNLOAD_BLOCK 512
#define DOWNLOAD_MOST (200 * DOWNLOAD_BLOCK) /* a card's worth */
/* who an event is for */
#define DOWNLOAD_PLAYERS 6
struct download_about {
    char title[33]; /* the file's own, as bytes */
    uint8_t players; /* a bit each: Sonic, Tails, Knuckles, E-102, Amy, Big */
};
/* check the whole of an event file, and make of it the one this machine's game takes, for the caller to free: its model
 * says where it lies in the Dreamcast's memory, by addresses that only that has.
 * NULL, or what is wrong, in English for tr() */
const char *download_make(const uint8_t *file, uint32_t length, struct download_about *about, uint8_t **ready,
                          uint32_t *ready_length);

#endif
