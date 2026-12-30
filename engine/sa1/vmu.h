/* the VMU's screen: the picture the game draws for the memory card in the
 * first pad (src/vmu/screen.c), kept for a host to show, and its colors */
#ifndef SA1_VMU_H
#define SA1_VMU_H

#include <stdint.h>

#define VMU_W 48
#define VMU_H 32
#define VMU_BYTES (VMU_W * VMU_H / 8)

/* 1 while a host shows the screen. the game draws none for a card that
 * tells it has no screen, and so spends nothing on it */
extern int port_vmu_shown;
/* the picture the game wrote last, a bit to a pixel, the first at the top left
 * in the first byte's highest. count goes up with each. it is blank until
 * the first */
const uint8_t *vmu_picture(uint32_t *count);

/* the colors: the screen's own tint, black on white, and pairs from the
 * palettes a Game Boy Color gives a Game Boy's game */
enum vmu_color {
    VMU_LCD, VMU_MONO, VMU_BROWN, VMU_RED, VMU_BLUE, VMU_GREEN, VMU_PASTEL,
    VMU_NIGHT, VMU_COLORS
};
/* 0xRRGGBB of a pixel that is off and of one that is lit */
struct vmu_pair {
    uint32_t off, lit;
};
struct vmu_pair vmu_pair_of(int color);
const char *vmu_color_key(int color); /* the settings file's name */
const char *vmu_color_label(int color); /* the panel's, in English */
/* what the player has shown over the game: the VMU's screen in every area, its
 * color, and the numbers of a Chao in the gardens, the screen beside them */
struct hud_choice {
    signed char vmu, color, stats;
};
extern struct hud_choice port_hud;
/* the panel closed on another choice, now in port_hud: a host saves it */
extern void (*sa1_hud_changed)(const struct hud_choice *h);
void hud_defaults(struct hud_choice *h);
/* the picture in color, each pixel 0xAABBGGRR, as a texture of the Vita takes
 * it. an unlit pixel's alpha is paper, 255 for a solid screen */
void vmu_paint(const uint8_t *picture, int color, unsigned paper, uint32_t out[VMU_W * VMU_H]);

#endif
