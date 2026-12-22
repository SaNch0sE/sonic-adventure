/* the settings panel's Debug tab (panel.h), for development builds alone: a
 * spot of the first player's to keep and go back to, across deaths and runs,
 * and a log of where it is. a fall out of the stage logs the 5 seconds before
 * it, with the pad, so that the fall can be found and made again */
#ifndef SA1_DEBUG_H
#define SA1_DEBUG_H

enum debug_row { DEBUG_SAVE, DEBUG_BACK, DEBUG_PLACE, DEBUG_LOG, DEBUG_ROWS };

/* 1 once a host has opened the tab, and 0 in a release */
extern int sa1_debug_on;
/* turn the tab on. file, which must last, keeps the spot */
void sa1_debug_open(const char *file);
/* a vsync of the game's, for the log */
void sa1_debug_vsync(void);
/* the panel's: a row as it stands, Cross on it (1 closes the panel), and
 * Left or Right on it */
void sa1_debug_row(int row, const char **label, const char **value);
int sa1_debug_do(int row);
void sa1_debug_change(int row);
/* player.c's fall calls it (engine/tools/marks.py) */
void sa1_debug_fell(int player);

#endif
