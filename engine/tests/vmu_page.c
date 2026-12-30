/* vmu_page SKINS DIR: the VMU by itself. every skin of the folder SKINS is right, and is drawn and touched both ways. a wrong
 * file is refused with its line, and a broken one never does harm. DIR stands for a player's folder */
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include <utime.h>

#include "hud_page.h"
#include "page.h"
#include "skin.h"
#include "skin_list.h"
#include "vmu.h"
#include "vmu_core.h"
#include "words.h"

static int failed;
static const char *at_skin = "none";
#define CHECK(x) ((x) ? (void)0 : (void)(failed = 1, fprintf(stderr, "vmu_page: %s, line %d: %s\n", at_skin, __LINE__, #x)))

/* chao_stats.c needs the game */
const char *chao_stats_skill(int i) { return (void)i, ""; }
const char *chao_stats_player(int i) { return (void)i, ""; }

static uint32_t page[PAGE_LONG * PAGE_SHORT], other[PAGE_LONG * PAGE_SHORT];

/* a page as it is shown and touched, with a skin or without */
static void one_page(int upright, const struct skin *skin)
{
    const struct page_kind kind = {upright, skin, NULL}, wrong = {upright, NULL, "violet.skin, line 12: there is no \"boxx\""};
    const int w = upright ? PAGE_SHORT : PAGE_LONG, h = upright ? PAGE_LONG : PAGE_SHORT;
    const struct page_screen at = page_screen(kind);
    struct page_spot spot;
    unsigned found = 0;

    page_draw(kind, page);
    CHECK(page_percent == 100);
    CHECK((page[(h - 1) * w] == 0xff000000U) == (skin != NULL)); /* black around a skin */
    for (int i = 0; page_spot(kind, i, &spot); i++) {
        CHECK(page_touched(kind, spot.x, spot.y) == spot.button);
        CHECK(page[spot.y * w + spot.x] != 0xff000000U && !(found & spot.button));
        found |= spot.button;
    }
    CHECK(found == (skin ? 0xffU : 0U)); /* all eight of a VMU */
    CHECK(!page_touched(kind, at.x + 100, at.y + 100) && !page_touched(kind, -1, 5) && !page_touched(kind, 5, h));
    found = 0;
    for (int y = 0; y < h; y += 4) {
        for (int x = 0; x < w; x += 4) {
            found |= page_touched(kind, x, y);
        }
    }
    CHECK((found & (PAGE_TURN | PAGE_SKIN | PAGE_SKIN_BACK | PAGE_COLORS)) == (PAGE_TURN | PAGE_SKIN | PAGE_SKIN_BACK | PAGE_COLORS));
    /* the last hint is for both: L's side of it goes back, and R's goes on */
    CHECK(page_touched(kind, w - (upright ? 100 : 130), h - 40 - (skin || !upright ? 0 : 280)) == PAGE_SKIN_BACK);
    CHECK(page_touched(kind, w - (upright ? 36 : 60), h - 40 - (skin || !upright ? 0 : 280)) == PAGE_SKIN);
    CHECK(found & VMU_BTN_MODE && found & VMU_BTN_SLEEP);
    if (!skin) {
        page_draw(wrong, other); /* what is wrong is told on the plain page */
        CHECK(memcmp(page, other, sizeof page) != 0);
    }
}

static char *slurp(const char *path, size_t *length)
{
    FILE *in = fopen(path, "rb");
    char *text = calloc(1, SKIN_BYTES + 2);

    *length = in ? fread(text, 1, SKIN_BYTES + 1, in) : 0;
    if (in) {
        fclose(in);
    }
    return text;
}

static void write_file(const char *path, const char *text)
{
    FILE *out = fopen(path, "wb");

    fputs(text, out);
    fclose(out);
}

static struct skin_file file;
static char error[256];

