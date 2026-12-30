/* the VMU by itself: Chao Adventure from the game's memory card, without the game (vmu_play.c) */
#ifndef VITA_VMU_PLAY_H
#define VITA_VMU_PLAY_H
/* 1 where the app was started from the VMU on its LiveArea page. asked once, after sceAppUtilInit */
int vmu_asked(void);
/* play it from the card at path until the player ends it, or for some seconds where that isn't 0. settings, or NULL,
 * is the file its colors come from and go to. it gives 0, or 2 where a change could not be kept */
int vmu_play(const char *card, const char *settings, int seconds);
#endif
