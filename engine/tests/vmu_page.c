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

static void one_kind(int upright, int skin)
{
    static uint32_t page[PAGE_LONG * PAGE_SHORT], other[PAGE_LONG * PAGE_SHORT];
    const struct page_kind kind = {upright, skin};
    const int body = skin_of(upright, skin) != NULL, w = upright ? PAGE_SHORT : PAGE_LONG, h = upright ? PAGE_LONG : PAGE_SHORT;
    const struct page_screen at = page_screen(kind);
    struct page_spot spot, second;
    unsigned found = 0;

    CHECK(at.x >= 0 && at.y >= 0 && at.x + VMU_W * at.zoom <= w && at.y + VMU_H * at.zoom <= h && at.zoom >= 8);
    if (body) {
        const struct skin *of = skin_of(upright, skin);
        int parts = 0, buttons = 0;

        while (parts < SKIN_PARTS && of->parts[parts].kind != PART_END) {
            const struct part *part = &of->parts[parts];

            CHECK((part->kind == PART_WORDS) == (part->words != NULL));
            CHECK(!part->words || hud_text_width(part->of[2], part->words) <= HUD_PAGE_W - 4); /* whole, not cut */
            CHECK(part->kind != PART_SHAPE || part->outline);
            for (int i = 0; part->outline && i < part->outline->count; i++) {
                const int16_t *a = part->outline->at[i], *b = part->outline->at[(i + 1) % part->outline->count];

                /* two bends share an edge that is long enough for both, and no corner is left out of the count */
                CHECK(part->outline->count >= 3 && part->outline->count <= OUTLINE_CORNERS);
                CHECK((a[2] + b[2]) * (a[2] + b[2]) <= (a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]));
                CHECK(part->outline->count == OUTLINE_CORNERS || !part->outline->at[part->outline->count][0]);
            }
            parts++;
        }
        while (buttons < 5 && of->buttons[buttons].button) {
            buttons++;
        }
        CHECK(parts > 0 && parts < SKIN_PARTS && of->parts[0].kind == PART_BODY && buttons == 4); /* each list ends */
    }
    page_draw(kind, page);
    CHECK((page[(h - 1) * w] == 0xff000000U) == body); /* black around a skin */
    for (int i = 0; page_spot(kind, i, &spot); i++) {
        CHECK(page_touched(kind, spot.x, spot.y) == (upright ? spot.button : 0));
        CHECK(spot.x >= spot.r && spot.x + spot.r <= w && spot.y >= spot.r);
        CHECK(spot.y + spot.r < (upright ? PAGE_FOOT_UPRIGHT : PAGE_FOOT_SIDEWAYS));
        /* and none on the screen */
        CHECK(spot.x + spot.r < at.x || spot.x - spot.r >= at.x + VMU_W * at.zoom || spot.y - spot.r >= at.y + VMU_H * at.zoom);
        CHECK(page[spot.y * w + spot.x] != 0xff000000U && !(found & spot.button));
        found |= spot.button;
        for (int k = 4; k < i; k++) {
            page_spot(kind, k, &second);
            CHECK((spot.x - second.x) * (spot.x - second.x) + (spot.y - second.y) * (spot.y - second.y) >
                  (spot.r + second.r) * (spot.r + second.r));
        }
    }
    CHECK(found == (body ? 0xffU : 0U)); /* all eight of a VMU */
    CHECK(!page_touched(kind, at.x + 100, at.y + 100) && !page_touched(kind, -1, 5) && !page_touched(kind, 5, h));
    found = 0;
    for (int y = 0; y < h; y += 4) {
        for (int x = 0; x < w; x += 4) {
            found |= page_touched(kind, x, y);
        }
    }
    CHECK((found & (PAGE_TURN | PAGE_SKIN | PAGE_COLORS)) == (PAGE_TURN | PAGE_SKIN | PAGE_COLORS));
    CHECK(found & VMU_BTN_MODE && found & VMU_BTN_SLEEP);
    CHECK(memcmp(page, other, sizeof page) != 0);
    memcpy(other, page, sizeof page);
}

int main(void)
{
    int skin = 0, x, y;

    for (skin = 0; skin < VMU_SKINS; skin++) {
        CHECK(vmu_skin_key(skin)[0]);
        for (int k = 0; k < skin; k++) {
            CHECK(strcmp(vmu_skin_key(k), vmu_skin_key(skin)) != 0);
        }
        one_kind(0, skin);
        one_kind(1, skin);
    }
    /* the button goes through every skin there is that way, and back to none */
    for (int upright = 0; upright < 2; upright++) {
        int seen = 0, there = 0;

        for (int i = 1; i < VMU_SKINS; i++) {
            there += skin_of(upright, i) != NULL;
        }
        for (skin = page_next_skin((struct page_kind){upright, 0}); skin; skin = page_next_skin((struct page_kind){upright, skin})) {
            CHECK(skin_of(upright, skin));
            seen++;
        }
        CHECK(seen == there && there > 0);
    }
    skin = -1;
    CHECK(!skin_of(1, VMU_SKINS) && !skin_of(1, -1) && !skin_of(1, 0) && !strcmp(vmu_skin_key(99), "off"));
    /* turned clockwise, the Vita's left is up and its up is right */
    x = -100, y = 0, page_turn_stick(&x, &y);
    CHECK(x == 0 && y == -100);
    x = 0, y = -100, page_turn_stick(&x, &y);
    CHECK(x == 100 && y == 0);
    x = 0, y = 543, page_turn_touch(&x, &y);
    CHECK(x == 0 && y == 0);
    x = 959, y = 0, page_turn_touch(&x, &y);
    CHECK(x == PAGE_SHORT - 1 && y == PAGE_LONG - 1);
    /* the words fit their places */
    for (int language = 1; language <= 4; language++) {
        static const char *const words[] = {TR("Right stick"), TR("D-pad"), TR("Move"), TR("Circle"), TR("Triangle"), TR("Cross"), TR("Colors"),
                                            TR("Start"), TR("Close"), TR("Select"), TR("Sleep"), TR("Square"), TR("Turn"), TR("Skin")};

        words_use(language);
        for (unsigned i = 0; i < sizeof words / sizeof *words; i++) {
            CHECK(hud_text_width(0, tr(words[i])) <= HUD_PAGE_W - 4);
        }
    }
    puts(failed ? "vmu_page: failed" : "vmu_page: ok");
    return failed;
}
