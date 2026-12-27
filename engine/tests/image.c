/* image TRACK FIRST DIR: each file of the disc's root and its folders, read whole through image.c and in pieces, is
 * DIR's. so are two big files read at once on two threads, as a movie's pictures and its sound are, and a file whose
 * track's handle is lost half way, as the Vita's sleep loses it. prints the files it held */
#include <dirent.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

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

/* a file read on a thread of its own, against the host's copy, in pieces of sizes the other thread's don't share */
struct alone {
    const char *disc, *host;
    size_t first;
    int same;
};

static void *read_alone(void *arg)
{
    struct alone *t = arg;
    FILE *a = image_fopen(t->disc, "rb"), *b = fopen(t->host, "rb");
    char *x = malloc(200000), *y = malloc(200000);
    size_t step = t->first;

    t->same = a && b && x && y;
    while (t->same) {
        size_t i = fread(x, 1, step, a), j = fread(y, 1, step, b);

        t->same = i == j && !memcmp(x, y, i);
        if (!i) {
            break;
        }
        step = step * 13 % 200000 + 1;
    }
    if (a) fclose(a);
    if (b) fclose(b);
    free(x), free(y);
    return NULL;
}

static int read_two(const char *host)
{
    char h1[512], h2[512];
    struct alone t[2] = {{"/SONICAD/SAH448_6.SFD", h1, 2353, 0}, {"/SONICAD/AMY.ADX", h2, 4099, 0}};
    pthread_t thread[2];

    snprintf(h1, sizeof h1, "%s/SONICAD/SAH448_6.SFD", host);
    snprintf(h2, sizeof h2, "%s/SONICAD/AMY.ADX", host);
    for (int i = 0; i < 2; i++) {
        pthread_create(&thread[i], NULL, read_alone, &t[i]);
    }
    for (int i = 0; i < 2; i++) {
        pthread_join(thread[i], NULL);
    }
    printf("two at once: %s, %s\n", t[0].same ? "same" : "differs", t[1].same ? "same" : "differs");
    return t[0].same && t[1].same;
}

/* close the process's handles of path, under the streams that hold them. returns how many */
static int lose(const char *path)
{
    char real[4096], link[64], to[4096];
    int lost = 0;

    if (!realpath(path, real)) {
        return 0;
    }
    for (int fd = 3; fd < 256; fd++) {
        ssize_t length;

        snprintf(link, sizeof link, "/proc/self/fd/%d", fd);
        if ((length = readlink(link, to, sizeof to - 1)) > 0) {
            to[length] = 0;
            lost += !strcmp(to, real) && !close(fd);
        }
    }
    return lost;
}

static int read_after_loss(const char *track, const char *host)
{
    static char x[300000], y[300000];
    char name[4096];
    FILE *a = image_fopen("SONICAD/AMY.ADX", "rb"), *b;
    int same;

    snprintf(name, sizeof name, "%s/SONICAD/AMY.ADX", host);
    b = fopen(name, "rb");
    same = a && b && fread(x, 1, sizeof x, a) == sizeof x && fread(y, 1, sizeof y, b) == sizeof y;
    same = same && lose(track) == 1;
    same = same && fread(x, 1, sizeof x, a) == sizeof x && fread(y, 1, sizeof y, b) == sizeof y &&
           !memcmp(x, y, sizeof x);
    printf("after a lost handle: %s\n", same ? "same" : "differs");
    if (a) fclose(a);
    if (b) fclose(b);
    return same;
}

int main(int argc, char **argv)
{
    if (argc != 4 || !image_open(argv[1], (unsigned)atoi(argv[2]))) {
        return 2;
    }
    walk("", argv[3]);
    printf("%d files, %d differ\n", files, wrong);
    return !files || wrong || !read_two(argv[3]) || !read_after_loss(argv[1], argv[3]);
}
