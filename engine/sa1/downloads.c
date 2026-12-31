/* the player's downloads: see downloads.h */
#include "downloads.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "download_file.h"
#include "native.h"
#include "words.h"

#define FOLDER "dlc"
#define FILES 128
/* a .VMI: 108 bytes, with the name its file has on the card */
#define VMI_BYTES 108
#define VMI_NAME 0x58
#define NAME_START "SONICADV_"
#define ALL_VOICES 9
#define EACH_VOICE 0x1feU

struct downloads_choice port_downloads = {.event = "off"};
void (*sa1_downloads_changed)(const struct downloads_choice *choice);

/* the port's names for the events there were, by their numbers on the card. two of a number tell apart by their titles */
static const struct {
    int number;
    const char *title, *label;
} known[] = {{0x000, "", "Christmas 1998"}, {0x001, "", "New Year"},      {0x002, "", "Quo"},
             {0x003, "", "Famitsu"},        {0x501, "US ", "US launch"},  {0x501, "EC ", "European launch"},
             {0x503, "", "Japanese launch"}, {0x504, "", "AT&T 1"},       {0x505, "", "Halloween"},
             {0x506, "", "AT&T 2"},         {0x507, "", "Reebok"},        {0x508, "", "AT&T 3"},
             {0x509, "", "Christmas 1999"}, {0x510, "", "Y2K"},           {0x511, "", "Samba GP"}};

static struct downloads list;

static int hex(char c)
{
    return c >= '0' && c <= '9' ? c - '0' : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
}

/* a card file's number, where it is an event's: SONICADV_ and three digits (src/save/card.c's DOWNLOAD_NAME). -1 else */
static int event_number(const char *name)
{
    int number = 0;

    if (strncmp(name, NAME_START, strlen(NAME_START)) || strlen(name) != 12) {
        return -1;
    }
    for (int i = 9; i < 12; i++) {
        if (hex(name[i]) < 0) {
            return -1;
        }
        number = number * 16 + hex(name[i]);
    }
    return number;
}

/* a menu voice's number, 1 to 9, where it is one: V01 to V09 in Japan, and V11 to V19 elsewhere, are the same. the ninth
 * stands for all eight. 0 else */
static int voice_of(const char *name)
{
    const char *v = name + strlen(NAME_START);

    if (strncmp(name, NAME_START, strlen(NAME_START)) || strlen(name) != 12 || v[0] != 'V' || (v[1] != '0' && v[1] != '1') ||
        v[2] < '1' || v[2] > '9') {
        return 0;
    }
    return v[2] - '0';
}

/* the card's name of the download file, by the .VMI beside it: 0 where there is none */
static int name_of(const char *file, char vmi[][NATIVE_FILE], int count, char name[13])
{
    for (int i = 0; i < count; i++) {
        uint32_t length;
        uint8_t *bytes;
        int whole;

        if (strlen(vmi[i]) != strlen(file) || strncasecmp(vmi[i], file, strlen(file) - 4)) {
            continue;
        }
        if (!(bytes = native_folder_read(FOLDER, vmi[i], 4096, &length))) {
            return 0;
        }
        whole = length >= VMI_BYTES;
        if (whole) {
            memcpy(name, bytes + VMI_NAME, 12);
            name[12] = '\0';
        }
        free(bytes);
        return whole;
    }
    return 0;
}

static void trouble(const char *file, const char *why)
{
    fprintf(stderr, "downloads: %s: %s\n", file, why);
    if (!list.trouble[0]) {
        snprintf(list.trouble, sizeof list.trouble, "%s: %s", file, tr(why));
    }
}

static const char *label_of(int number, const char *title, const char *file)
{
    for (size_t i = 0; i < sizeof known / sizeof *known; i++) {
        if (known[i].number == number && strstr(title, known[i].title)) {
            return known[i].label;
        }
    }
    return file;
}

static int by_number(const void *a, const void *b)
{
    const struct download_event *x = a, *y = b;

    return x->number != y->number ? (x->number < y->number ? -1 : 1) : strcmp(x->file, y->file);
}

