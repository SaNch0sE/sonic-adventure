/* see skin_list.h */
#include "skin_list.h"

#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>

#define PATH 512
#define END ".skin"
#define RECORD "installed.txt" /* the app's own as they were copied: a name and a sum each */

static char own_at[PATH], player_at[PATH];
static struct skin_file file;
static char told[256];
static struct seen {
    char path[PATH];
    long long size, time;
    int there;
} last;

static void path_of(char *to, const char *folder, const char *name, const char *end)
{
    snprintf(to, PATH, "%s/%s%s", folder, name, end);
}

static struct seen look(const char *path)
{
    struct seen seen = {.size = 0};
    struct stat stat_of;

    snprintf(seen.path, sizeof seen.path, "%s", path);
    if (!stat(path, &stat_of)) {
        seen.there = 1;
        seen.size = stat_of.st_size;
        seen.time = stat_of.st_mtime;
    }
    return seen;
}

/* a whole file, of SKIN_BYTES at most and one more to tell a longer one. the caller frees it */
static char *slurp(const char *path, size_t *length)
{
    FILE *in = fopen(path, "rb");
    char *text = in ? malloc(SKIN_BYTES + 1) : NULL;

    *length = text ? fread(text, 1, SKIN_BYTES + 1, in) : 0;
    if (in) {
        fclose(in);
    }
    return text;
}

static unsigned sum_of(const char *text, size_t length)
{
    unsigned sum = 2166136261U;

    for (size_t i = 0; i < length; i++) {
        sum = (sum ^ (unsigned char)text[i]) * 16777619U;
    }
    return sum;
}

static int is_name(const char *name)
{
    const size_t length = strlen(name);

    return length && length < SKIN_NAME && strspn(name, "abcdefghijklmnopqrstuvwxyz0123456789-_") == length;
}

/* the name in a file's, where it is a skin's: 1 */
static int name_of(const char *entry, char name[SKIN_NAME])
{
    const size_t length = strlen(entry), end = strlen(END);

    if (length <= end || length - end >= SKIN_NAME || strcmp(entry + length - end, END) != 0) {
        return 0;
    }
    snprintf(name, SKIN_NAME, "%.*s", (int)(length - end), entry);
    return is_name(name) && strcmp(name, "off") != 0;
}

static int by_name(const void *a, const void *b)
{
    return strcmp(a, b);
}

static int list(const char *folder, char names[][SKIN_NAME], int count)
{
    DIR *dir = folder[0] ? opendir(folder) : NULL;

    for (struct dirent *entry; dir && count < SKIN_MANY && (entry = readdir(dir));) {
        int known = 0;

        if (!name_of(entry->d_name, names[count])) {
            continue;
        }
        for (int i = 0; i < count; i++) {
            known |= !strcmp(names[i], names[count]);
        }
        count += !known;
    }
    if (dir) {
        closedir(dir);
    }
    return count;
}

/* a new file is written beside it and takes its place whole */
static int put(const char *path, const char *text, size_t length)
{
    char fresh[PATH + 4];
    FILE *out;
    int whole;

    snprintf(fresh, sizeof fresh, "%s.new", path);
    if (!(out = fopen(fresh, "wb"))) {
        return 0;
    }
    whole = fwrite(text, 1, length, out) == length;
    whole = !fclose(out) && whole;
    if (whole) {
        remove(path);
        whole = !rename(fresh, path);
    }
    if (!whole) {
        remove(fresh);
    }
    return whole;
}

static int recorded(const char *record, const char *name, unsigned *sum)
{
    char known[SKIN_NAME];

    for (const char *line = record; line && *line; line = strchr(line, '\n'), line += line != NULL) {
        if (sscanf(line, "%23s %x", known, sum) == 2 && !strcmp(known, name)) {
            return 1;
        }
    }
    return 0;
}

