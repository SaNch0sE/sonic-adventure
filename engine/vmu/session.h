/* Chao Adventure played from the memory card, as a VMU taken out of the pad
 * plays it (session.c) */
#ifndef VMU_SESSION_H
#define VMU_SESSION_H

#include <stdint.h>

#define SESSION_CARD (256 * 512)

enum session_found {
    SESSION_READY,
    SESSION_NO_GAME, /* no Chao was ever put on this card */
    SESSION_NO_CHAO, /* the minigame, with no Chao in it, or an egg alone */
    SESSION_NO_MEMORY
};
/* what a card holds for the VMU */
enum session_found session_look(const uint8_t *card);
/* keep a whole card: 1 where it is stored. a refused one is offered again */
typedef int session_store(const uint8_t *card);
/* start the minigame on a copy of card. it gives what session_look does */
enum session_found session_open(const uint8_t *card, session_store *store);
/* the VMU's clock, which the player's own sets */
void session_clock(int year, int month, int day, int hour, int minute, int second);
/* the buttons held, VMU_BTN_* of vmu_core.h, and the time that passed. it
 * gives 0 once the minigame has ended itself */
int session_run(unsigned buttons, uint32_t microseconds);
/* the screen as the game hands it over: 48x32, a bit a pixel, the left one highest */
void session_picture(uint8_t out[192]);
/* the beep's length of a wave in microseconds, or 0 for silence */
unsigned session_tone(void);
/* keep the card as it would be if the player left now: 1 where nothing is left unkept. a run does this by itself, twice
 * a minute and half a second after a change of the minigame's own. ask it before session_close, which keeps nothing */
int session_save(void);
void session_close(void);

#endif
