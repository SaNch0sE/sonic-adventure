/* engine/vmu/page.c: every skin's screen and buttons lie on its page and apart, a finger finds each, and the stick and the
 * finger turn as the Vita does */
#include <stdio.h>
#include <string.h>

#include "hud_page.h"
#include "page.h"
#include "skins.h"
#include "vmu.h"
#include "vmu_core.h"
#include "words.h"

static int failed;
#define CHECK(x) ((x) ? (void)0 : (void)(failed = 1, fprintf(stderr, "vmu_page: skin %d, line %d: %s\n", skin, __LINE__, #x)))

/* chao_stats.c needs the game */
const char *chao_stats_skill(int i) { return (void)i, ""; }
const char *chao_stats_player(int i) { return (void)i, ""; }

int main(void)
{
    static uint32_t page[PAGE_H][PAGE_W], other[PAGE_H][PAGE_W];
    int skin = 0, x, y;

    for (skin = 0; skin < VMU_SKINS; skin++) {
        const struct page_screen at = page_screen(skin);
        struct page_spot spot, second;
        unsigned found = 0;

        CHECK((skin_of(skin) != NULL) == (skin != VMU_SKIN_OFF) && vmu_skin_key(skin)[0]);
        for (int k = 0; k < skin; k++) {
            CHECK(strcmp(vmu_skin_key(k), vmu_skin_key(skin)) != 0);
        }
        CHECK(at.x >= 0 && at.y >= 0 && at.x + VMU_W * at.zoom <= PAGE_W && at.zoom >= 8);
        page_draw(skin, page);
        CHECK((page[PAGE_H - 1][0] == 0xff000000U) == (skin != VMU_SKIN_OFF)); /* black around a skin */
        for (int i = 0; page_spot(skin, i, &spot); i++) {
            CHECK(page_touched(skin, spot.x, spot.y) == spot.button);
            CHECK(spot.x >= spot.r && spot.x + spot.r <= PAGE_W && spot.y >= at.y + VMU_H * at.zoom + spot.r && spot.y + spot.r < 790);
            CHECK(page[spot.y][spot.x] != 0xff000000U);
            CHECK(!(found & spot.button));
            found |= spot.button;
            for (int k = 4; k < i; k++) {
                page_spot(skin, k, &second);
                CHECK((spot.x - second.x) * (spot.x - second.x) + (spot.y - second.y) * (spot.y - second.y) >
                      (spot.r + second.r) * (spot.r + second.r));
            }
        }
        CHECK(found == (skin == VMU_SKIN_OFF ? 0U : 0xffU)); /* all eight of a VMU */
        CHECK(!page_touched(skin, at.x + 100, at.y + 100) && !page_touched(skin, -1, 5) && !page_touched(skin, 5, PAGE_H));
        /* the hints that can be touched */
        found = 0;
        for (y = 0; y < PAGE_H; y += 4) {
            for (x = 0; x < PAGE_W; x += 4) {
                found |= page_touched(skin, x, y);
            }
        }
        CHECK((found & (PAGE_TURN | PAGE_SKIN | PAGE_COLORS)) == (PAGE_TURN | PAGE_SKIN | PAGE_COLORS));
        CHECK(found & VMU_BTN_MODE && found & VMU_BTN_SLEEP);
        if (skin) {
            CHECK(memcmp(page, other, sizeof page) != 0);
        }
        memcpy(other, page, sizeof page);
    }
    skin = -1;
    CHECK(!skin_of(VMU_SKINS) && !skin_of(-1) && !strcmp(vmu_skin_key(99), "off"));
    /* turned clockwise, the Vita's left is up and its up is right */
    x = -100, y = 0, page_turn_stick(&x, &y);
    CHECK(x == 0 && y == -100);
    x = 0, y = -100, page_turn_stick(&x, &y);
    CHECK(x == 100 && y == 0);
    x = 0, y = 543, page_turn_touch(&x, &y);
    CHECK(x == 0 && y == 0);
    x = 959, y = 0, page_turn_touch(&x, &y);
    CHECK(x == PAGE_W - 1 && y == PAGE_H - 1);
    /* the words fit their places */
    for (int language = 1; language <= 4; language++) {
        static const char *const words[] = {TR("Right stick"), TR("Move"), TR("Circle"), TR("Triangle"), TR("Cross"), TR("Colors"),
                                            TR("Start"), TR("Close"), TR("Select"), TR("Sleep"), TR("Square"), TR("Turn"), TR("Skin")};

        words_use(language);
        for (unsigned i = 0; i < sizeof words / sizeof *words; i++) {
            CHECK(hud_text_width(0, tr(words[i])) <= HUD_PAGE_W - 4);
        }
    }
    puts(failed ? "vmu_page: failed" : "vmu_page: ok");
    return failed;
}