/* the text with its first a in place of b is refused, and told as want */
static void refused(const char *text, const char *a, const char *b, const char *want)
{
    const char *from = strstr(text, a);
    char *with = calloc(1, strlen(text) + strlen(b) + 1);

    CHECK(from);
    if (from) {
        memcpy(with, text, (size_t)(from - text));
        strcat(with, b);
        strcat(with, from + strlen(a));
        CHECK(!skin_read(with, strlen(with), &file, error, sizeof error));
        if (!strstr(error, want)) {
            failed = 1;
            fprintf(stderr, "vmu_page: \"%s\" gave \"%s\", not \"%s\"\n", b, error, want);
        }
    }
    free(with);
}

static void wrong_files(const char *text)
{
    CHECK(skin_read(text, strlen(text), &file, error, sizeof error) && !error[0]);
    refused(text, "round #", "roundd #", "there is no \"roundd\"");
    refused(text, "[upright]\nscreen 80 106 8", "[upright]\nscreen 80 106", "line 5: screen needs more numbers");
    refused(text, "screen 80 106 8", "screen 80 106 eight", "line 5: \"eight\" is no number");
    refused(text, "screen 80 106 8", "screen 400 106 8", "ends outside");
    refused(text, "ink #9a88e4", "ink 9a88e4", "a color like #57a0ff");
    refused(text, "ink #9a88e4", "ink #9a88g4", "is no color");
    refused(text, "ink #9a88e4\n", "\n", "[upright] has no ink line");
    refused(text, "buttons soft", "buttons hard", "shiny or soft");
    refused(text, "outline all 16,15,10", "outline all 16,15", "is no corner");
    refused(text, "outline all 16,15,10", "outline all 16,15,1000", "too close for their bends");
    refused(text, "shape #32246c shell", "shape #32246c shel", "there is no outline \"shel\"");
    refused(text, "large 14 ADVANCE", "large 14 ADVANCE AND MUCH MORE", "too long");
    refused(text, "large 14 ADVANCE", "big 14 ADVANCE", "small or large");
    refused(text, "button A 324 604 40", "button A 324 204 40", "[upright] A lies on the screen");
    refused(text, "button A 324 604 40", "button A 324 900 40", "[upright] A is outside");
    refused(text, "button A 324 604 40", "button A 430 566 40", "[upright] A and B are on each other");
    refused(text, "button A 324 604 40", "button X 324 604 40", "a button is A, B, MODE or SLEEP");
    refused(text, "button A 324", "; button A 324", "[upright] has no button A");
    refused(text, "button B 440", "button A 440", "there is a button A already");
    refused(text, "[sideways]", "[upright]", "there twice");
    refused(text, "[upright]", "", "has to come first");
    refused(text, "body #32246c 14 10 530 778 all\n", "", "a body has to come before box");
    refused(text, "body #32246c 14 10 530", "body #32246c 530 10 14", "its right has to be past its left");
    CHECK(!skin_read("", 0, &file, error, sizeof error) && !strcmp(error, "the file is empty"));
    CHECK(!skin_read("a\0b", 3, &file, error, sizeof error) && strstr(error, "no text"));
    /* an editor on Windows, tabs and notes do no harm */
    {
        char *with = calloc(1, 2 * strlen(text) + 8), *to = with;

        to += sprintf(to, "\xef\xbb\xbf");
        for (const char *c = text; *c; c++) {
            to += sprintf(to, *c == '\n' ? "\t \r\n" : *c == ' ' ? " " : "%c", *c);
        }
        CHECK(skin_read(with, strlen(with), &file, error, sizeof error));
        free(with);
    }
}

