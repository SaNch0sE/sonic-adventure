/* what a picture has over it: taken on the game's thread as the picture is
 * handed on, so that the drawing never reads what a step is changing */
#include "hud_view.h"

#include <ninja.h>
#include <string.h>

#include "event/play.h"
#include "main.h"
#include "panel.h"

static struct hud_view last; /* of play, for hud_view_held */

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
    out->choice = port_hud;
    out->count = count;
    memcpy(out->picture, picture, sizeof out->picture);
    if (sa1_panel_opening()) {
        out->stats = out->vmu = 0; /* the panel puts them on the frozen picture itself */
    } else {
        last = *out;
    }
}

/* the letters VMU in a frame, a bit a pixel, for a screen the game has drawn nothing on */
static void sample(uint8_t out[VMU_BYTES])
{
    static const char *const rows[] = {"#...#.#...#.#...#", "#...#.##.##.#...#", "#...#.#.#.#.#...#", "#...#.#...#.#...#",
                                       "#...#.#...#.#...#", ".#.#..#...#.#...#", "..#...#...#..###."};

    memset(out, 0, VMU_BYTES);
    for (int y = 0; y < VMU_H; y++) {
        for (int x = 0; x < VMU_W; x++) {
            const int row = (y - 9) / 2, column = (x - 7) / 2;
            const int letter = y >= 9 && row < 7 && x >= 7 && column < 17 && rows[row][column] == '#';
            const int edge = ((x == 2 || x == VMU_W - 3) && y >= 2 && y < VMU_H - 2) ||
                             ((y == 2 || y == VMU_H - 3) && x >= 2 && x < VMU_W - 2);

            if (letter || edge) {
                out[(y * VMU_W + x) / 8] |= (uint8_t)(0x80 >> x % 8);
            }
        }
    }
}

void hud_view_held(struct hud_view *out, const struct hud_choice *choice, int always)
{
    static const uint8_t blank[VMU_BYTES];

    *out = last;
    out->choice = *choice;
    out->stats = last.stats && choice->stats;
    out->vmu = always || choice->vmu || out->stats;
    if (!memcmp(out->picture, blank, sizeof blank)) {
        sample(out->picture);
        out->count = ~0U;
    }
}
