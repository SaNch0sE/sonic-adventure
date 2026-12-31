/* the menu voices' names, and the choice of a player without downloads: what the settings file needs of downloads.h */
#include "downloads.h"

#include <string.h>

#include "words.h"

static const struct {
    const char *key, *label;
} voices[DOWNLOAD_VOICES] = {{"sonic", "Sonic"}, {"tails", "Tails"}, {"knuckles", "Knuckles"}, {"amy", "Amy"},
                             {"gamma", "Gamma"}, {"big", "Big"},     {"eggman", "Eggman"},     {"tikal", "Tikal"},
                             {"all", TR("All of them")}};

void downloads_defaults(struct downloads_choice *choice)
{
    memset(choice, 0, sizeof *choice);
    strcpy(choice->event, "off");
}

const char *download_voice_key(int voice)
{
    return voices[voice].key;
}

const char *download_voice_label(int voice)
{
    return voices[voice].label;
}
