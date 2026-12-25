/* the settings panel's Saves tab: the player's backups of the memory card
 * (native.h's native_backup), to make, use, name and delete. the panel calls
 * saves_step once a vsync while the tab shows. a use ends the run: the game's
 * memory holds the other card's progress */
#ifndef SAVES_H
#define SAVES_H

#include <stddef.h>
#include <stdint.h>

#define SAVES_ROWS 8

/* the buttons pressed since the last step */
enum { SAVES_UP = 1, SAVES_DOWN = 2, SAVES_USE = 4, SAVES_NAME = 8, SAVES_DELETE = 16, SAVES_BACK = 32 };

enum saves_act {
    SAVES_IDLE, /* the panel's own buttons work */
    SAVES_BUSY, /* a question, the keyboard or a switch has them all */
    SAVES_RESTART /* the card is another now: end the run and start again */
};

struct saves_row {
    const char *name;
    char date[16], time[8]; /* empty for the row that makes a backup */
    int damaged;
};

struct saves_view {
    int rows, cursor; /* of those in sight */
    int above, below; /* 1 where the list goes on */
    struct saves_row row[SAVES_ROWS];
    const char *detail; /* the line under the list */
    const char *ask, *ask_hint; /* a question over it all, or null */
    const char *hint;
};

/* what one of a card's three saves holds */
struct saves_slot {
    int used, emblems, minutes;
};
#define SAVES_SLOTS 3
#define SAVES_FILE 5120 /* the bytes of the game's file of saves */
/* the game's own reading of that file: 0 where it doesn't add up. panel.c's */
extern const char saves_file_name[];
int saves_read(const uint8_t *file, struct saves_slot slot[SAVES_SLOTS]);

/* the host's keyboard: ask opens it on a name, and poll gives 0 while it is
 * open, 1 with the name typed, and -1 where the player left it. null where the
 * host has none, and names then stay */
extern int (*sa1_name_ask)(const char *title, const char *now);
extern int (*sa1_name_poll)(char *name, size_t size);
/* end the run and start the program again. it doesn't return */
extern void (*sa1_restart)(void);

void saves_open(void);
enum saves_act saves_step(uint32_t press);
const struct saves_view *saves_view(void);

#endif
