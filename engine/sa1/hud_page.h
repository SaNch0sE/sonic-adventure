/* the panels shown over the game, as pictures that a host lays on the screen */
#ifndef SA1_HUD_PAGE_H
#define SA1_HUD_PAGE_H

#include <stdint.h>

#include "chao_stats.h"

/* each is as wide as a 4:3 picture's bar on the Vita's screen, less a margin */
#define HUD_PAGE_W 112
#define HUD_PAGE_H 184
#define HUD_PAGE_GAP 4 /* the least between a label and its number */
/* a Chao's name and skills, and its like for each character. a pixel is
 * 0xAABBGGRR, not multiplied by its alpha. each letter has a dark edge, so that
 * it reads on any picture */
void hud_page_skills(const struct chao_stats *s, uint32_t page[HUD_PAGE_H][HUD_PAGE_W]);
void hud_page_likes(const struct chao_stats *s, uint32_t page[HUD_PAGE_H][HUD_PAGE_W]);
/* a button and what it does, on two lines at the page's top, in the middle */
void hud_page_button(const char *button, const char *does, uint32_t page[HUD_PAGE_H][HUD_PAGE_W]);
/* a text's letters alone, in the middle of the page's top: how much of each pixel they cover */
void hud_text_cover(int size, const char *text, uint8_t cover[HUD_PAGE_H][HUD_PAGE_W]);
/* how wide a text is at a size, 0 the small and 1 the large */
int hud_text_width(int size, const char *text);

#endif
