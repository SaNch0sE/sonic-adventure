/* see disc.h. what a dump may lack is found here, before the game reads it: later, a file that isn't there is only a
 * line in the log. a .gdi's rows give a track's number, first sector, kind (4 data), sector size and file, the name in
 * quotes where it has spaces. only the data track at sector 45000 is read, so no other file has to be there */
#include "disc.h"

#include <dirent.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

#define RAW 2352
#define HEAD 16
#define FIRST 45000
#define VOLUME 16 /* the volume's own sector, from the track's first */
#define PRODUCT "MK-5100050"
#define VERSION "V1.003"

/* the file of a row for the data track, or 0 for another row */
static int track_named(char *line, char *name, size_t size)
{
    unsigned number, first, kind, sector;
    int used = 0;
    char *at;

    if (sscanf(line, "%u %u %u %u %n", &number, &first, &kind, &sector, &used) != 4 || first != FIRST || kind != 4) {
        return 0;
    }
    at = line + used;
    if (*at == '"') {
        at++;
        at[strcspn(at, "\"\r\n")] = 0;
    } else {
        at[strcspn(at, " \t\r\n")] = 0;
    }
    snprintf(name, size, "%s", at);
    return *name != 0;
}

/* length bytes of a header's field, without the spaces that fill it */
static void field(char *to, const uint8_t *from, size_t length)
{
    memcpy(to, from, length);
    while (length && to[length - 1] == ' ') {
        length--;
    }
    to[length] = 0;
}

static enum disc_found track_holds(FILE *track, char *name, size_t size)
{
    uint8_t boot[128], volume[128];
    char product[11], version[7];
    uint32_t sectors;
    long bytes;

    if (fseek(track, 0, SEEK_END) || (bytes = ftell(track)) < 0) {
        return DISC_UNREADABLE;
    }
    if (bytes < (long)(VOLUME + 1) * RAW) {
        return DISC_CUT;
    }
    if (fseek(track, HEAD, SEEK_SET) || fread(boot, sizeof boot, 1, track) != 1 ||
        fseek(track, (long)VOLUME * RAW + HEAD, SEEK_SET) || fread(volume, sizeof volume, 1, track) != 1 ||
        memcmp(boot, "SEGA SEGAKATANA", 15) != 0 || memcmp(volume + 1, "CD001", 5) != 0) {
        return DISC_UNREADABLE;
    }
    field(product, boot + 64, 10);
    field(version, boot + 74, 6);
    if (strcmp(product, PRODUCT) != 0 || strcmp(version, VERSION) != 0) {
        snprintf(name, size, "%s %s", product, version);
        return DISC_OTHER;
    }
    sectors = volume[80] | volume[81] << 8 | volume[82] << 16 | (uint32_t)volume[83] << 24;
    return (uint32_t)(bytes / RAW) < sectors ? DISC_CUT : DISC_READY;
}

static enum disc_found gdi_holds(const char *folder, const char *gdi, char *track, size_t track_size, char *name,
                                 size_t name_size)
{
    char path[600], line[400], file[256];
    enum disc_found found;
    FILE *in;
    int has = 0;

    snprintf(name, name_size, "%s", gdi);
    snprintf(path, sizeof path, "%s/%s", folder, gdi);
    if (!(in = fopen(path, "r"))) {
        return DISC_BAD_GDI;
    }
    while (!has && fgets(line, sizeof line, in)) {
        has = track_named(line, file, sizeof file);
    }
    fclose(in);
    if (!has) {
        return DISC_BAD_GDI;
    }
    snprintf(name, name_size, "%s", file);
    snprintf(path, sizeof path, "%s/%s", folder, file);
    if (!(in = fopen(path, "rb"))) {
        return DISC_NO_TRACK;
    }
    found = track_holds(in, name, name_size);
    fclose(in);
    if (found == DISC_READY) {
        snprintf(track, track_size, "%s", path);
        *name = 0;
    }
    return found;
}

enum disc_found disc_find(const char *folder, char *track, size_t track_size, char *name, size_t name_size)
{
    enum disc_found first = DISC_NO_GDI;
    DIR *dir = opendir(folder);
    struct dirent *entry;

    *name = 0;
    if (!dir) {
        return DISC_NO_FOLDER;
    }
    while ((entry = readdir(dir))) {
        size_t length = strlen(entry->d_name);
        char said[256];
        enum disc_found found;

        if (length < 5 || strcasecmp(entry->d_name + length - 4, ".gdi") != 0) {
            continue;
        }
        found = gdi_holds(folder, entry->d_name, track, track_size, said, sizeof said);
        if (found == DISC_READY || first == DISC_NO_GDI) {
            first = found;
            snprintf(name, name_size, "%s", said);
        }
        if (found == DISC_READY) {
            break;
        }
    }
    closedir(dir);
    return first;
}

void disc_tell(enum disc_found found, const char *name, char *words, size_t size)
{
    /* the system's dialog holds 8 lines of about 45 letters */
    static const char *const whole = "Copy your whole disc dump to\nux0:data/sonicadventure/disk/\n"
                                     "(the .gdi and every track file).";

    switch (found) {
    case DISC_READY:
        *words = 0;
        break;
    case DISC_NO_FOLDER:
        snprintf(words, size, "The game disc is missing.\n\n%s", whole);
        break;
    case DISC_NO_GDI:
        snprintf(words, size, "The disc folder has no .gdi file in it.\n\n%s", whole);
        break;
    case DISC_BAD_GDI:
        snprintf(words, size, "%.80s doesn't list the game's data track.\n\n%s", name, whole);
        break;
    case DISC_NO_TRACK:
        snprintf(words, size, "A part of the game disc is missing:\n%.80s\n\n%s", name, whole);
        break;
    case DISC_CUT:
        snprintf(words, size, "A part of the game disc isn't complete:\n%.80s\n\n%s", name,
                 whole);
        break;
    case DISC_UNREADABLE:
        snprintf(words, size,
                 "The game disc can't be read:\n%.80s\n\nIt has to be a .gdi dump with\n2352-byte sectors, in\n"
                 "ux0:data/sonicadventure/disk/",
                 name);
        break;
    case DISC_OTHER:
        snprintf(words, size,
                 "This is another disc: %.40s.\n\nThe port needs the European Sonic Adventure,\n" PRODUCT " " VERSION
                 ", in\nux0:data/sonicadventure/disk/",
                 name);
        break;
    }
}
