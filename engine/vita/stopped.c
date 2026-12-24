/* see stopped.h */
#include "stopped.h"

#include <stdio.h>
#include <string.h>

void stopped_keep(const char *path, const char *words)
{
    FILE *file = fopen(path, "wb");

    if (file) {
        fwrite(words, 1, strlen(words), file);
        fclose(file);
    }
}

int stopped_take(const char *path, char *words, size_t size)
{
    FILE *file = fopen(path, "rb");
    size_t length;

    if (!file) {
        return 0;
    }
    length = fread(words, 1, size - 1, file);
    words[length] = 0;
    fclose(file);
    /* a file that can't go would tell of the same stop at every start, and the game would never begin */
    return remove(path) == 0 && length != 0;
}
