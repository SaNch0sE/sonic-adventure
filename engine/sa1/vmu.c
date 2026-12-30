/* the VMU's screen (vmu.h), in place of Shinobi's calls that write to one */
#include "vmu.h"

#include <ninja.h>
#include <sg_lcd.h>
#include <shinobi.h>
#include <string.h>

#include "words.h"

int port_vmu_shown;
static uint8_t picture[VMU_BYTES];
static uint32_t pictures;

const uint8_t *vmu_picture(uint32_t *count)
{
    if (count) {
        *count = pictures;
    }
    return picture;
}

/* the game asks at every eighth update, so a screen comes and goes with
 * port_vmu_shown. the first pad's first socket alone has one */
Sint32 pdVmsLcdIsReady(Uint32 port)
{
    return port_vmu_shown && port == PDD_PORT_A1;
}

Sint32 pdLcdGetDirection(Uint32 port)
{
    (void)port;
    return PDD_LCD_DIRECTION_NORMAL;
}

Sint32 pdVmsLcdWrite1(Uint32 port, void *data)
{
    if (port != PDD_PORT_A1) {
        return PDD_LCDERR_NO_LCD;
    }
    memcpy(picture, data, sizeof picture);
    pictures++;
    return PDD_LCDERR_OK;
}

static const struct {
    struct vmu_pair pair;
    const char *key, *label;
} colors[VMU_COLORS] = {
    [VMU_LCD] = {{0xa7b49a, 0x26302e}, "lcd", TR("VMU screen")},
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

void vmu_paint(const uint8_t *from, int color, uint32_t out[VMU_W * VMU_H])
{
    const struct vmu_pair pair = vmu_pair_of(color);
    const uint32_t off = texel(pair.off), lit = texel(pair.lit);

    for (int i = 0; i < VMU_W * VMU_H; i++) {
        out[i] = from[i / 8] >> (7 - i % 8) & 1 ? lit : off;
    }
}
