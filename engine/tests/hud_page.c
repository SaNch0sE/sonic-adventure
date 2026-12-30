/* the panels over the game (engine/sa1/hud_page.c): each language's words fit,
 * and nothing is drawn past a page's side. it returns 0, or 1 with each failed line */
#include <stdio.h>
#include <string.h>

#include "chao_stats.h"
#include "hud_page.h"
#include "words.h"

static int failures;
#define CHECK(c) ((c) ? (void)0 : (void)(failures++, printf("hud_page: %s, line %d: %s\n", words_name(), __LINE__, #c)))

/* chao_stats.c needs the game; these are its words */
static const char *const skills[] = {TR("Swim"), TR("Fly"), TR("Run"), TR("Power"), TR("Health")};
const char *chao_stats_skill(int skill)
{
    return skills[skill];
}
const char *chao_stats_player(int like)
{
    return like == 2 ? "Knuckles" : "Big";
}

/* the VMU's own buttons, vmu_play.c's */
static const char *const hints[] = {TR("D-pad"), TR("Move"), TR("Cross"), TR("Circle"), TR("Start"), TR("Close"), TR("Select"),
                                    TR("Sleep"), TR("Triangle"), TR("Colors")};

int main(void)
{
    static uint32_t page[HUD_PAGE_H][HUD_PAGE_W], other[HUD_PAGE_H][HUD_PAGE_W];
    static const int languages[] = {1, 2, 3, 4};
    struct chao_stats s = {.name = "WWWWWWW", .skill = {9999, 9999, 9999, 9999, 9999}, .like = {-100, -100, -100, -100, -100, -100}};
    int lit = 0, clear = 0;

    for (unsigned i = 0; i < sizeof languages / sizeof *languages; i++) {
        words_use(languages[i]);
        for (int k = 0; k < CHAO_STATS_SKILLS; k++) {
            CHECK(hud_text_width(0, tr(skills[k])) + hud_text_width(1, "9999") + HUD_PAGE_GAP <= HUD_PAGE_W - 4);
        }
        for (unsigned k = 0; k < sizeof hints / sizeof *hints; k++) {
            CHECK(hud_text_width(0, tr(hints[k])) <= HUD_PAGE_W - 4);
        }
        CHECK(hud_text_width(1, tr("No name")) <= HUD_PAGE_W - 4 && hud_text_width(1, tr("Likes")) <= HUD_PAGE_W - 4);
    }
    CHECK(hud_text_width(0, "Knuckles") + hud_text_width(1, "-100") + HUD_PAGE_GAP <= HUD_PAGE_W - 4);
    CHECK(hud_text_width(1, "\xc3\xbc") > 0 && hud_text_width(1, "\xc3\xbc") < hud_text_width(1, "uu"));
    hud_page_skills(&s, page);
    for (int y = 0; y < HUD_PAGE_H; y++) {
        for (int x = 0; x < HUD_PAGE_W; x++) {
            lit += page[y][x] == 0xffffffffU;
            clear += page[y][x] == 0;
        }
    }
    /* there are letters, the most of the page is clear, and its last rows are */
    CHECK(lit > 200 && clear > HUD_PAGE_W * HUD_PAGE_H / 3);
    for (int x = 0; x < HUD_PAGE_W; x++) {
        CHECK(page[HUD_PAGE_H - 1][x] == 0);
    }
    /* another number is another page, and the same is the same */
    hud_page_skills(&s, other);
    CHECK(!memcmp(page, other, sizeof page));
    s.skill[2] = 1;
    hud_page_skills(&s, other);
    CHECK(memcmp(page, other, sizeof page));
    hud_page_likes(&s, page);
    for (int x = 0; x < HUD_PAGE_W; x++) {
        CHECK(page[HUD_PAGE_H - 1][x] == 0);
    }
    /* a button's two lines end where the VMU's screen cuts the page */
    hud_page_button("Triangle", "Colors", page);
    lit = 0;
    for (int y = 0; y < HUD_PAGE_H; y++) {
        for (int x = 0; x < HUD_PAGE_W; x++) {
            CHECK(y < 52 || page[y][x] == 0);
            lit += page[y][x] == 0xffffffffU;
        }
    }
    CHECK(lit > 50);
    if (!failures) {
        printf("hud_page: ok\n");
    }
    return failures != 0;
}
