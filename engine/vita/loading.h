#ifndef VITA_LOADING_H
#define VITA_LOADING_H
/* the screen while the game's data loads: open shows it, progress fills its bar, close blanks the display and
 * frees it, before the picture's renderer starts */
void loading_open(void);
void loading_progress(unsigned done, unsigned total);
void loading_close(void);
#endif
