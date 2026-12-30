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
/* the bodies around the screen of the VMU by itself (engine/vmu/skins.c has their shapes, upright and sideways) */
enum vmu_skin { VMU_SKIN_OFF, VMU_SKIN_VMU, VMU_SKIN_GRAY, VMU_SKIN_VIOLET, VMU_SKIN_DARK, VMU_SKINS };
const char *vmu_skin_key(int skin); /* the settings file's name */
/* what the player has shown over the game: the VMU's screen in every area, its
 * color, and the numbers of a Chao in the gardens, the screen beside them */
struct hud_choice {
    int16_t vmu, color, stats;
    int16_t visible; /* in percent, or 0: as the place it lies in has it */
    int16_t upright, skin, side_skin; /* the VMU by itself: held upright, and its enum vmu_skin then and sideways */
    int16_t zoom, x, y; /* the screen's pixels to one of its own, and its middle on the Vita's screen. zoom 0: its own place */
};
#define VMU_VISIBLE_LEAST 10
#define VMU_ZOOM_LEAST 1
#define VMU_ZOOM_MOST 10
/* where the screen lies over a game's picture that is so wide, in the middle of the Vita's 960 by 544: beside a 4:3
 * picture in its bar, and over a wider one's right side, where the player put it nowhere else */
struct vmu_place {
    int x, y, zoom; /* its left top corner */
};
struct vmu_place vmu_place_of(const struct hud_choice *h, int picture_width);
int vmu_visible_of(const struct hud_choice *h, int picture_width);
/* a step of the visibility, up or down by 10 */
void vmu_visible_step(struct hud_choice *h, int picture_width, int step);
/* put it with its middle at x, y, as near as it lies whole on the screen, and at another size where bigger isn't 0 */
void vmu_put(struct hud_choice *h, int picture_width, int x, int y, int bigger);
extern struct hud_choice port_hud;
/* the panel closed on another choice, now in port_hud: a host saves it */
extern void (*sa1_hud_changed)(const struct hud_choice *h);
/* a host's finger on its screen, in 960 by 544: 1 while it is there. null where there is none. on asks it to watch */
extern int (*native_touch)(int on, int *x, int *y);
void hud_defaults(struct hud_choice *h);
/* the picture in color, each pixel 0xAABBGGRR, as a texture of the Vita takes
 * it, as solid as visible percent. what is lit stays easier to see than the rest */
void vmu_paint(const uint8_t *picture, int color, int visible, uint32_t out[VMU_W * VMU_H]);

#endif
