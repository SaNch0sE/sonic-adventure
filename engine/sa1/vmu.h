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
/* the picture in color, each pixel 0xffBBGGRR, as a texture of the Vita takes
 * it */
void vmu_paint(const uint8_t *picture, int color, uint32_t out[VMU_W * VMU_H]);

#endif
