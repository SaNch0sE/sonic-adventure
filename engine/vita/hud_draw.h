/* the panels over the game on the Vita's screen (hud_draw.c) */
#ifndef VITA_HUD_DRAW_H
#define VITA_HUD_DRAW_H

#include "../sa1/hud_view.h"

/* lay view over the picture, width pixels wide in the screen's middle, inside a drawing of vita2d's. room gives this
 * picture's own memory, which the GPU may read until it is done, or null. returns 0 where there is no memory */
int hud_view_draw(const struct hud_view *view, float width, void *(*room)(uint32_t bytes));

#endif
