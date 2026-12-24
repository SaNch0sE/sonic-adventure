/* vita_disc DIR: disc.c on small dumps made in DIR, one for each thing that can be wrong with a dump, and a good one */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "disc.h"

#define RAW 2352
#define SECTORS 40

static int bad;
static char at[512];

static void put(const char *name, const void *from, size_t size)
{
    char path[1024];
    FILE *f;

    snprintf(path, sizeof path, "%s/%s", at, name);
    if (!(f = fopen(path, "wb")) || fwrite(from, 1, size, f) != size || fclose(f)) {
        perror(path);
        exit(2);
    }
}

static void gdi(const char *name, const char *text)
{
    put(name, text, strlen(text));
}

/* a data track of SECTORS raw sectors: the boot header of a product, and a volume that says it has `says` sectors */
static void data(const char *name, const char *product, unsigned says, int sectors)
{
    static unsigned char raw[SECTORS * RAW];
    unsigned char *volume = raw + 16 * RAW + 16;

    memset(raw, 0, sizeof raw);
    memcpy(raw + 16, "SEGA SEGAKATANA SEGA ENTERPRISES", 32);
    memcpy(raw + 16 + 64, product, strlen(product));
    memcpy(volume, "\1CD001", 6);
    volume[80] = (unsigned char)says;
    put(name, raw, (size_t)sectors * RAW);
}

static void folder(const char *root, const char *name)
{
    snprintf(at, sizeof at, "%s/%s", root, name);
    mkdir(at, 0777);
}

static void want(enum disc_found wanted, const char *names, const char *file)
{
    char track[1024] = "", name[256], words[512], path[1024];
    enum disc_found found = disc_find(at, track, sizeof track, name, sizeof name);

    if (found != wanted || strcmp(name, names)) {
        printf("%s: found %d \"%s\", not %d \"%s\"\n", at, found, name, wanted, names);
        bad++;
    }
    if (file) {
        snprintf(path, sizeof path, "%s/%s", at, file);
        if (strcmp(track, path)) {
            printf("%s: the track is %s\n", at, track);
            bad++;
        }
    }
    if (found != DISC_READY) {
        disc_tell(found, name, words, sizeof words);
        /* a system dialog takes 511 bytes */
        if (strlen(words) < 40 || strlen(words) > 400 || (*names && !strstr(words, names))) {
            printf("%s: says \"%s\"\n", at, words);
            bad++;
        }
    }
}

/* the log's list of the folder says each of these, up to a NULL */
static void lists(const char *const *says)
{
    static char text[8192];
    FILE *to = tmpfile();

    disc_list(at, to);
    rewind(to);
    text[fread(text, 1, sizeof text - 1, to)] = 0;
    fclose(to);
    for (; *says; says++) {
        if (!strstr(text, *says)) {
            printf("%s: the list lacks \"%s\":\n%s", at, *says, text);
            bad++;
        }
    }
}
#define LISTS(...) lists((const char *const[]){__VA_ARGS__, NULL})

#define GOOD "MK-5100050V1.003"
#define ROWS "3\n1 0 4 2352 track01.bin 0\n2 11511 0 2352 track02.raw 0\n"

int main(int argc, char **argv)
{
    const char *root = argc > 1 ? argv[1] : ".";

    snprintf(at, sizeof at, "%s/none", root);
    want(DISC_NO_FOLDER, "", NULL);
    LISTS("disc: no folder ");
    folder(root, "empty");
    want(DISC_NO_GDI, "", NULL);
    /* the tracks without their .gdi */
    folder(root, "tracks");
    data("track03.bin", GOOD, SECTORS, SECTORS);
    want(DISC_NO_GDI, "", NULL);
    folder(root, "rows");
    gdi("disc.gdi", ROWS);
    want(DISC_BAD_GDI, "disc.gdi", NULL);
    folder(root, "lacks");
    gdi("disc.gdi", ROWS "3 45000 4 2352 track03.bin 0\n");
    want(DISC_NO_TRACK, "track03.bin", NULL);
    folder(root, "good");
    gdi("disc.gdi", ROWS "3 45000 4 2352 track03.bin 0\n");
    data("track03.bin", GOOD, SECTORS, SECTORS);
    want(DISC_READY, "", "track03.bin");
    folder(root, "quoted");
    gdi("My Disc.GDI", ROWS "3 45000 4 2352 \"Sonic (Track 3).bin\" 0\r\n");
    data("Sonic (Track 3).bin", GOOD, SECTORS, SECTORS);
    want(DISC_READY, "", "Sonic (Track 3).bin");
    /* a copy that stopped: after the volume, and before it */
    folder(root, "cut");
    gdi("disc.gdi", ROWS "3 45000 4 2352 track03.bin 0\n");
    data("track03.bin", GOOD, SECTORS, SECTORS - 1);
    want(DISC_CUT, "track03.bin", NULL);
    folder(root, "short");
    gdi("disc.gdi", ROWS "3 45000 4 2352 track03.bin 0\n");
    data("track03.bin", GOOD, SECTORS, 3);
    want(DISC_CUT, "track03.bin", NULL);
    folder(root, "zeros");
    gdi("disc.gdi", ROWS "3 45000 4 2352 track03.bin 0\n");
    {
        static char zeros[SECTORS * RAW];

        put("track03.bin", zeros, sizeof zeros);
    }
    want(DISC_UNREADABLE, "track03.bin", NULL);
    folder(root, "usa");
    gdi("disc.gdi", ROWS "3 45000 4 2352 track03.bin 0\n");
    data("track03.bin", "MK-51000  V1.005", SECTORS, SECTORS);
    want(DISC_OTHER, "MK-51000 V1.005", NULL);
    /* a second .gdi that doesn't work leaves the first that does */
    folder(root, "two");
    gdi("a.gdi", ROWS "3 45000 4 2352 gone.bin 0\n");
    gdi("b.gdi", ROWS "3 45000 4 2352 track03.bin 0\n");
    data("track03.bin", GOOD, SECTORS, SECTORS);
    want(DISC_READY, "", "track03.bin");
    /* the list: a track that is there, one that isn't, one cut short, one of no whole sectors, and one that ends a pause
     * before the next */
    folder(root, "list");
    gdi("disc.gdi", ROWS "3 45000 4 2352 track03.bin 0\n4 45040 0 2352 track04.raw 0\n5 46000 0 2352 \"track 05.raw\" 0\n"
                    "6 46100 0 2352 track06.raw 0\n");
    data("track03.bin", GOOD, SECTORS, SECTORS);
    data("track04.raw", GOOD, SECTORS, SECTORS);
    data("track 05.raw", GOOD, SECTORS, SECTORS);
    gdi("track06.raw", "torn");
    LISTS("disc: file track03.bin, 94080 bytes\n", "disc: 5 files in ", "disc: disc.gdi lists 6 tracks\n",
          "disc: track 1 at 0, track01.bin: MISSING\n", "disc: track 3 at 45000, track03.bin: ok, 40 sectors\n",
          "disc: track 4 at 45040, track04.raw: CUT SHORT, 40 sectors of 960\n",
          "disc: track 5 at 46000, track 05.raw: ok, 40 sectors\n",
          "disc: track 6 at 46100, track06.raw: DAMAGED, 4 bytes aren't whole sectors of 2352\n");
    /* the real dump, where one is given */
    if (argc > 2) {
        snprintf(at, sizeof at, "%s", argv[2]);
        want(DISC_READY, "", NULL);
    }
    printf("vita_disc: %d bad\n", bad);
    return bad != 0;
}
