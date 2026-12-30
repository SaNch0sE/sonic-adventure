/* what is shown over the game, and the VMU's colors (vmu.h) */
#include "vmu.h"

#include "words.h"

struct hud_choice port_hud = {.vmu = 1, .stats = 1, .skin = VMU_SKIN_VMU};
void (*sa1_hud_changed)(const struct hud_choice *h);
int (*native_touch)(int on, int *x, int *y);

void hud_defaults(struct hud_choice *h)
{
    *h = (struct hud_choice){.vmu = 1, .color = VMU_LCD, .stats = 1, .skin = VMU_SKIN_VMU};
}

static const struct {
    struct vmu_pair pair;
    const char *key, *label;
} colors[VMU_COLORS] = {
    [VMU_LCD] = {{0xa7b49a, 0x26302e}, "lcd", TR("Original")},
    [VMU_MONO] = {{0xffffff, 0x000000}, "mono", TR("Black and white")},
    [VMU_BROWN] = {{0xffad63, 0x843100}, "brown", TR("Brown")},
    [VMU_RED] = {{0xff8484, 0x943a3a}, "red", TR("Red")},
    [VMU_BLUE] = {{0x63a5ff, 0x0000ff}, "blue", TR("Blue")},
    [VMU_GREEN] = {{0x7bff31, 0x0063c5}, "green", TR("Green")},
    [VMU_PASTEL] = {{0xffffa5, 0x9494ff}, "pastel", TR("Pastel")},
    [VMU_NIGHT] = {{0x008484, 0xffde00}, "night", TR("Night")},
};

const char *vmu_skin_key(int skin)
{
    static const char *const keys[VMU_SKINS] = {
        [VMU_SKIN_OFF] = "off", [VMU_SKIN_VMU] = "vmu", [VMU_SKIN_GRAY] = "gray", [VMU_SKIN_VIOLET] = "violet",
        [VMU_SKIN_DARK] = "dark"};

    return keys[skin > 0 && skin < VMU_SKINS ? skin : VMU_SKIN_OFF];
}

static int known(int color)
{
    return color >= 0 && color < VMU_COLORS ? color : VMU_LCD;
}

struct vmu_pair vmu_pair_of(int color)
{
    return colors[known(color)].pair;
}

const char *vmu_color_key(int color)
{
    return colors[known(color)].key;
}

const char *vmu_color_label(int color)
{
    return colors[known(color)].label;
}

static uint32_t texel(uint32_t rgb)
{
    return 0xff000000U | (rgb & 0xff) << 16 | (rgb & 0xff00) | rgb >> 16;
}

#define SCREEN_W 960
#define SCREEN_H 544
#define BAR_LEAST 100 /* a bar this wide has the screen in it */
#define BAR_VISIBLE 100
#define OVER_VISIBLE 60

static int bar_of(int picture_width)
{
    return (SCREEN_W - picture_width) / 2;
}

static int within(int value, int least, int most)
{
    return value < least ? least : value > most ? most : value;
}

struct vmu_place vmu_place_of(const struct hud_choice *h, int picture_width)
{
    const int bar = bar_of(picture_width);
    struct vmu_place at;

    if (h->zoom <= 0) {
        if (bar >= BAR_LEAST) {
            return (struct vmu_place){SCREEN_W - (bar + VMU_W * 2) / 2, 150, 2};
        }
        return (struct vmu_place){SCREEN_W - 20 - VMU_W * 3, 120, 3};
    }
    at.zoom = within(h->zoom, VMU_ZOOM_LEAST, VMU_ZOOM_MOST);
    at.x = within(h->x - VMU_W * at.zoom / 2, 0, SCREEN_W - VMU_W * at.zoom);
    at.y = within(h->y - VMU_H * at.zoom / 2, 0, SCREEN_H - VMU_H * at.zoom);
    return at;
}

int vmu_visible_of(const struct hud_choice *h, int picture_width)
{
    if (h->visible) {
        return within(h->visible, VMU_VISIBLE_LEAST, 100);
    }
    return h->zoom <= 0 && bar_of(picture_width) >= BAR_LEAST ? BAR_VISIBLE : OVER_VISIBLE;
}

void vmu_visible_step(struct hud_choice *h, int picture_width, int step)
{
    h->visible = (int16_t)within(vmu_visible_of(h, picture_width) + 10 * step, VMU_VISIBLE_LEAST, 100);
}

void vmu_put(struct hud_choice *h, int picture_width, int x, int y, int bigger)
{
    const int zoom = within(vmu_place_of(h, picture_width).zoom + bigger, VMU_ZOOM_LEAST, VMU_ZOOM_MOST);

    h->zoom = (int16_t)zoom;
    h->x = (int16_t)within(x, VMU_W * zoom / 2, SCREEN_W - VMU_W * zoom / 2);
    h->y = (int16_t)within(y, VMU_H * zoom / 2, SCREEN_H - VMU_H * zoom / 2);
}

void vmu_paint(const uint8_t *from, int color, int visible, uint32_t out[VMU_W * VMU_H])
{
    const struct vmu_pair pair = vmu_pair_of(color);
    const uint32_t paper = (uint32_t)visible * 255 / 100, ink = paper + 102 < 255 ? paper + 102 : 255;
    const uint32_t off = (texel(pair.off) & 0xffffffU) | paper << 24, lit = (texel(pair.lit) & 0xffffffU) | ink << 24;

    for (int i = 0; i < VMU_W * VMU_H; i++) {
        out[i] = from[i / 8] >> (7 - i % 8) & 1 ? lit : off;
    }
}
