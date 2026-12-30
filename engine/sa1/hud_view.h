/* what a picture has over it (hud_view.c) */
#ifndef SA1_HUD_VIEW_H
#define SA1_HUD_VIEW_H

#include "chao_stats.h"
#include "vmu.h"

struct hud_view {
    int stats, vmu; /* which of the two show */
    struct chao_stats chao;
    struct hud_choice choice; /* its color, place and visibility */
    uint32_t count; /* vmu_picture's */
    uint8_t picture[VMU_BYTES];
};
/* fill out for the picture that ends now, and ask the game for the VMU's
 * screen where it shows */
void hud_view_take(struct hud_view *out);
/* what the last picture of play had, under another choice, for the panel over the frozen game. the VMU's screen shows
 * where the choice has it, or where always is 1, with a picture of its own if the game has drawn none */
void hud_view_held(struct hud_view *out, const struct hud_choice *choice, int always);

#endif
