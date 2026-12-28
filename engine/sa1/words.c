/* see words.h. the texts are in translations/, a file to each language, which engine/tools/translations.py makes
 * words_table.h from */
#include <stdio.h>
#include <string.h>

#include "words.h"
#include "words_table.h"

#define ROWS (sizeof rows / sizeof *rows)

static int now; /* of languages: English, the first */

void words_use(int vita)
{
    now = 0;
    for (int i = 0; i < LANGUAGES; i++) {
        if (languages[i].vita[0] == vita || languages[i].vita[1] == vita) {
            now = i;
        }
    }
}

const char *words_name(void)
{
    return languages[now].name;
}

int words_game(void)
{
    return languages[now].game;
}

const char *tr(const char *english)
{
    for (size_t i = 0; now && i < ROWS; i++) {
        if (!strcmp(rows[i][0], english)) {
            return rows[i][now] ? rows[i][now] : english;
        }
    }
    return english;
}

const char *tr_english(const char *given)
{
    for (size_t i = 0; now && i < ROWS; i++) {
        if (rows[i][now] == given && given) {
            return rows[i][0];
        }
    }
    return NULL;
}

const char *words_backup(const char *name, char *to, size_t size)
{
    int number, length = 0;

    if (sscanf(name, "Backup %6d%n", &number, &length) == 1 && !name[length]) {
        snprintf(to, size, tr("Backup %d"), number);
        return to;
    }
    return !strcmp(name, "Automatic: previous save") || !strcmp(name, "Before switching") ? tr(name) : name;
}
