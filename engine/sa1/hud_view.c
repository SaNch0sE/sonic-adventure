/* what a picture has over it: taken on the game's thread as the picture is
 * handed on, so that the drawing never reads what a step is changing */
#include "hud_view.h"

#include <ninja.h>
#include <string.h>

#include "event/play.h"
#include "main.h"

/* in an area's play. a scene, a menu and a movie have nothing over them */
static int in_play(void)
{
    return (game_mode == GAME_MODE_ACTION || game_mode == GAME_MODE_FIELD ||
            game_mode == GAME_MODE_TRIAL) && !event_in_control();
}

void hud_view_take(struct hud_view *out)
{
    const int play = in_play();
    uint32_t count;
    const uint8_t *picture = vmu_picture(&count);

    if (!play) {
        chao_stats_clear(); /* a garden may be gone, and its Chao with it */
    }
    out->stats = play && port_hud.stats && chao_stats_now(&out->chao);
    /* the screen is beside the numbers too. the game draws it from its next
     * update on, blank at first */
    out->vmu = play && (port_hud.vmu || out->stats);
    port_vmu_shown = out->vmu;
    if (out->vmu) {
        out->color = port_hud.color;
        out->count = count;
        memcpy(out->picture, picture, sizeof out->picture);
    }
}