/* a file broken in some places at random is refused, or is a skin like another */
static void broken_files(const char *text, int many)
{
    const size_t length = strlen(text);
    char *with = malloc(length + 1);
    int taken = 0;

    srand(1);
    for (int n = 0; n < many; n++) {
        const char *const bits = "0123456789-#; \n,abfxAB[]";

        memcpy(with, text, length + 1);
        for (int i = rand() % 4 + 1; i > 0; i--) {
            const size_t at = (size_t)rand() % length;

            if (n % 3) { /* another digit in a number, which is the harder to refuse */
                size_t near = at;

                while (near < length && (with[near] < '0' || with[near] > '9')) {
                    near++;
                }
                if (near < length) {
                    with[near] = (char)('0' + rand() % 10);
                }
            } else {
                with[at] = n % 7 ? bits[(size_t)rand() % strlen(bits)] : (char)(rand() % 256);
            }
        }
        if (skin_read(with, n % 5 ? length : (size_t)rand() % length, &file, error, sizeof error)) {
            taken++;
            for (int upright = 0; upright < 2 && taken % 60 == 0; upright++) {
                if (file.has[upright]) {
                    one_page(upright, &file.way[upright]);
                }
            }
        } else {
            CHECK(error[0] && strlen(error) < sizeof error);
        }
    }
    CHECK(taken > many / 20 && taken < many);
    free(with);
}

static int names_after(const char *first, int upright, const char *want)
{
    char all[512] = "", name[SKIN_NAME], back[SKIN_NAME], was[SKIN_NAME];

    snprintf(name, sizeof name, "%s", first);
    do {
        memcpy(was, name, sizeof was);
        skins_step(name, upright, 1, name);
        skins_step(name, upright, -1, back);
        CHECK(!strcmp(back, was) || !strcmp(was, first)); /* and back again. the first can be one that is no more */
        strcat(strcat(all, name), " ");
    } while (strcmp(name, "off") != 0 && strlen(all) < 400);
    if (strcmp(all, want) != 0) {
        fprintf(stderr, "vmu_page: the skins are %s\n", all);
    }
    return !strcmp(all, want);
}

/* the player's folder: filled, kept as the player has it, followed as it changes */
static void folder(const char *own, const char *dir, const char *text)
{
    char path[512], command[1200], app[512];
    const char *trouble;
    const struct skin *skin;
    size_t length;
    char *there;

    snprintf(command, sizeof command, "rm -rf '%s' && mkdir -p '%s/app' && cp '%s'/*.skin '%s/app/'", dir, dir, own, dir);
    CHECK(!system(command));
    snprintf(app, sizeof app, "%s/app", dir);
    snprintf(path, sizeof path, "%s/player", dir);
    skins_open(app, path);
    CHECK(names_after("off", 1, "dark gray violet vmu off ") && names_after("off", 0, "dark gray violet vmu off "));
    CHECK(skins_get("violet", 1, &trouble) && !trouble && !skins_changed());
    CHECK(!skins_get("off", 1, &trouble) && !trouble && !skins_get("../app/violet", 1, &trouble));
    CHECK(!skins_get("nothing", 1, &trouble) && trouble && strstr(trouble, "nothing.skin is not there"));

    /* one of the player's own comes in, wrong at first, and is mended while it is shown */
    snprintf(path, sizeof path, "%s/player/mine.skin", dir);
    write_file(path, "[upright]\nscreen 1\n");
    CHECK(names_after("off", 1, "dark gray mine violet vmu off "));
    CHECK(!skins_get("mine", 1, &trouble) && trouble && !strcmp(trouble, "mine.skin, line 2: screen needs more numbers"));
    CHECK(!skins_changed());
    write_file(path, text);
    CHECK(skins_changed() && (skin = skins_get("mine", 1, &trouble)) && !trouble && skin->zoom == 8 && !skins_changed());
    utime(path, &(struct utimbuf){1000000, 1000000}); /* a change that keeps its size */
    CHECK(skins_changed() && skins_get("mine", 1, &trouble) && !skins_changed());
    remove(path);
    CHECK(skins_changed() && !skins_get("mine", 1, &trouble) && trouble);

    /* a file that is replaced is away for a moment. the app's own is shown, and the player's again once it is back */
    snprintf(path, sizeof path, "%s/player/violet.skin", dir);
    CHECK(skins_get("violet", 1, &trouble) && !skins_changed());
    remove(path);
    CHECK(skins_changed() && (skin = skins_get("violet", 1, &trouble)) && !trouble && skin->print == RGB(0x9a, 0x88, 0xe4));
    CHECK(!skins_changed());
    there = calloc(1, strlen(text) + 1);
    strcpy(there, text);
    memcpy(strstr(there, "ink #") + 5, "102030", 6);
    write_file(path, there);
    free(there);
    CHECK(skins_changed() && (skin = skins_get("violet", 1, &trouble)) && !trouble && skin->print == RGB(0x10, 0x20, 0x30));

    /* a later app: its skin takes the place of the one nobody touched. one changed, and one taken away, stay so */
    snprintf(path, sizeof path, "%s/player/gray.skin", dir);
    there = slurp(path, &length);
    strcat(there, "; mine\n");
    write_file(path, there);
    free(there);
    snprintf(path, sizeof path, "%s/player/dark.skin", dir);
    remove(path);
    for (int i = 0; i < 3; i++) {
        snprintf(path, sizeof path, "%s/%s.skin", app, (const char *const[]){"gray", "dark", "vmu"}[i]);
        there = slurp(path, &length);
        strcat(there, "; newer\n");
        write_file(path, there);
        free(there);
    }
    for (int again = 0; again < 2; again++) {
        snprintf(path, sizeof path, "%s/player", dir);
        skins_open(app, path);
        snprintf(path, sizeof path, "%s/player/gray.skin", dir);
        there = slurp(path, &length);
        CHECK(strstr(there, "; mine") && !strstr(there, "; newer"));
        free(there);
        snprintf(path, sizeof path, "%s/player/vmu.skin", dir);
        there = slurp(path, &length);
        CHECK(strstr(there, "; newer"));
        free(there);
        snprintf(path, sizeof path, "%s/player/dark.skin", dir);
        CHECK(access(path, F_OK) != 0);
        CHECK(skins_get("dark", 1, &trouble)); /* the app still has its own */
    }
}

