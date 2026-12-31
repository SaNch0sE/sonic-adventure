/* the files a player puts in a folder beside the card: see native.h */
#include <dirent.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "native.h"

#define PATH (FILENAME_MAX + NATIVE_FILE)

static int path_in(const char *folder, const char *file, char path[PATH])
{
    const char *card = native_card_path();
    const char *slash = card ? strrchr(card, '/') : NULL;
    const int length = snprintf(path, PATH, "%.*s%s%s%s", slash ? (int)(slash - card + 1) : 0, card ? card : "", folder,
                                *file ? "/" : "", file);

    return card && length > 0 && length < PATH;
}

static int by_name(const void *a, const void *b)
{
    const int differ = strcasecmp(a, b);

    return differ ? differ : strcmp(a, b);
}

int native_folder(const char *folder, const char *ending, char names[][NATIVE_FILE], int most)
{
    char path[PATH];
    struct dirent *entry;
    DIR *at;
    int count = 0;

    if (!path_in(folder, "", path) || !(at = opendir(path))) {
        return 0;
    }
    while (count < most && (entry = readdir(at))) {
        const size_t length = strlen(entry->d_name), end = strlen(ending);

        if (length > end && length < NATIVE_FILE && !strcasecmp(entry->d_name + length - end, ending)) {
            strcpy(names[count++], entry->d_name);
        }
    }
    closedir(at);
    qsort(names, (size_t)count, sizeof *names, by_name);
    return count;
}

uint8_t *native_folder_read(const char *folder, const char *file, uint32_t most, uint32_t *length)
{
    char path[PATH];
    uint8_t *bytes = NULL;
    FILE *in;

    if (!path_in(folder, file, path) || !(in = fopen(path, "rb"))) {
        return NULL;
    }
    /* a byte more than it may have shows one that is too long */
    if ((bytes = malloc(most + 1))) {
        const size_t got = fread(bytes, 1, most + 1, in);

        if (ferror(in) || got > most || !got) {
            free(bytes);
            bytes = NULL;
        } else {
            *length = (uint32_t)got;
        }
    }
    fclose(in);
    return bytes;
}
