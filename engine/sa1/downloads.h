/* the player's downloads: the files of the folder dlc beside the card, of which the chosen are lent to the game
 * (native.h's native_lent). a download is a .VMS and the .VMI of the same name. the game takes one event at a time and any
 * number of menu voices, of which it picks one each time. it looks for an event as each act starts, and for the voices as a
 * save file is chosen */
#ifndef SA1_DOWNLOADS_H
#define SA1_DOWNLOADS_H

#include <stdint.h>

#define DOWNLOAD_EVENTS 48
/* the menus' voice: none of the downloads', one of the eight who speak, or another each time */
#define DOWNLOAD_VOICES 10
#define DOWNLOAD_VOICE_OFF 0
#define DOWNLOAD_VOICE_RANDOM 9
#define DOWNLOAD_NAME 64

struct downloads_choice {
    char event[DOWNLOAD_NAME]; /* its file's name without .VMS, or "off" */
    int voice;
};
struct download_event {
    char file[DOWNLOAD_NAME]; /* without .VMS */
    char path[DOWNLOAD_NAME]; /* as it lies there */
    char label[DOWNLOAD_NAME]; /* the port's name for it, or the file's */
    char name[13]; /* as the card has it */
    int number;
    uint32_t sum; /* over its bytes: one that is there twice shows once */
    uint8_t players; /* download_file.h's */
};
struct downloads {
    int events;
    struct download_event event[DOWNLOAD_EVENTS];
    uint32_t voices; /* a bit for each choice there is: those whose files are there, and random with two of them */
    char trouble[160]; /* a file that can't be used, and why, or empty */
};

/* what the settings file and the panel chose */
extern struct downloads_choice port_downloads;
extern void (*sa1_downloads_changed)(const struct downloads_choice *choice);
void downloads_defaults(struct downloads_choice *choice);
const char *download_voice_key(int voice);
const char *download_voice_label(int voice);

/* look through the folder */
const struct downloads *downloads_look(void);
/* where the choice stands in the list, or -1: off, or no such file */
int downloads_event_at(const struct downloads *list, const struct downloads_choice *choice);
/* the voice the choice gives with these files: off where its own isn't there */
int downloads_voice_of(const struct downloads *list, const struct downloads_choice *choice);
/* lend the game what the choice names, and no more what it had. a file that isn't there or is wrong is left out */
void downloads_use(const struct downloads_choice *choice);

#endif