int main(int argc, char **argv)
{
    DIR *dir = opendir(argc > 2 ? argv[1] : "");
    char *violet = NULL;
    int x, y, ships = 0;

    if (!dir) {
        return fprintf(stderr, "vmu_page SKINS DIR\n"), 2;
    }
    one_page(0, NULL);
    one_page(1, NULL);
    for (struct dirent *entry; (entry = readdir(dir));) {
        char path[512];
        size_t length;
        char *text;

        if (!strstr(entry->d_name, ".skin")) {
            continue;
        }
        at_skin = entry->d_name;
        snprintf(path, sizeof path, "%s/%s", argv[1], entry->d_name);
        text = slurp(path, &length);
        CHECK(skin_read(text, length, &file, error, sizeof error));
        if (error[0]) {
            fprintf(stderr, "vmu_page: %s: %s\n", at_skin, error);
        }
        CHECK(file.has[0] && file.has[1]); /* one that ships has both */
        for (int upright = 0; upright < 2 && !error[0]; upright++) {
            CHECK(page_screen((struct page_kind){upright, &file.way[upright], NULL}).zoom >= 8);
            one_page(upright, &file.way[upright]);
        }
        broken_files(text, 1500);
        ships++;
        if (!strcmp(entry->d_name, "violet.skin")) {
            violet = text;
        } else {
            free(text);
        }
    }
    closedir(dir);
    at_skin = "files";
    CHECK(ships == 4 && violet);
    if (violet) {
        wrong_files(violet);
        folder(argv[1], argv[2], violet);
        free(violet);
    }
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
                                            TR("Start"), TR("Close"), TR("Select"), TR("Sleep"), TR("Square"), TR("Turn"), TR("Change Skin")};

        words_use(language);
        for (unsigned i = 0; i < sizeof words / sizeof *words; i++) {
            CHECK(hud_text_width(0, tr(words[i])) <= HUD_PAGE_W - 4);
        }
    }
    puts(failed ? "vmu_page: failed" : "vmu_page: ok");
    return failed;
}