static void look_at(const char *file, char vmi[][NATIVE_FILE], int count)
{
    char name[13];
    const char *wrong;
    struct download_about about;
    struct download_event event = {0};
    uint32_t length = 0, ready_length;
    uint8_t *bytes, *ready;

    if (!name_of(file, vmi, count, name)) {
        trouble(file, TR("Its .VMI file is missing."));
        return;
    }
    if (voice_of(name)) {
        list.voices |= voice_of(name) == ALL_VOICES ? EACH_VOICE : 1U << voice_of(name);
        return;
    }
    if ((event.number = event_number(name)) < 0) {
        trouble(file, TR("This is no download for Sonic Adventure."));
        return;
    }
    if (!(bytes = native_folder_read(FOLDER, file, DOWNLOAD_MOST, &length))) {
        trouble(file, TR("This file is damaged."));
        return;
    }
    for (uint32_t i = 0; i < length; i++) {
        event.sum = (event.sum ^ bytes[i]) * 16777619U;
    }
    wrong = download_make(bytes, length, &about, &ready, &ready_length);
    free(bytes);
    free(ready);
    if (wrong) {
        trouble(file, wrong);
        return;
    }
    for (int i = 0; i < list.events; i++) {
        if (list.event[i].sum == event.sum && list.event[i].number == event.number) {
            return;
        }
    }
    if (list.events < DOWNLOAD_EVENTS) {
        event.players = about.players;
        strcpy(event.name, name);
        snprintf(event.path, sizeof event.path, "%s", file);
        snprintf(event.file, sizeof event.file, "%.*s", (int)strlen(file) - 4, file);
        snprintf(event.label, sizeof event.label, "%s", label_of(event.number, about.title, event.file));
        list.event[list.events++] = event;
    }
}

const struct downloads *downloads_look(void)
{
    static char vms[FILES][NATIVE_FILE], vmi[FILES][NATIVE_FILE];
    const int files = native_folder(FOLDER, ".vms", vms, FILES), notes = native_folder(FOLDER, ".vmi", vmi, FILES);

    memset(&list, 0, sizeof list);
    for (int i = 0; i < files; i++) {
        look_at(vms[i], vmi, notes);
    }
    if (list.voices & (list.voices - 1)) {
        list.voices |= 1U << DOWNLOAD_VOICE_RANDOM;
    }
    list.voices |= 1U << DOWNLOAD_VOICE_OFF;
    qsort(list.event, (size_t)list.events, sizeof *list.event, by_number);
    return &list;
}

int downloads_event_at(const struct downloads *in, const struct downloads_choice *choice)
{
    for (int i = 0; i < in->events; i++) {
        if (!strcasecmp(in->event[i].file, choice->event)) {
            return i;
        }
    }
    return -1;
}

int downloads_voice_of(const struct downloads *in, const struct downloads_choice *choice)
{
    return in->voices >> choice->voice & 1 ? choice->voice : DOWNLOAD_VOICE_OFF;
}

/* an event of the card's own gives way to the chosen one, as the game takes the highest number, and a voice to a chosen one */
static int event_chosen, voice_chosen;
static int hidden(const char *name)
{
    return (event_chosen && event_number(name) >= 0) || (voice_chosen && voice_of(name));
}

void downloads_use(const struct downloads_choice *choice)
{
    static uint8_t *event; /* the chosen one's file, ready for the game */
    static const uint8_t voice[DOWNLOAD_BLOCK];
    const struct downloads *in;
    int at, spoken;

    native_lent_count = 0;
    native_card_hides = hidden;
    event_chosen = voice_chosen = 0;
    free(event);
    event = NULL;
    if (!strcmp(choice->event, "off") && !choice->voice) {
        return; /* most players have none, and wait for no folder */
    }
    in = downloads_look();
    spoken = downloads_voice_of(in, choice);
    voice_chosen = spoken != DOWNLOAD_VOICE_OFF;
    for (int i = 1; i <= 8; i++) {
        if (i == spoken || (spoken == DOWNLOAD_VOICE_RANDOM && in->voices >> i & 1)) {
            /* the game asks only whether it is there */
            struct native_lent *lent = &native_lent[native_lent_count++];

            snprintf(lent->name, sizeof lent->name, NAME_START "V%d%d", REGION > REGION_JAPAN, i);
            lent->file = voice;
            lent->blocks = 1;
        }
    }
    if ((at = downloads_event_at(in, choice)) >= 0) {
        struct download_about about;
        uint32_t length = 0, ready = 0;
        uint8_t *bytes;

        bytes = native_folder_read(FOLDER, in->event[at].path, DOWNLOAD_MOST, &length);
        if (bytes && !download_make(bytes, length, &about, &event, &ready)) {
            struct native_lent *lent = &native_lent[native_lent_count++];

            strcpy(lent->name, in->event[at].name);
            lent->file = event;
            lent->blocks = ready / DOWNLOAD_BLOCK;
            event_chosen = 1;
        }
        free(bytes);
    }
    fprintf(stderr, "downloads: event %s, voice %s, %d files lent\n", at >= 0 ? in->event[at].file : "off",
            download_voice_key(spoken), native_lent_count);
}
