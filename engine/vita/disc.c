/* see disc.h. what a dump may lack is found here, before the game reads it: later, a file that isn't there is only a
 * line in the log. a .gdi's rows give a track's number, first sector, kind (4 data), sector size and file, the name in
 * quotes where it has spaces. only the data track at sector 45000 is read, so no other file has to be there */
#include "disc.h"

#include <dirent.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

#include "../sa1/words.h"

#define RAW 2352
#define HEAD 16
#define FIRST 45000
#define VOLUME 16 /* the volume's own sector, from the track's first */
#define PRODUCT "MK-5100050"
#define VERSION "V1.003"

struct row {
    unsigned number, first, kind, sector;
};

/* a .gdi's row for a track and the track's file, or 0 for another line */
static int row_read(char *line, struct row *row, char *name, size_t size)
{
    int used = 0;
    char *at;

    if (sscanf(line, "%u %u %u %u %n", &row->number, &row->first, &row->kind, &row->sector, &used) != 4) {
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
    struct row row;
    FILE *in;
    int has = 0;

    snprintf(name, name_size, "%s", gdi);
    snprintf(path, sizeof path, "%s/%s", folder, gdi);
    if (!(in = fopen(path, "r"))) {
        return DISC_BAD_GDI;
    }
    while (!has && fgets(line, sizeof line, in)) {
        has = row_read(line, &row, file, sizeof file) && row.first == FIRST && row.kind == 4;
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
    const char *const whole = tr("Copy your whole disc dump to\nux0:data/sonicadventure/disk/\n"
                                     "(the .gdi and every track file).");

    switch (found) {
    case DISC_READY:
        *words = 0;
        break;
    case DISC_NO_FOLDER:
        snprintf(words, size, tr("The game disc is missing.\n\n%s"), whole);
        break;
    case DISC_NO_GDI:
        snprintf(words, size, tr("The disc folder has no .gdi file in it.\n\n%s"), whole);
        break;
    case DISC_BAD_GDI:
        snprintf(words, size, tr("%.80s doesn't list the game's data track.\n\n%s"), name, whole);
        break;
    case DISC_NO_TRACK:
        snprintf(words, size, tr("A part of the game disc is missing:\n%.80s\n\n%s"), name, whole);
        break;
    case DISC_CUT:
        snprintf(words, size, tr("A part of the game disc isn't complete:\n%.80s\n\n%s"), name,
                 whole);
        break;
    case DISC_UNREADABLE:
        snprintf(words, size,
                 tr("The game disc can't be read:\n%.80s\n\nIt has to be a .gdi dump with\n2352-byte sectors, in\n"
                 "ux0:data/sonicadventure/disk/"),
                 name);
        break;
    case DISC_OTHER:
        snprintf(words, size,
                 tr("This is another disc: %.40s.\n\nThe port needs the European Sonic Adventure,\n" PRODUCT " " VERSION
                 ", in\nux0:data/sonicadventure/disk/"),
                 name);
        break;
    }
}

#define ROWS 99
/* the pause before a track may lie in no file, so a track may end this many sectors before the next one starts */
#define PAUSE 300

static long long size_of(const char *folder, const char *name)
{
    char path[600];
    long long size;
    FILE *file;

    snprintf(path, sizeof path, "%s/%s", folder, name);
    if (!(file = fopen(path, "rb"))) {
        return -1;
    }
    size = fseek(file, 0, SEEK_END) ? -1 : ftell(file);
    fclose(file);
    return size;
}

static void gdi_list(const char *folder, const char *gdi, FILE *to)
{
    static struct row rows[ROWS];
    static char files[ROWS][128];
    char path[600], line[400];
    int count = 0;
    FILE *in;

    snprintf(path, sizeof path, "%s/%s", folder, gdi);
    if (!(in = fopen(path, "r"))) {
        fprintf(to, "disc: %s can't be opened\n", gdi);
        return;
    }
    while (count < ROWS && fgets(line, sizeof line, in)) {
        count += row_read(line, &rows[count], files[count], sizeof files[count]);
    }
    fclose(in);
    fprintf(to, "disc: %s lists %d tracks\n", gdi, count);
    for (int i = 0; i < count; i++) {
        long long size = size_of(folder, files[i]);
        long long sectors = rows[i].sector ? size / rows[i].sector : 0;
        /* the disc's two areas lie apart, so the track before the data track's area ends anywhere */
        long long room = i + 1 < count && rows[i + 1].first != FIRST ? (long long)rows[i + 1].first - rows[i].first : 0;

        fprintf(to, "disc: track %u at %u, %s: ", rows[i].number, rows[i].first, files[i]);
        if (size < 0) {
            fprintf(to, "MISSING\n");
        } else if (!sectors || size % rows[i].sector) {
            fprintf(to, "DAMAGED, %lld bytes aren't whole sectors of %u\n", size, rows[i].sector);
        } else if (sectors < room - PAUSE) {
            fprintf(to, "CUT SHORT, %lld sectors of %lld\n", sectors, room);
        } else {
            fprintf(to, "ok, %lld sectors\n", sectors);
        }
    }
}

void disc_list(const char *folder, FILE *to)
{
    DIR *dir = opendir(folder);
    struct dirent *entry;
    int files = 0;

    if (!dir) {
        fprintf(to, "disc: no folder %s\n", folder);
        return;
    }
    while ((entry = readdir(dir))) {
        if (entry->d_name[0] != '.' && ++files <= ROWS) {
            fprintf(to, "disc: file %s, %lld bytes\n", entry->d_name, size_of(folder, entry->d_name));
        }
    }
    fprintf(to, "disc: %d files in %s\n", files, folder);
    rewinddir(dir);
    while ((entry = readdir(dir))) {
        size_t length = strlen(entry->d_name);

        if (length >= 5 && !strcasecmp(entry->d_name + length - 4, ".gdi")) {
            gdi_list(folder, entry->d_name, to);
        }
    }
    closedir(dir);
}
