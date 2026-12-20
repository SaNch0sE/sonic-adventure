/* settings.ini's reading and its rewrite in place, on files under
 * build/engine/tests, as the panel's file is */
#include "settings_ini.h"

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
    struct port_settings s = {1};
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
    struct port_settings s = {1};
    put("; hi\n[video]\naspect = 4:3 ; c\nfoo = 1\n[x]\ny=2\n");
    CHECK(settings_ini_save(PATH, &s) == 1);
    slurp_back();
    CHECK(!strcmp(got, "; hi\n[video]\naspect = 16:9 ; c\nfoo = 1\n[x]\ny=2\n"));
}

static void save_adds_section(void)
{
    const char *name = "save_adds_section";
    struct port_settings s = {1};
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
    struct port_settings s = {1};
    put("[video]\nfoo = 1\n[x]\ny=2\n");
    CHECK(settings_ini_save(PATH, &s) == 1);
    slurp_back();
    CHECK(!strcmp(got, "[video]\nfoo = 1\naspect = 16:9\n[x]\ny=2\n"));
}

static void save_keeps_crlf(void)
{
    const char *name = "save_keeps_crlf";
    struct port_settings s = {0};
    put("[video]\r\naspect=16:9 ; m\r\n");
    CHECK(settings_ini_save(PATH, &s) == 1);
    slurp_back();
    CHECK(!strcmp(got, "[video]\r\naspect=4:3 ; m\r\n"));
}

static void save_new_file_round_trip(void)
{
    const char *name = "save_new_file_round_trip";
    struct port_settings s = {1}, back;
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
    struct port_settings s = {0};
    remove(PATH);
    CHECK(settings_ini_save(PATH, &s) == 1);
    slurp_back();
    CHECK(!strcmp(got, "; Sonic Adventure (Vita) settings. The in-game menu (Select) writes this file.\n"
                       "[video]\naspect = 4:3        ; 4:3 (original) or 16:9\n"));
    s.wide = 1;
    remove(PATH);
    CHECK(settings_ini_save(PATH, &s) == 1);
    slurp_back();
    CHECK(!strcmp(got, "; Sonic Adventure (Vita) settings. The in-game menu (Select) writes this file.\n"
                       "[video]\naspect = 16:9        ; 4:3 (original) or 16:9\n"));
}

static void duplicate_aspect_last_wins(void)
{
    const char *name = "duplicate_aspect_last_wins";
    struct port_settings s = {0}, back;
    put("[video]\naspect = 4:3\naspect = 16:9\n");
    CHECK(settings_ini_load(PATH, &back) == 1);
    CHECK(back.wide == 1);
    CHECK(settings_ini_save(PATH, &s) == 1);
    slurp_back();
    CHECK(!strcmp(got, "[video]\naspect = 4:3\naspect = 4:3\n"));
    CHECK(settings_ini_load(PATH, &back) == 1);
    CHECK(back.wide == 0);
}

static void save_over_existing(void)
{
    const char *name = "save_over_existing";
    struct port_settings s = {1}, back;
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
    struct port_settings s = {0};
    int wide;
    CHECK(loaded("\xEF\xBB\xBF[video]\naspect = 16:9\n", &wide) == 1);
    CHECK(wide == 1);
    CHECK(settings_ini_save(PATH, &s) == 1);
    slurp_back();
    CHECK(!strcmp(got, "\xEF\xBB\xBF[video]\naspect = 4:3\n"));
}

static void names_ignore_case(void)
{
    const char *name = "names_ignore_case";
    struct port_settings s = {0};
    int wide;
    CHECK(loaded("[Video]\nAspect = 16:9\n", &wide) == 1);
    CHECK(wide == 1);
    CHECK(settings_ini_save(PATH, &s) == 1);
    slurp_back();
    CHECK(!strcmp(got, "[Video]\nAspect = 4:3\n"));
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

int main(void)
{
    void (*tests[])(void) = {missing_file_is_4_3, reads_16_9, spacing_crlf_comment, unknown_value_is_4_3,
                             key_outside_video_ignored, save_keeps_other_lines, save_adds_section,
                             save_adds_key_to_section, save_keeps_crlf, save_new_file_round_trip,
                             new_file_format, duplicate_aspect_last_wins, save_over_existing,
                             bom_is_skipped, names_ignore_case, hash_is_a_comment};
    for (count = 0; count < (int)(sizeof tests / sizeof *tests); count++)
        tests[count]();
    remove(PATH);
    printf("settings_ini: %d tests, %d failures\n", count, failures);
    return failures != 0;
}
