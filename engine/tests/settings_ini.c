/* settings.ini's reading and its rewrite in place, on files under
 * build/engine/tests, as the panel's file is */
#include "settings_ini.h"
#include "filters.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define DIR "build/engine/tests/"
#define PATH DIR "settings_ini_test.ini"

static int failures, count;

#define CHECK(c) \
    do { \
        if (!(c)) { \
            printf("FAIL %s: %s (line %d)\n", name, #c, __LINE__); \
            failures++; \
        } \
    } while (0)

static void put(const char *text)
{
    FILE *f = fopen(PATH, "wb");
    if (!f) {
        puts("cannot write the test file");
        exit(2);
    }
    fputs(text, f);
    fclose(f);
}

static char got[4096];

static void slurp_back(void)
{
    FILE *f = fopen(PATH, "rb");
    size_t n = f ? fread(got, 1, sizeof got - 1, f) : 0;
    got[n] = 0;
    if (f)
        fclose(f);
}

static struct port_settings made(int wide)
{
    struct port_settings s;
    s.wide = wide;
    s.fast = 0;
    filter_defaults(&s.graphics);
    controls_defaults(&s.controls);
    hud_defaults(&s.hud);
    downloads_defaults(&s.downloads);
    return s;
}

/* the text starts with want (a [graphics] section follows what the old tests check) */
static int starts(const char *want)
{
    return !strncmp(got, want, strlen(want));
}

static int loaded(const char *text, int *wide)
{
    struct port_settings s;
    put(text);
    int r = settings_ini_load(PATH, &s);
    *wide = s.wide;
    return r;
}

static void missing_file_is_4_3(void)
{
    const char *name = "missing_file_is_4_3";
    struct port_settings s = made(1);
    remove(PATH);
    CHECK(settings_ini_load(PATH, &s) == 0);
    CHECK(s.wide == 0);
}

static void reads_16_9(void)
{
    const char *name = "reads_16_9";
    int wide;
    CHECK(loaded("[video]\naspect = 16:9\n", &wide) == 1);
    CHECK(wide == 1);
}

static void spacing_crlf_comment(void)
{
    const char *name = "spacing_crlf_comment";
    int wide;
    CHECK(loaded("[video]\r\n  aspect=16:9   ; mine\r\n", &wide) == 1);
    CHECK(wide == 1);
}

static void unknown_value_is_4_3(void)
{
    const char *name = "unknown_value_is_4_3";
    int wide;
    CHECK(loaded("[video]\naspect = 21:9\n", &wide) == 1);
    CHECK(wide == 0);
}

static void key_outside_video_ignored(void)
{
    const char *name = "key_outside_video_ignored";
    int wide;
    CHECK(loaded("[audio]\naspect = 16:9\n", &wide) == 1);
    CHECK(wide == 0);
}

static void save_keeps_other_lines(void)
{
    const char *name = "save_keeps_other_lines";
    struct port_settings s = made(1);
    put("; hi\n[video]\naspect = 4:3 ; c\nfoo = 1\n[x]\ny=2\n");
    CHECK(settings_ini_save(PATH, &s) == 1);
    slurp_back();
    CHECK(starts("; hi\n[video]\naspect = 16:9 ; c\nfoo = 1\nfps = 30\n[x]\ny=2\n"));
}

static void save_adds_section(void)
{
    const char *name = "save_adds_section";
    struct port_settings s = made(1);
    put("[x]\ny=2\n");
    CHECK(settings_ini_save(PATH, &s) == 1);
    slurp_back();
    char *a = strstr(got, "[video]\naspect = 16:9\n");
    CHECK(a && !strstr(a + 1, "[video]"));
    CHECK(strstr(got, "[x]\ny=2\n") != NULL);
}

static void save_adds_key_to_section(void)
{
    const char *name = "save_adds_key_to_section";
    struct port_settings s = made(1);
    put("[video]\nfoo = 1\n[x]\ny=2\n");
    CHECK(settings_ini_save(PATH, &s) == 1);
    slurp_back();
    CHECK(starts("[video]\nfoo = 1\naspect = 16:9\nfps = 30\n[x]\ny=2\n"));
}

static void save_keeps_crlf(void)
{
    const char *name = "save_keeps_crlf";
    struct port_settings s = made(0);
    put("[video]\r\naspect=16:9 ; m\r\n");
    CHECK(settings_ini_save(PATH, &s) == 1);
    slurp_back();
    CHECK(starts("[video]\r\naspect=4:3 ; m\r\n"));
}

static void save_new_file_round_trip(void)
{
    const char *name = "save_new_file_round_trip";
    struct port_settings s = made(1), back;
    remove(PATH);
    CHECK(settings_ini_save(PATH, &s) == 1);
    CHECK(settings_ini_load(PATH, &back) == 1);
    CHECK(back.wide == 1);
    s.wide = 0;
    CHECK(settings_ini_save(PATH, &s) == 1);
    CHECK(settings_ini_load(PATH, &back) == 1);
    CHECK(back.wide == 0);
}

static void new_file_format(void)
{
    const char *name = "new_file_format";
    struct port_settings s = made(0);
    remove(PATH);
    CHECK(settings_ini_save(PATH, &s) == 1);
    slurp_back();
    CHECK(starts("; Sonic Adventure (Vita) settings. The in-game menu (Select) writes this file.\n"
                       "[video]\naspect = 4:3        ; 4:3 (original) or 16:9\n"));
    s.wide = 1;
    remove(PATH);
    CHECK(settings_ini_save(PATH, &s) == 1);
    slurp_back();
    CHECK(starts("; Sonic Adventure (Vita) settings. The in-game menu (Select) writes this file.\n"
                       "[video]\naspect = 16:9        ; 4:3 (original) or 16:9\n"));
}

static void rate_is_30_unless_60_is_asked(void)
{
    const char *name = "rate_is_30_unless_60_is_asked";
    struct port_settings s = made(1), back;
    CHECK(settings_ini_load("no such file", &back) == 0 && back.fast == 0);
    put("[video]\naspect = 16:9\n");
    CHECK(settings_ini_load(PATH, &back) == 1 && back.fast == 0 && back.wide == 1);
    put("[video]\nfps = 60 ; mine\n");
    CHECK(settings_ini_load(PATH, &back) == 1 && back.fast == 1 && back.wide == 0);
    put("[video]\nfps = 120\n");
    CHECK(settings_ini_load(PATH, &back) == 1 && back.fast == 0);
    put("[audio]\nfps = 60\n");
    CHECK(settings_ini_load(PATH, &back) == 1 && back.fast == 0);
    s.fast = 1;
    CHECK(settings_ini_save(PATH, &s) == 1 && settings_ini_load(PATH, &back) == 1);
    CHECK(back.fast == 1 && back.wide == 1);
    s.fast = 0;
    CHECK(settings_ini_save(PATH, &s) == 1 && settings_ini_load(PATH, &back) == 1);
    CHECK(back.fast == 0 && back.wide == 1);
}

static void duplicate_aspect_last_wins(void)
{
    const char *name = "duplicate_aspect_last_wins";
    struct port_settings s = made(0), back;
    put("[video]\naspect = 4:3\naspect = 16:9\n");
    CHECK(settings_ini_load(PATH, &back) == 1);
    CHECK(back.wide == 1);
    CHECK(settings_ini_save(PATH, &s) == 1);
    slurp_back();
    CHECK(starts("[video]\naspect = 4:3\naspect = 4:3\n"));
    CHECK(settings_ini_load(PATH, &back) == 1);
    CHECK(back.wide == 0);
}

static void save_over_existing(void)
{
    const char *name = "save_over_existing";
    struct port_settings s = made(1), back;
    remove(PATH);
    CHECK(settings_ini_save(PATH, &s) == 1);
    s.wide = 0;
    CHECK(settings_ini_save(PATH, &s) == 1);
    CHECK(settings_ini_load(PATH, &back) == 1);
    CHECK(back.wide == 0);
    FILE *t = fopen(PATH ".tmp", "rb");
    CHECK(t == NULL);
    if (t)
        fclose(t);
}

static void bom_is_skipped(void)
{
    const char *name = "bom_is_skipped";
    struct port_settings s = made(0);
    int wide;
    CHECK(loaded("\xEF\xBB\xBF[video]\naspect = 16:9\n", &wide) == 1);
    CHECK(wide == 1);
    CHECK(settings_ini_save(PATH, &s) == 1);
    slurp_back();
    CHECK(starts("\xEF\xBB\xBF[video]\naspect = 4:3\n"));
}

static void names_ignore_case(void)
{
    const char *name = "names_ignore_case";
    struct port_settings s = made(0);
    int wide;
    CHECK(loaded("[Video]\nAspect = 16:9\n", &wide) == 1);
    CHECK(wide == 1);
    CHECK(settings_ini_save(PATH, &s) == 1);
    slurp_back();
    CHECK(starts("[Video]\nAspect = 4:3\n"));
}

static void hash_is_a_comment(void)
{
    const char *name = "hash_is_a_comment";
    int wide;
    CHECK(loaded("[video]\naspect = 16:9  # wide\n", &wide) == 1);
    CHECK(wide == 1);
    CHECK(loaded("[video]\n# aspect = 16:9\n", &wide) == 1);
    CHECK(wide == 0);
    CHECK(loaded("# [video]\naspect = 16:9\n", &wide) == 1);
    CHECK(wide == 0);
}

static struct port_settings gloaded(const char *text)
{
    struct port_settings s;
    put(text);
    settings_ini_load(PATH, &s);
    return s;
}

static void graphics_missing(void)
{
    const char *name = "graphics_missing";
    struct port_settings s = gloaded("[video]\naspect = 16:9\n");
    CHECK(s.wide == 1);
    CHECK(s.graphics.filter == FILTER_OFF);
    CHECK(s.graphics.tune[FILTER_SLOT_MASK][TUNE_LINES] == 240);
    CHECK(s.graphics.tune[FILTER_SLOT_MASK][TUNE_SCANLINES] == 50);
}

static void graphics_read(void)
{
    const char *name = "graphics_read";
    struct port_settings s =
        gloaded("[graphics]\nfilter = Slot-Mask\nslot-mask.scanlines = 70\nslot-mask.lines = 480\n");
    CHECK(s.graphics.filter == FILTER_SLOT_MASK);
    CHECK(s.graphics.tune[FILTER_SLOT_MASK][TUNE_SCANLINES] == 70);
    CHECK(s.graphics.tune[FILTER_SLOT_MASK][TUNE_LINES] == 480);
    CHECK(s.graphics.tune[FILTER_SLOT_MASK][TUNE_MASK] == 40);
    CHECK(s.graphics.tune[FILTER_SHARP][TUNE_LINES] == 240);
}

static void graphics_bad_values(void)
{
    const char *name = "graphics_bad_values";
    struct port_settings s = gloaded("[graphics]\nfilter = vhs\nsharp.mask = 130\nsharp.mask = -10\n"
                                     "sharp.lines = 300\nsharp.scanlines = 55\ntrinitron.bogus = 1\n"
                                     "trinitron.mask = abc\ntrinitron.brightness = 5x\n");
    CHECK(s.graphics.filter == FILTER_OFF);
    CHECK(s.graphics.tune[FILTER_SHARP][TUNE_MASK] == 40);
    CHECK(s.graphics.tune[FILTER_SHARP][TUNE_LINES] == 240);
    CHECK(s.graphics.tune[FILTER_SHARP][TUNE_SCANLINES] == 60);
    CHECK(s.graphics.tune[FILTER_TRINITRON][TUNE_MASK] == 40);
    CHECK(s.graphics.tune[FILTER_TRINITRON][TUNE_BRIGHTNESS] == 50);
    s = gloaded("[graphics]\nsharp.scanlines = 54\nsharp.brightness = 0\nsharp.mask = 100\n");
    CHECK(s.graphics.tune[FILTER_SHARP][TUNE_SCANLINES] == 50);
    CHECK(s.graphics.tune[FILTER_SHARP][TUNE_BRIGHTNESS] == 0);
    CHECK(s.graphics.tune[FILTER_SHARP][TUNE_MASK] == 100);
}

static void graphics_other_section_ignored(void)
{
    const char *name = "graphics_other_section_ignored";
    struct port_settings s = gloaded("[video]\nfilter = sharp\n[other]\nfilter = sharp\n");
    CHECK(s.graphics.filter == FILTER_OFF);
}

static void graphics_save_keeps_lines(void)
{
    const char *name = "graphics_save_keeps_lines";
    const char *old = "; mine\n[video]\naspect = 4:3\nfps = 30\n[other]\nx = 1\n# end\n";
    struct port_settings s = made(0), back;
    put(old);
    s.graphics.filter = FILTER_SHARP;
    s.graphics.tune[FILTER_SHARP][TUNE_SCANLINES] = 80;
    CHECK(settings_ini_save(PATH, &s) == 1);
    CHECK(settings_ini_load(PATH, &back) == 1);
    CHECK(back.graphics.filter == FILTER_SHARP);
    CHECK(back.graphics.tune[FILTER_SHARP][TUNE_SCANLINES] == 80);
    slurp_back();
    CHECK(starts(old));
}

static void graphics_save_round_trip(void)
{
    const char *name = "graphics_save_round_trip";
    struct port_settings s = made(1), back;
    put("[video]\naspect = 4:3\n");
    s.graphics.filter = FILTER_SHADOW_MASK;
    for (int f = FILTER_TRINITRON; f < FILTERS; f++)
        for (int r = 0; r < TUNES; r++)
            if (filter_has(f, r))
                s.graphics.tune[f][r] = r == TUNE_LINES ? (f & 1 ? 480 : 240) : f * 10 + r * 10;
    CHECK(settings_ini_save(PATH, &s) == 1);
    CHECK(settings_ini_load(PATH, &back) == 1);
    CHECK(back.wide == 1);
    CHECK(back.graphics.filter == FILTER_SHADOW_MASK);
    for (int f = FILTER_TRINITRON; f < FILTERS; f++)
        for (int r = 0; r < TUNES; r++)
            if (filter_has(f, r))
                CHECK(back.graphics.tune[f][r] == s.graphics.tune[f][r]);
}

static int occurrences(const char *hay, const char *needle)
{
    int n = 0;
    for (const char *p = hay; (p = strstr(p, needle)); p++)
        n++;
    return n;
}

static void graphics_save_rewrites_in_place(void)
{
    const char *name = "graphics_save_rewrites_in_place";
    struct port_settings s = made(0);
    put("[graphics]\nfilter = off\nsharp.lines = 240\n[video]\naspect = 4:3\n");
    s.graphics.filter = FILTER_SHARP;
    s.graphics.tune[FILTER_SHARP][TUNE_LINES] = 480;
    CHECK(settings_ini_save(PATH, &s) == 1);
    slurp_back();
    CHECK(occurrences(got, "filter =") == 1);
    CHECK(occurrences(got, "sharp.lines =") == 1);
    CHECK(starts("[graphics]\nfilter = sharp\nsharp.lines = 480\n"));
    CHECK(occurrences(got, "[graphics]") == 1);
    CHECK(strstr(got, "[video]\naspect = 4:3\n") != NULL);
}

static void graphics_save_new_file(void)
{
    const char *name = "graphics_save_new_file";
    struct port_settings s = made(1), back;
    remove(PATH);
    s.graphics.filter = FILTER_TRINITRON;
    CHECK(settings_ini_save(PATH, &s) == 1);
    CHECK(settings_ini_load(PATH, &back) == 1);
    CHECK(back.wide == 1);
    CHECK(back.graphics.filter == FILTER_TRINITRON);
    slurp_back();
    char *v = strstr(got, "[video]"), *g = strstr(got, "[graphics]");
    CHECK(v && g && v < g);
    CHECK(occurrences(got, "sharp.curve") == 0);
    CHECK(occurrences(got, "off.") == 0);
}

static void graphics_save_no_trailing_newline(void)
{
    const char *name = "graphics_save_no_trailing_newline";
    struct port_settings s = made(0), back;
    put("[graphics]\nfilter = off");
    s.graphics.filter = FILTER_SHARP;
    CHECK(settings_ini_save(PATH, &s) == 1);
    CHECK(settings_ini_load(PATH, &back) == 1);
    CHECK(back.graphics.filter == FILTER_SHARP);
}

/* the start's choice: with no file, every filter's defaults, never zeros */
static void start_no_file_is_defaults(void)
{
    const char *name = "start_no_file_is_defaults";
    struct filter_choice c;
    memset(&c, 0, sizeof c);
    filter_start_choice(&c, NULL, -1, NULL);
    CHECK(c.filter == FILTER_OFF);
    CHECK(c.tune[FILTER_TRINITRON][TUNE_SCANLINES] == 50);
    CHECK(c.tune[FILTER_TRINITRON][TUNE_LINES] == 240);
}

/* a file whose filter is Off (or a v0.1.0 file) still gives every filter's
 * tuning, the file's own where it has them */
static void start_file_off_keeps_tunes(void)
{
    const char *name = "start_file_off_keeps_tunes";
    struct port_settings s = gloaded("[graphics]\nfilter = off\nslot-mask.scanlines = 80\n");
    struct port_settings old = gloaded("[video]\naspect = 4:3\n");
    struct filter_choice c;
    filter_start_choice(&c, &s.graphics, -1, NULL);
    CHECK(c.filter == FILTER_OFF);
    CHECK(c.tune[FILTER_SLOT_MASK][TUNE_SCANLINES] == 80);
    CHECK(c.tune[FILTER_TRINITRON][TUNE_MASK] == 40);
    filter_start_choice(&c, &old.graphics, -1, NULL);
    CHECK(c.filter == FILTER_OFF);
    CHECK(c.tune[FILTER_TRINITRON][TUNE_SCANLINES] == 50);
    CHECK(c.tune[FILTER_TRINITRON][TUNE_LINES] == 240);
}

/* run.txt's filter wins over the file's: its own tuning from the defaults
 * and the given values, the other filters' as the file has them */
static void start_given_overrides_file(void)
{
    const char *name = "start_given_overrides_file";
    struct port_settings s =
        gloaded("[graphics]\nfilter = sharp\nsharp.mask = 90\ntrinitron.scanlines = 10\n");
    int given[TUNES] = {70, -1, -1, 120, 480};
    struct filter_choice c;
    filter_start_choice(&c, &s.graphics, FILTER_TRINITRON, given);
    CHECK(c.filter == FILTER_TRINITRON);
    CHECK(c.tune[FILTER_TRINITRON][TUNE_SCANLINES] == 70);
    CHECK(c.tune[FILTER_TRINITRON][TUNE_MASK] == 40);
    CHECK(c.tune[FILTER_TRINITRON][TUNE_BRIGHTNESS] == 100);
    CHECK(c.tune[FILTER_TRINITRON][TUNE_LINES] == 480);
    CHECK(c.tune[FILTER_SHARP][TUNE_MASK] == 90);
    filter_start_choice(&c, &s.graphics, FILTER_OFF, NULL);
    CHECK(c.filter == FILTER_OFF);
    CHECK(c.tune[FILTER_SHARP][TUNE_MASK] == 90);
}

static void controls_missing_are_defaults(void)
{
    const char *name = "controls_missing_are_defaults";
    struct port_settings s, want = made(0);
    put("[video]\naspect = 4:3\n");
    CHECK(settings_ini_load(PATH, &s) == 1);
    CHECK(!memcmp(&s.controls, &want.controls, sizeof s.controls));
}

static void controls_round_trip(void)
{
    const char *name = "controls_round_trip";
    struct port_settings s = made(1), back;
    put("[video]\naspect = 4:3\n[other]\ncross = B\n");
    controls_choose(&s.controls, INPUT_CIRCLE, CONTROL_A);
    controls_choose(&s.controls, INPUT_STICK_LEFT, CONTROL_L);
    s.controls.camera = CAMERA_D_PAD;
    CHECK(settings_ini_save(PATH, &s) == 1);
    CHECK(settings_ini_load(PATH, &back) == 1);
    CHECK(!memcmp(&s.controls, &back.controls, sizeof s.controls));
    slurp_back();
    CHECK(strstr(got, "[other]\ncross = B\n"));
    CHECK(strstr(got, "circle = A\n") && strstr(got, "right_stick_left = none\n"));
}

static void hud_round_trip(void)
{
    const char *name = "hud_round_trip";
    struct port_settings s = made(1), back;

    s.hud = (struct hud_choice){.vmu = 1, .color = VMU_NIGHT, .stats = 0, .visible = 30, .upright = 1, .skin = "violet", .side_skin = "my-own_2", .zoom = 5, .x = 700, .y = 90};
    put("[video]\naspect = 4:3\n");
    CHECK(settings_ini_save(PATH, &s) && settings_ini_load(PATH, &back));
    CHECK(!memcmp(&s.hud, &back.hud, sizeof s.hud));
    put("[hud]\nvmu = maybe\nvmu_colors = plaid\nchao_stats = OFF\n");
    settings_ini_load(PATH, &back);
    CHECK(back.hud.vmu == 1 && back.hud.color == VMU_LCD && back.hud.stats == 0);
    /* its own place, and an older file's, is written and read as none */
    s.hud = (struct hud_choice){.stats = 1, .skin = "vmu", .side_skin = "off"};
    CHECK(settings_ini_save(PATH, &s) && settings_ini_load(PATH, &back) && !memcmp(&s.hud, &back.hud, sizeof s.hud));
    put("[hud]\nvmu_visible = 5\nvmu_size = 11\nvmu_x = -4\nvmu_y = 9999\n");
    CHECK(settings_ini_load(PATH, &back) && !back.hud.visible && !back.hud.zoom && !back.hud.x && !back.hud.y);
}

static void downloads_round_trip(void)
{
    const char *name = "downloads_round_trip";
    struct port_settings s = made(1), back;

    downloads_defaults(&s.downloads);
    put("[video]\naspect = 4:3\n");
    CHECK(settings_ini_save(PATH, &s));
    slurp_back();
    CHECK(!strstr(got, "downloads")); /* who has none reads of none */
    strcpy(s.downloads.event, "My event 2");
    s.downloads.voice = DOWNLOAD_VOICE_RANDOM;
    CHECK(settings_ini_save(PATH, &s) && settings_ini_load(PATH, &back) && !memcmp(&s.downloads, &back.downloads, sizeof s.downloads));
    slurp_back();
    CHECK(strstr(got, "[downloads]\nevent = My event 2\nvoice = random\n"));
    downloads_defaults(&s.downloads);
    CHECK(settings_ini_save(PATH, &s) && settings_ini_load(PATH, &back) && !memcmp(&s.downloads, &back.downloads, sizeof s.downloads));
    slurp_back();
    CHECK(strstr(got, "event = off\nvoice = off\n"));
    put("[downloads]\nvoice = Amy\nvoice = nobody\nevent =\n");
    CHECK(settings_ini_load(PATH, &back) && back.downloads.voice == 4 && !strcmp(back.downloads.event, "off"));
}

static void controls_bad_values(void)
{
    const char *name = "controls_bad_values";
    struct port_settings s, want = made(0);
    put("[controls]\ncross = Z\nright_stick_up = a\nnothing = B\n");
    settings_ini_load(PATH, &s);
    CHECK(s.controls.to[INPUT_CROSS] == CONTROL_A && s.controls.to[INPUT_STICK_UP] == CONTROL_A);
    /* no input left for A: all the defaults */
    put("[controls]\ncross = B\n");
    settings_ini_load(PATH, &s);
    CHECK(!memcmp(&s.controls, &want.controls, sizeof s.controls));
}

int main(void)
{
    void (*tests[])(void) = {missing_file_is_4_3, reads_16_9, spacing_crlf_comment, unknown_value_is_4_3,
                             key_outside_video_ignored, save_keeps_other_lines, save_adds_section,
                             save_adds_key_to_section, save_keeps_crlf, save_new_file_round_trip,
                             new_file_format, rate_is_30_unless_60_is_asked, duplicate_aspect_last_wins, save_over_existing,
                             bom_is_skipped, names_ignore_case, hash_is_a_comment,
                             graphics_missing, graphics_read, graphics_bad_values,
                             graphics_other_section_ignored, graphics_save_keeps_lines,
                             graphics_save_round_trip, graphics_save_rewrites_in_place,
                             graphics_save_new_file, graphics_save_no_trailing_newline,
                             start_no_file_is_defaults, start_file_off_keeps_tunes,
                             start_given_overrides_file,
                             controls_missing_are_defaults, controls_round_trip, hud_round_trip, downloads_round_trip, controls_bad_values};
    for (count = 0; count < (int)(sizeof tests / sizeof *tests); count++)
        tests[count]();
    remove(PATH);
    printf("settings_ini: %d tests, %d failures\n", count, failures);
    return failures != 0;
}
