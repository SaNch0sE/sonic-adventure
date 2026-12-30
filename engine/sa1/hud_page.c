/* the panels shown over the game (hud_page.h) */
#include "hud_page.h"

#include <stdio.h>
#include <string.h>

#include "words.h"

#include "hud_font.h"

#define LETTERS (int)(sizeof hud_letters[0] / sizeof hud_letters[0][0])
#define EDGE 2 /* the pixels a letter's dark edge reaches */
#define GAP HUD_PAGE_GAP
#define WHITE 0xffffffU /* colors here are 0xBBGGRR */
#define YELLOW 0x40d0ffU
#define SOFT 0xd8d8d8U
#define RED 0x7878ffU
#define TOP 4
#define ROW 24

/* where the letters go before their edge is drawn: how much of each pixel they cover, and their color */
static struct {
    uint8_t cover[HUD_PAGE_H][HUD_PAGE_W];
    uint32_t color[HUD_PAGE_H][HUD_PAGE_W];
} ink;

/* the next letter of a UTF-8 text, and the text past it */
static unsigned next(const char **text)
{
    const unsigned char *t = (const unsigned char *)*text;
    unsigned code = *t;

    if (code < 0x80 || (t[1] & 0xc0) != 0x80) {
        *text += 1;
        return code;
    }
    if (code < 0xe0) {
        *text += 2;
        return (code & 0x1f) << 6 | (t[1] & 0x3f);
    }
    for (*text += 1; (**text & 0xc0) == 0x80; ++*text) {
    }
    return '?';
}

static const struct hud_letter *letter_of(int size, unsigned code)
{
    int low = 0, high = LETTERS - 1;

    while (low < high) {
        const int middle = (low + high) / 2;

        if (hud_letters[size][middle].code < code) {
            low = middle + 1;
        } else {
            high = middle;
        }
    }
    return hud_letters[size][low].code == code ? &hud_letters[size][low] : letter_of(size, '?');
}

int hud_text_width(int size, const char *text)
{
    int width = 0;

    while (*text) {
        width += letter_of(size, next(&text))->step;
    }
    return width;
}

/* text from x, its line's top at y */
static void put(int size, int x, int y, uint32_t color, const char *text)
{
    while (*text) {
        const struct hud_letter *l = letter_of(size, next(&text));
        const uint8_t *from = hud_cover + l->at;

        for (int j = 0; j < l->height; j++) {
            for (int i = 0; i < l->width; i++, from++) {
                const int px = x + l->left + i, py = y + l->top + j;

                if (px >= 0 && px < HUD_PAGE_W && py >= 0 && py < HUD_PAGE_H && *from > ink.cover[py][px]) {
                    ink.cover[py][px] = *from;
                    ink.color[py][px] = color;
                }
            }
        }
        x += l->step;
    }
}

/* a label at the left and a number at the right, on one line. a label too long for the room is drawn small */
static void row(int y, const char *label, int number, uint32_t color)
{
    char digits[16];
    int width, size = 1;

    snprintf(digits, sizeof digits, "%d", number);
    width = hud_text_width(1, digits);
    if (hud_text_width(1, label) + width + GAP > HUD_PAGE_W - 2 * EDGE) {
        size = 0;
    }
    put(size, EDGE, y + hud_ascent[1] - hud_ascent[size], SOFT, label);
    put(1, HUD_PAGE_W - EDGE - width, y, color, digits);
}

/* the page from the ink: the letters over an edge that fades within EDGE pixels. the edge is spread from the pixels a
 * letter covers, a tenth of the page, which the Vita's core does in a fraction of a look round every pixel */
static void finish(uint32_t page[HUD_PAGE_H][HUD_PAGE_W])
{
    static const uint8_t near[EDGE + 1][EDGE + 1] = {{255, 230, 110}, {230, 190, 70}, {110, 70, 0}};
    static uint8_t edge[HUD_PAGE_H][HUD_PAGE_W];

    memset(edge, 0, sizeof edge);
    for (int y = 0; y < HUD_PAGE_H; y++) {
        for (int x = 0; x < HUD_PAGE_W; x++) {
            const unsigned cover = ink.cover[y][x];

            for (int j = -EDGE; cover && j <= EDGE; j++) {
                for (int i = -EDGE; i <= EDGE; i++) {
                    const int px = x + i, py = y + j;
                    const unsigned dark = cover * near[j < 0 ? -j : j][i < 0 ? -i : i] / 255U;

                    if (px >= 0 && px < HUD_PAGE_W && py >= 0 && py < HUD_PAGE_H && dark > edge[py][px]) {
                        edge[py][px] = (uint8_t)dark;
                    }
                }
            }
        }
    }
    for (int y = 0; y < HUD_PAGE_H; y++) {
        for (int x = 0; x < HUD_PAGE_W; x++) {
            const unsigned cover = ink.cover[y][x], alpha = cover + edge[y][x] * (255 - cover) / 255;
            uint32_t color = 0;

            for (int c = 0; c < 24 && cover; c += 8) {
                color |= (ink.color[y][x] >> c & 255) * cover / alpha << c;
            }
            page[y][x] = alpha << 24 | color;
        }
    }
}

void hud_page_skills(const struct chao_stats *s, uint32_t page[HUD_PAGE_H][HUD_PAGE_W])
{
    memset(&ink, 0, sizeof ink);
    put(1, EDGE, TOP, YELLOW, s->name[0] ? s->name : tr("No name"));
    for (int i = 0; i < CHAO_STATS_SKILLS; i++) {
        row(TOP + 6 + (i + 1) * ROW, tr(chao_stats_skill(i)), s->skill[i], WHITE);
    }
    finish(page);
}

void hud_page_likes(const struct chao_stats *s, uint32_t page[HUD_PAGE_H][HUD_PAGE_W])
{
    memset(&ink, 0, sizeof ink);
    put(1, EDGE, TOP, YELLOW, tr("Likes"));
    for (int i = 0; i < CHAO_STATS_LIKES; i++) {
        row(TOP + 6 + (i + 1) * ROW, chao_stats_player(i), s->like[i], s->like[i] < 0 ? RED : WHITE);
    }
    finish(page);
}

void hud_page_button(const char *button, const char *does, uint32_t page[HUD_PAGE_H][HUD_PAGE_W])
{
    const int size = hud_text_width(1, does) <= HUD_PAGE_W - 2 * EDGE;

    memset(&ink, 0, sizeof ink);
    put(0, (HUD_PAGE_W - hud_text_width(0, button)) / 2, TOP, SOFT, button);
    put(size, (HUD_PAGE_W - hud_text_width(size, does)) / 2, TOP + 18, WHITE, does);
    finish(page);
}

void hud_text_cover(int size, const char *text, uint8_t cover[HUD_PAGE_H][HUD_PAGE_W])
{
    memset(&ink, 0, sizeof ink);
    put(size, (HUD_PAGE_W - hud_text_width(size, text)) / 2, 0, WHITE, text);
    memcpy(cover, ink.cover, sizeof ink.cover);
}
