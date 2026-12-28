/* the player's backups of the memory card: see native.h. a file's name has the
 * date first, so that a new name for it, or a copy of it, keeps its place in
 * the list. the folder is read for each list, so files put there by hand, or
 * taken away, are no trouble */
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include "card.h"
#include "native.h"

#ifdef _WIN32
#include <direct.h>
#define mkdir(path, mode) _mkdir(path)
#endif

#define END ".bin"
#define DATE "%Y-%m-%d_%H-%M-%S"
#define DATE_LENGTH 19
/* how many of the copies a switch makes stay */
#define SWITCHES 3
#define PATH (FILENAME_MAX + NATIVE_BACKUP_FILE)

static uint8_t chosen[CARD_BYTES], other[CARD_BYTES];

static void library_clock(const time_t *at, struct tm *local)
{
    struct tm *told = localtime(at);

    if (told) {
        *local = *told;
    }
}
void (*native_clock)(const time_t *at, struct tm *local) = library_clock;

/* the folder's path, or that of file in it. 0 where it is too long */
static int path_in(const char *file, char *path, size_t size)
{
    const char *card = native_card_path();
    const char *slash = card ? strrchr(card, '/') : NULL;
    int length = snprintf(path, size, "%.*ssaves%s%s",
                          slash ? (int)(slash - card + 1) : 0, card ? card : "",
                          *file ? "/" : "", file);

    return card && length > 0 && (size_t)length < size;
}

static int path_of(const struct native_backup *backup, char *path, size_t size)
{
    int length;

    if (!backup->automatic) {
        return path_in(backup->file, path, size);
    }
    length = snprintf(path, size, "%s.old", native_card_path());
    return length > 0 && (size_t)length < size;
}

/* the date that file's name starts with, into when. 0 where it has none */
static int dated(const char *file, struct tm *when)
{
    struct tm read = {0};
    int length = 0;

    if (strlen(file) <= DATE_LENGTH || file[DATE_LENGTH] != ' ' ||
        sscanf(file, "%4d-%2d-%2d_%2d-%2d-%2d%n", &read.tm_year, &read.tm_mon,
               &read.tm_mday, &read.tm_hour, &read.tm_min, &read.tm_sec,
               &length) != 6 ||
        length != DATE_LENGTH || read.tm_mon < 1 || read.tm_mon > 12 ||
        read.tm_mday < 1 || read.tm_mday > 31 || read.tm_hour < 0 ||
        read.tm_hour > 23 || read.tm_min < 0 || read.tm_min > 59 ||
        read.tm_sec < 0 || read.tm_sec > 60) {
        return 0;
    }
    read.tm_year -= 1900;
    read.tm_mon--;
    *when = read;
    return 1;
}

/* the time the file at path was last written */
static int written(const char *path, struct tm *when)
{
    struct stat told;

    if (stat(path, &told) || !S_ISREG(told.st_mode)) {
        return 0;
    }
    native_clock(&told.st_mtime, when);
    return 1;
}

/* the newest first, and of one second by name */
static int newer(const void *left, const void *right)
{
    const struct native_backup *a = left, *b = right;
    const int fields[][2] = {{a->when.tm_year, b->when.tm_year},
                             {a->when.tm_mon, b->when.tm_mon},
                             {a->when.tm_mday, b->when.tm_mday},
                             {a->when.tm_hour, b->when.tm_hour},
                             {a->when.tm_min, b->when.tm_min},
                             {a->when.tm_sec, b->when.tm_sec}};

    for (size_t i = 0; i < sizeof fields / sizeof *fields; i++) {
        if (fields[i][0] != fields[i][1]) {
            return fields[i][0] < fields[i][1] ? 1 : -1;
        }
    }
    return strcmp(a->file, b->file);
}

