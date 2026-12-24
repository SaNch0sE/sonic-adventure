/* engine/vita/stopped.c: the words of a stop are told once, whole where they fit and ended where they don't */
#include "stopped.h"

#include <stdio.h>
#include <string.h>

static int bad;
#define CHECK(test) ((test) ? (void)0 : (void)(bad++, fprintf(stderr, "vita_stopped: line %d\n", __LINE__)))

int main(int argc, char **argv)
{
    char words[16];
    const char *path = argv[argc - 1];

    remove(path);
    CHECK(!stopped_take(path, words, sizeof words));
    stopped_keep(path, "The game");
    stopped_keep(path, "It");
    CHECK(stopped_take(path, words, sizeof words) && !strcmp(words, "It"));
    CHECK(!stopped_take(path, words, sizeof words));
    stopped_keep(path, "more words than there is room for");
    CHECK(stopped_take(path, words, sizeof words) && !strcmp(words, "more words than"));
    stopped_keep(path, "");
    CHECK(!stopped_take(path, words, sizeof words));
    CHECK(!stopped_take(path, words, sizeof words));
    stopped_keep("no/such/folder/stopped.txt", "It");
    printf("vita_stopped: %d bad\n", bad);
    return bad != 0;
}
