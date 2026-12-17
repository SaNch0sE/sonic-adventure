/* image TRACK FIRST DIR: each file of the disc's root and its folders, read whole through image.c and in pieces, is
 * DIR's. prints the files it held */
#include <dirent.h>
#include <stdlib.h>
#include <string.h>

#include "../vita/image.h"

static int files, wrong;

static void compare(const char *disc, const char *host)
{
    FILE *a = image_fopen(disc, "rb"), *b = fopen(host, "rb");
    static char x[300000], y[300000];
    size_t i, j, step = 1;
    int same = a && b;

    while (same) {
        i = fread(x, 1, step, a);
        j = fread(y, 1, step, b);
        same = i == j && !memcmp(x, y, i);
        if (!i) {
            break;
        }
        step = step * 7 % sizeof x + 1;
    }
    if (same) {
        fseek(a, 0, SEEK_END), fseek(b, 0, SEEK_END);
        same = ftell(a) == ftell(b);
        fseek(a, ftell(a) / 3, SEEK_SET), fseek(b, ftell(b) / 3, SEEK_SET);
        same &= fgetc(a) == fgetc(b);
    }
    files++;
    if (!same) {
        wrong++;
        printf("differs: %s\n", disc);
    }
    if (a) fclose(a);
    if (b) fclose(b);
}

static void walk(const char *disc, const char *host)
{
    struct image_folder *folder = image_opendir(disc);
    struct image_entry *entry;

    while (folder && (entry = image_readdir(folder))) {
        char d[512], h[512];
        struct image_folder *inner;

        snprintf(d, sizeof d, "%s/%s", disc, entry->d_name);
        snprintf(h, sizeof h, "%s/%s", host, entry->d_name);
        if ((inner = image_opendir(d))) {
            image_closedir(inner);
            walk(d, h);
        } else {
            compare(d, h);
        }
    }
    if (folder) image_closedir(folder);
}

int main(int argc, char **argv)
{
    if (argc != 4 || !image_open(argv[1], (unsigned)atoi(argv[2]))) {
        return 2;
    }
    walk("", argv[3]);
    printf("%d files, %d differ\n", files, wrong);
    return !files || wrong;
}