int native_backups(struct native_backup *list, int most)
{
    char path[PATH];
    int count = 0, first = 0;
    struct dirent *entry;
    DIR *folder;

    if (!native_card_path() || most < 1) {
        return 0;
    }
    memset(&list[0], 0, sizeof list[0]);
    list[0].automatic = 1;
    if (path_of(&list[0], path, sizeof path) &&
        written(path, &list[0].when)) {
        strcpy(list[0].name, SA_UI("Automatic: previous save", "Auto : partie précédente"));
        count = first = 1;
    }
    folder = path_in("", path, sizeof path) ? opendir(path) : NULL;
    while (folder && (entry = readdir(folder))) {
        size_t length = strlen(entry->d_name), start = 0;
        struct native_backup one = {0};

        if (length <= strlen(END) || length >= sizeof one.file ||
            strcmp(entry->d_name + length - strlen(END), END) ||
            !path_in(entry->d_name, path, sizeof path) ||
            !written(path, &one.when)) {
            continue;
        }
        if (dated(entry->d_name, &one.when)) {
            start = DATE_LENGTH + 1;
        }
        strcpy(one.file, entry->d_name);
        snprintf(one.name, sizeof one.name, "%.*s",
                 (int)(length - strlen(END) - start), entry->d_name + start);
        if (count < most) {
            list[count++] = one;
        } else if (most > first) {
            /* a full list gives up its oldest */
            int oldest = first;

            for (int i = first + 1; i < count; i++) {
                if (newer(&list[i], &list[oldest]) > 0) {
                    oldest = i;
                }
            }
            if (newer(&one, &list[oldest]) < 0) {
                list[oldest] = one;
            }
        }
    }
    if (folder) {
        closedir(folder);
    }
    qsort(list + first, (size_t)(count - first), sizeof *list, newer);
    return count;
}

int native_backup_whole(const struct native_backup *backup)
{
    char path[PATH];

    return path_of(backup, path, sizeof path) &&
           native_card_read_whole(path, other);
}

int native_backup_file(const struct native_backup *backup, const char *name,
                       uint8_t *to, uint32_t size)
{
    return native_backup_whole(backup)
               ? (int)native_card_extract(other, name, to, size)
               : -1;
}

/* name as a file's can be, into clean: 0 where nothing is left of it */
static int cleaned(const char *name, char *clean, size_t size)
{
    size_t length = 0;
    int letters = 0;

    for (const unsigned char *c = (const unsigned char *)name; *c; c++) {
        if (*c < 0x20 || *c == 0x7f || strchr("<>:\"/\\|?*", *c) ||
            (!length && *c == ' ')) {
            continue;
        }
        /* a letter's first byte is any but 10xxxxxx */
        if ((*c & 0xc0) != 0x80 && ++letters > NATIVE_BACKUP_LETTERS) {
            break;
        }
        if (length + 1 >= size) {
            break;
        }
        clean[length++] = (char)*c;
    }
    while (length && (clean[length - 1] == ' ' || clean[length - 1] == '.')) {
        length--;
    }
    clean[length] = 0;
    return length > 0;
}

/* a path for a file of when and name that no file has: a number follows the
 * name where one does. except is a file it may be */
static int free_path(const struct tm *when, const char *name,
                     const char *except, char *path, size_t size)
{
    char date[DATE_LENGTH + 1], file[NATIVE_BACKUP_FILE], number[16] = "";

    if (strftime(date, sizeof date, DATE, when) != DATE_LENGTH) {
        return 0;
    }
    for (int i = 2; i < 100; i++) {
        int length = snprintf(file, sizeof file, "%s %s%s%s", date, name,
                              number, END);

        if (length < 0 || (size_t)length >= sizeof file ||
            !path_in(file, path, size)) {
            return 0;
        }
        if ((except && !strcmp(file, except)) || access(path, F_OK)) {
            return 1;
        }
        snprintf(number, sizeof number, " %d", i);
    }
    return 0;
}

