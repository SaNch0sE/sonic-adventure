/* what is shown over the game, and the VMU's colors (vmu.h) */
#include "vmu.h"

#include "words.h"

struct hud_choice port_hud = {.stats = 1};
void (*sa1_hud_changed)(const struct hud_choice *h);

void hud_defaults(struct hud_choice *h)
{
    *h = (struct hud_choice){.vmu = 0, .color = VMU_LCD, .stats = 1};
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

void vmu_paint(const uint8_t *from, int color, unsigned paper, uint32_t out[VMU_W * VMU_H])
{
    const struct vmu_pair pair = vmu_pair_of(color);
    const uint32_t off = (texel(pair.off) & 0xffffffU) | paper << 24, lit = texel(pair.lit);

    for (int i = 0; i < VMU_W * VMU_H; i++) {
        out[i] = from[i / 8] >> (7 - i % 8) & 1 ? lit : off;
    }
}
