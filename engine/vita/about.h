#ifndef VITA_ABOUT_H
#define VITA_ABOUT_H
/* the release this source makes, or the next one while it is worked on */
#define PORT_VERSION "0.1.8"
/* the log's first lines: the port, the Vita, and the plugins its taiHEN is told to load. they are what a player's log
 * has to say where the game doesn't start */
void about_tell(void);
#endif