/* image as a backup */
static int kept_as(const uint8_t *image, const char *name,
                   const struct tm *when)
{
    char path[PATH], fresh[PATH + 8];

    if (!image || !path_in("", path, sizeof path)) {
        return 0;
    }
    mkdir(path, 0777);
    if (!free_path(when, name, NULL, path, sizeof path)) {
        return 0;
    }
    snprintf(fresh, sizeof fresh, "%s.new", path);
    if (!native_card_write(fresh, image)) {
        fprintf(stderr, "sa1: can't write the backup %s\n", path);
        return 0;
    }
    if (rename(fresh, path)) {
        remove(fresh);
        return 0;
    }
    fprintf(stderr, "sa1: a backup at %s\n", path);
    return 1;
}

int native_backup_make(const char *name, const struct tm *now)
{
    static struct native_backup list[NATIVE_BACKUPS];
    char clean[NATIVE_BACKUP_FILE];

    if (!name || !cleaned(name, clean, sizeof clean)) {
        int count = native_backups(list, NATIVE_BACKUPS), last = 0;

        for (int i = 0; i < count; i++) {
            int number, length = 0;

            if (sscanf(list[i].name, SA_UI("Backup %6d%n", "Copie %6d%n"), &number, &length) == 1 &&
                !list[i].name[length] && number > last) {
                last = number;
            }
        }
        snprintf(clean, sizeof clean, SA_UI("Backup %d", "Copie %d"), last + 1);
    }
    return kept_as(native_card_image(), clean, now);
}

int native_backup_rename(const struct native_backup *backup, const char *name)
{
    char clean[NATIVE_BACKUP_FILE], from[PATH], to[PATH];

    if (backup->automatic || !cleaned(name, clean, sizeof clean) ||
        !path_of(backup, from, sizeof from) ||
        !free_path(&backup->when, clean, backup->file, to, sizeof to)) {
        return 0;
    }
    /* the Vita's rename removes a file at the new name first, itself too */
    return !strcmp(from, to) || !rename(from, to);
}

int native_backup_delete(const struct native_backup *backup)
{
    char path[PATH];

    return !backup->automatic && path_of(backup, path, sizeof path) &&
           !remove(path);
}

int native_backup_use(const struct native_backup *backup, const struct tm *now)
{
    static struct native_backup list[NATIVE_BACKUPS];
    const uint8_t *card = native_card_image();
    char path[PATH];
    int count, same = 0, switches = 0;

    native_card_wait();
    if (!path_of(backup, path, sizeof path) ||
        !native_card_read_whole(path, chosen)) {
        return 0;
    }
    /* a damaged card has no image to copy, and its file stays */
    if (card) {
        same = !memcmp(card, chosen, sizeof chosen) && !backup->automatic;
        count = native_backups(list, NATIVE_BACKUPS);
        for (int i = 0; i < count && !same; i++) {
            /* the switch writes over the automatic one */
            same = !list[i].automatic &&
                   path_of(&list[i], path, sizeof path) &&
                   native_card_read_whole(path, other) &&
                   !memcmp(card, other, sizeof other);
        }
        if (!same && !kept_as(card, NATIVE_BACKUP_SWITCH, now)) {
            return 0;
        }
    }
    if (!native_card_replace(chosen)) {
        return 0;
    }
    fprintf(stderr, "sa1: the card is now the backup \"%s\"\n", backup->name);
    count = native_backups(list, NATIVE_BACKUPS);
    for (int i = 0; i < count; i++) {
        if (!strcmp(list[i].name, NATIVE_BACKUP_SWITCH) &&
            ++switches > SWITCHES && strcmp(list[i].file, backup->file)) {
            native_backup_delete(&list[i]);
        }
    }
    return 1;
}

int native_backup_newest(struct native_backup *backup)
{
    static struct native_backup list[NATIVE_BACKUPS];
    int count = native_backups(list, NATIVE_BACKUPS);

    for (int i = 0; i < count; i++) {
        if (!list[i].automatic && native_backup_whole(&list[i])) {
            *backup = list[i];
            return 1;
        }
    }
    return 0;
}