void skins_open(const char *own, const char *player)
{
    static char names[SKIN_MANY][SKIN_NAME], fresh[SKIN_MANY * (SKIN_NAME + 12)];
    char path[PATH], *record;
    size_t length, used = 0;
    int count;

    snprintf(own_at, sizeof own_at, "%s", own);
    snprintf(player_at, sizeof player_at, "%s", player);
    memset(&last, 0, sizeof last);
    mkdir(player_at, 0777);
    path_of(path, player_at, RECORD, "");
    record = slurp(path, &length);
    if (record) {
        record[length <= SKIN_BYTES ? length : SKIN_BYTES] = 0;
    }
    count = list(own_at, names, 0);
    qsort(names, (size_t)count, sizeof *names, by_name);
    for (int i = 0; i < count; i++) {
        size_t new_length, there_length;
        unsigned was = 0, now;
        char *text, *there;
        int known, untouched;

        path_of(path, own_at, names[i], END);
        text = slurp(path, &new_length);
        path_of(path, player_at, names[i], END);
        there = slurp(path, &there_length);
        known = recorded(record, names[i], &was);
        now = text ? sum_of(text, new_length) : was;
        untouched = there && known && sum_of(there, there_length) == was;
        /* a new one is copied, and an untouched one follows the app. one the player has changed, or taken away, stays so */
        if (text && ((!there && !known) || (untouched && now != was))) {
            if (put(path, text, new_length)) {
                fprintf(stderr, "skins: %s copied\n", names[i]);
                was = now;
                known = 1;
            }
        }
        if (known) {
            used += (size_t)snprintf(fresh + used, sizeof fresh - used, "%s %x\n", names[i], was);
        }
        free(text);
        free(there);
    }
    path_of(path, player_at, RECORD, "");
    if (!record || length != used || memcmp(record, fresh, used) != 0) {
        put(path, fresh, used);
    }
    free(record);
}

static int read_file(const char *name, const char **trouble)
{
    char path[PATH];
    size_t length = 0;
    char *text;
    int fine;

    /* the player's file is the one to watch, also while it is away and the app's own stands in: a file that is replaced
     * is away for a moment */
    path_of(path, player_at, name, END);
    last = look(path);
    text = slurp(path, &length);
    if (!text) {
        path_of(path, own_at, name, END);
        text = slurp(path, &length);
    }
    if (!text) {
        snprintf(told, sizeof told, "%s%s is not there", name, END);
        *trouble = told;
        return 0;
    }
    snprintf(told, sizeof told, "%s%s, ", name, END);
    fine = skin_read(text, length, &file, told + strlen(told), sizeof told - strlen(told));
    free(text);
    *trouble = fine ? NULL : told;
    return fine;
}

const struct skin *skins_get(const char *name, int upright, const char **trouble)
{
    *trouble = NULL;
    if (!strcmp(name, "off") || !is_name(name)) { /* the settings file is a player's own too */
        memset(&last, 0, sizeof last);
        return NULL;
    }
    if (!read_file(name, trouble)) {
        fprintf(stderr, "skins: %s\n", told);
        return NULL;
    }
    if (!file.has[upright != 0]) {
        snprintf(told, sizeof told, "%s%s has no [%s] part", name, END, upright ? "upright" : "sideways");
        *trouble = told;
        return NULL;
    }
    return &file.way[upright != 0];
}

int skins_changed(void)
{
    const struct seen now = look(last.path);

    return last.path[0] && (now.there != last.there || now.size != last.size || now.time != last.time);
}

void skins_step(const char *name, int upright, int way, char to[SKIN_NAME])
{ /* name and to can be the same */
    static char names[SKIN_MANY][SKIN_NAME];
    int count = list(player_at, names, 0), at;

    count = list(own_at, names, count);
    qsort(names, (size_t)count, sizeof *names, by_name);
    /* "off" is before the first and after the last. a name that is no more is stepped from as if it were there */
    at = way > 0 ? 0 : count - 1;
    if (strcmp(name, "off") != 0) {
        while (at >= 0 && at < count && strcmp(names[at], name) * way <= 0) {
            at += way;
        }
    }
    for (; at >= 0 && at < count; at += way) {
        const char *trouble;

        /* one that is only for the other way is passed over. a wrong one is shown, so that its maker sees why */
        if (skins_get(names[at], upright, &trouble) || !(file.has[!upright] && strstr(told, "has no ["))) {
            memset(to, 0, SKIN_NAME); /* a choice is compared whole */
            memcpy(to, names[at], strlen(names[at]));
            return;
        }
    }
    memset(to, 0, SKIN_NAME);
    memcpy(to, "off", 4);
}
