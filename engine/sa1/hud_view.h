/* what a picture has over it (hud_view.c) */
#ifndef SA1_HUD_VIEW_H
#define SA1_HUD_VIEW_H

#include "chao_stats.h"
#include "vmu.h"

struct hud_view {
    int stats, vmu; /* which of the two show */
    struct chao_stats chao;
    int color;
    uint32_t count; /* vmu_picture's */
    uint8_t picture[VMU_BYTES];
};
/* fill out for the picture that ends now, and ask the game for the VMU's
 * screen where it shows */
void hud_view_take(struct hud_view *out);

#endif
