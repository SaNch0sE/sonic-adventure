/* the VMU's screen (engine/sa1/vmu.c): when the game may write to it, what a
 * host gets, and its colors. it returns 0, or 1 with each failed line */
#include <stdio.h>
#include <string.h>

#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Weverything"
#include "../sa1/vmu.c"
#include "../sa1/hud.c"
#pragma clang diagnostic pop

static int failures;
#define CHECK(c) ((c) ? (void)0 : (void)(failures++, printf("vmu: line %d: %s\n", __LINE__, #c)))

int main(void)
{
    static uint32_t out[VMU_W * VMU_H];
    uint8_t given[VMU_BYTES] = {0x80}, blank[VMU_BYTES] = {0};
    uint32_t before, after;

    /* no screen while nothing shows it, and only in the first pad's first socket */
    CHECK(!pdVmsLcdIsReady(PDD_PORT_A1));
    port_vmu_shown = 1;
    CHECK(pdVmsLcdIsReady(PDD_PORT_A1) == 1 && !pdVmsLcdIsReady(PDD_PORT_B1) && !pdVmsLcdIsReady(PDD_PORT_A2));
    CHECK(pdLcdGetDirection(PDD_PORT_A1) == PDD_LCD_DIRECTION_NORMAL);
    /* the last picture written is the host's */
    CHECK(!memcmp(vmu_picture(&before), blank, sizeof blank));
    given[VMU_BYTES - 1] = 1;
    CHECK(pdVmsLcdWrite1(PDD_PORT_B1, given) == PDD_LCDERR_NO_LCD && !memcmp(vmu_picture(NULL), blank, sizeof blank));
    CHECK(pdVmsLcdWrite1(PDD_PORT_A1, given) == PDD_LCDERR_OK);
    CHECK(!memcmp(vmu_picture(&after), given, sizeof given) && after == before + 1);
    /* the first pixel is the first byte's highest bit, the last the last byte's lowest */
    vmu_paint(given, VMU_NIGHT, 100, out);
    CHECK(out[0] == 0xff00deffU && out[1] == 0xff848400U && out[VMU_W * VMU_H - 1] == 0xff00deffU);
    vmu_paint(given, VMU_MONO, 60, out);
    CHECK(out[0] == 0xff000000U && out[1] == 0x99ffffffU);
    vmu_paint(given, VMU_MONO, 10, out);
    CHECK(out[0] == 0x7f000000U && out[1] == 0x19ffffffU);
    /* its own places: beside a 4:3 picture, and over a whole one's right side, half clear */
    {
        struct hud_choice h;
        struct vmu_place at;

        hud_defaults(&h);
        at = vmu_place_of(&h, 726);
        CHECK(at.zoom == 2 && at.x >= 843 && at.x + VMU_W * 2 <= 960 && vmu_visible_of(&h, 726) == 100);
        at = vmu_place_of(&h, 960);
        CHECK(at.zoom == 3 && at.x == 796 && at.y == 120 && vmu_visible_of(&h, 960) == 60);
        /* the visibility goes from what is seen, by tens, and never to nothing */
        vmu_visible_step(&h, 960, 1);
        CHECK(h.visible == 70);
        for (int i = 0; i < 12; i++) {
            vmu_visible_step(&h, 960, -1);
        }
        CHECK(h.visible == VMU_VISIBLE_LEAST);
        /* the player's place, whole on the screen at each size and from each corner */
        for (int zoom = 0; zoom < 12; zoom++) {
            for (int corner = 0; corner < 4; corner++) {
                vmu_put(&h, 960, corner & 1 ? 2000 : -50, corner & 2 ? 2000 : -50, corner == 0);
                at = vmu_place_of(&h, 960);
                CHECK(at.x >= 0 && at.y >= 0 && at.x + VMU_W * at.zoom <= 960 && at.y + VMU_H * at.zoom <= 544);
            }
        }
        CHECK(h.zoom == VMU_ZOOM_MOST);
        for (int i = 0; i < 12; i++) {
            vmu_put(&h, 960, h.x, h.y, -1);
        }
        CHECK(h.zoom == VMU_ZOOM_LEAST);
        vmu_put(&h, 960, 300, 200, 3);
        at = vmu_place_of(&h, 960);
        CHECK(h.zoom == 4 && at.x == 300 - VMU_W * 2 && at.y == 200 - VMU_H * 2);
    }
    /* each has a name of its own, and an unknown one is the screen's */
    for (int i = 0; i < VMU_COLORS; i++) {
        CHECK(vmu_color_key(i)[0] && vmu_color_label(i)[0] && vmu_pair_of(i).off != vmu_pair_of(i).lit);
        for (int k = 0; k < i; k++) {
            CHECK(strcmp(vmu_color_key(i), vmu_color_key(k)) != 0);
        }
    }
    CHECK(!strcmp(vmu_color_key(-1), "lcd") && !strcmp(vmu_color_key(VMU_COLORS), "lcd"));
    if (!failures) {
        printf("vmu: ok\n");
    }
    return failures != 0;
}
