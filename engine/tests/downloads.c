/* downloads DIR [REAL]: the player's downloads. an event of the test's own is made, checked, spoilt in each part and at
 * random, and then put into a folder of DIR with others, as a player has them. REAL is a folder of real ones, if there is */
#include "../native/folder.c"
#include "../sa1/download_file.c"
#include "../sa1/downloads.c"

#include <sys/stat.h>

static int bad;
#define CHECK(test) ((test) ? (void)0 : (void)(bad++, fprintf(stderr, "downloads: line %d: %s\n", __LINE__, #test)))

static char card[512];
const char *native_card_path(void) { return card; }
struct native_lent native_lent[NATIVE_LENT];
int native_lent_count;
int (*native_card_hides)(const char *name);
const char *tr(const char *english) { return english; }

static void put(uint8_t *at, uint32_t value) { memcpy(at, &value, 4); }
static void put2(uint8_t *at, uint32_t value) { at[0] = (uint8_t)value, at[1] = (uint8_t)(value >> 8); }
static void sealed(uint8_t *file, uint32_t length)
{
    put(file + HEAD + 4 * SUM, sum_of(file, length));
    crypt(file, length);
}

/* an event with an item, two texts, a texture and a triangle. open: as it is before its sum and its cipher */
enum { MADE = 8 * 512, AT_ITEMS = 704, AT_TEXTS = 768, AT_PVM = 1024, AT_MODEL = 2048 };
static uint8_t *made(int open)
{
    uint8_t *f = calloc(1, MADE), raw[256] = {0};
    uint8_t *item = f + AT_ITEMS + 12, *h = f + HEAD;

    memcpy(f + 16, "SONIC ADVENTURE / TEST", 22);
    put2(f + 0x40, 1);
    put(h, AT_ITEMS), put(h + 4, 1), put(h + 8, AT_TEXTS), put(h + 12, 2), put(h + 16, AT_PVM), put(h + 20, 1), put(h + 24, 1);
    put(h + 36, AT_MODEL), put(h + 40, 1);
    put(f + AT_ITEMS + 4, 0x00010001), put(f + AT_ITEMS + 8, 7); /* for Sonic and Amy, everywhere */
    item[0] = 26, item[1] = 3, item[11] = 1;
    memcpy(f + AT_TEXTS, "hello", 5);
    memset(f + AT_TEXTS + 64, 'x', 64); /* one without an end */
    memcpy(f + AT_PVM, "PVMH", 4), put(f + AT_PVM + 4, 24), put2(f + AT_PVM + 10, 1);
    memcpy(f + AT_PVM + 32, "PVRT", 4), put(f + AT_PVM + 36, 136), f[AT_PVM + 41] = 1, put2(f + AT_PVM + 44, 8), put2(f + AT_PVM + 46, 8);
    /* the root's word, an object at 4, its model at 56, a meshset at 96, a material at 120, three points and normals,
     * their indices, and a corner's places on the texture */
#define AT(n) (MODEL_AT + (n))
    put(raw, AT(4)), put(raw + 4, 0x17), put(raw + 8, AT(56));
    put(raw + 56, AT(140)), put(raw + 60, AT(176)), put(raw + 64, 3), put(raw + 68, AT(96)), put(raw + 72, AT(120));
    put2(raw + 76, 1), put2(raw + 78, 1);
    put2(raw + 96, 0xc000), put2(raw + 98, 1), put(raw + 100, AT(212)), put(raw + 116, AT(220));
    put2(raw + 212, 0x8003), put2(raw + 214, 0), put2(raw + 216, 1), put2(raw + 218, 2);
    packed(raw, 232, f + AT_MODEL);
    if (!open) {
        sealed(f, MADE);
    }
    return f;
}

static const char *told(const uint8_t *file, uint32_t length)
{
    struct download_about about;
    uint8_t *ready;
    uint32_t size = 0;
    const char *wrong = download_make(file, length, &about, &ready, &size);

    CHECK(!wrong == !!ready);
    if (ready) { /* what the game gets is right too, and its model lies where the game looks */
        static uint8_t room[MODEL_ROOM];
        uint32_t head[WORDS];

        CHECK(size % 512 == 0 && size > length && size <= DOWNLOAD_MOST + PACKED_MOST + 512);
        crypt(ready, size);
        memcpy(head, ready + HEAD, sizeof head);
        CHECK(head[SUM] == sum_of(ready, size) && items_fine(ready, size, head) && textures_fine(ready, size, head));
        CHECK(head[TEXTURE_COUNT] == half(ready + head[TEXTURES] + 10));
        CHECK(unpack(ready + head[MODEL], ready + size, room, sizeof room) && word(room) >> 24 == 0x8c);
        CHECK(model_ready(ready, size, head, room));
    }
    free(ready);
    return wrong;
}

/* one word of an open file changed */
static const char *spoilt(uint32_t at, uint32_t value, int bytes)
{
    uint8_t *f = made(1);
    const char *wrong;

    memcpy(f + at, &value, (size_t)bytes);
    sealed(f, MADE);
    wrong = told(f, MADE);
    free(f);
    return wrong;
}

static void file(const char *name, const void *bytes, size_t length)
{
    char path[600];
    FILE *out;

    snprintf(path, sizeof path, "%.*sdlc/%s", (int)(strrchr(card, '/') - card + 1), card, name);
    if (!bytes) {
        remove(path);
        return;
    }
    if (!(out = fopen(path, "wb")) || fwrite(bytes, 1, length, out) != length || fclose(out)) {
        fprintf(stderr, "downloads: can't write %s\n", path);
        exit(2);
    }
}
static void note(const char *name, const char *on_card)
{
    uint8_t vmi[VMI_BYTES] = {0};

    memcpy(vmi + VMI_NAME, on_card, strlen(on_card));
    file(name, vmi, sizeof vmi);
}
static struct downloads_choice choice(const char *event, int voice)
{
    struct downloads_choice c;

    downloads_defaults(&c);
    memset(c.event, 0, sizeof c.event);
    strcpy(c.event, event);
    c.voice = voice;
    return c;
}

static void folder(const char *dir)
{
    char path[600];
    uint8_t *event = made(0), *other = made(1);
    struct downloads_choice c;
    const struct downloads *in;

    snprintf(path, sizeof path, "rm -rf '%s'", dir);
    CHECK(!system(path));
    mkdir(dir, 0777);
    snprintf(card, sizeof card, "%s/card.bin", dir);
    in = downloads_look(); /* no folder */
    CHECK(!in->events && in->voices == 1 && !in->trouble[0]);
    snprintf(path, sizeof path, "%s/dlc", dir);
    mkdir(path, 0777);
    CHECK(!downloads_look()->events);
    other[AT_TEXTS] = 'j';
    sealed(other, MADE);
    file("Party.VMS", event, MADE), note("party.vmi", "SONICADV_501"); /* a name in other cases is the same file's */
    file("Copy.VMS", event, MADE), note("Copy.VMI", "SONICADV_501");
    file("Second.vms", other, MADE), note("Second.VMI", "SONICADV_501"); /* another of its number */
    file("Early.VMS", event, MADE), note("Early.VMI", "SONICADV_003");
    file("Amy.VMS", other, 1024), note("Amy.VMI", "SONICADV_V14");
    file("Old.VMS", other, 1024), note("Old.VMI", "SONICADV_V02"); /* Japan's Tails */
    in = downloads_look();
    CHECK(in->events == 3 && in->voices == (1U | 1U << 2 | 1U << 4 | 1U << DOWNLOAD_VOICE_RANDOM) && !in->trouble[0]);
    CHECK(!strcmp(in->event[0].label, "Famitsu") && !strcmp(in->event[0].name, "SONICADV_003") && in->event[0].number == 3);
    CHECK(!strcmp(in->event[2].file, "Second") && in->event[2].players == (1 | 1 << 4));
    c = choice("off", 0);
    downloads_use(&c);
    CHECK(!native_lent_count && !native_card_hides("SONICADV_511") && downloads_event_at(in, &c) == -1);
    c = choice("second", 2);
    downloads_use(&c);
    CHECK(native_lent_count == 2 && !strcmp(native_lent[0].name, REGION > REGION_JAPAN ? "SONICADV_V12" : "SONICADV_V02"));
    CHECK(!strcmp(native_lent[1].name, "SONICADV_501") && native_lent[1].blocks > MADE / 512 && native_lent[1].file);
    CHECK(native_card_hides && native_card_hides("SONICADV_511") && !native_card_hides("SONICADV_INT") &&
          native_card_hides("SONICADV_V14") && !native_card_hides("SONICADV_ALF") && !native_card_hides("SONICADV_H03"));
    c = choice("gone", 6); /* no file of either */
    downloads_use(&c);
    CHECK(!native_lent_count && downloads_voice_of(in, &c) == DOWNLOAD_VOICE_OFF);
    CHECK(!native_card_hides("SONICADV_511") && !native_card_hides("SONICADV_V14")); /* the card's own stay */
    c = choice("off", DOWNLOAD_VOICE_RANDOM);
    downloads_use(&c);
    CHECK(native_lent_count == 2 && !native_card_hides("SONICADV_511"));
    file("All.VMS", other, 1024), note("All.VMI", "SONICADV_V19"); /* one file for all who speak */
    downloads_use(&c);
    CHECK(native_lent_count == 8 && downloads_look()->voices == (1U << DOWNLOAD_VOICES) - 1);
    file("All.VMS", NULL, 0), file("Amy.VMS", NULL, 0);
    c = choice("off", DOWNLOAD_VOICE_RANDOM); /* no choice at random among one */
    downloads_use(&c);
    CHECK(!native_lent_count && downloads_look()->voices == (1U | 1U << 2));
    file("NoNote.VMS", event, MADE);
    in = downloads_look();
    CHECK(in->events == 3 && !strcmp(in->trouble, "NoNote.VMS: Its .VMI file is missing."));
    file("NoNote.VMS", NULL, 0);
    event[2000] ^= 1;
    file("Bent.VMS", event, MADE), note("Bent.VMI", "SONICADV_502");
    CHECK(!strcmp(downloads_look()->trouble, "Bent.VMS: This file is damaged."));
    note("Bent.VMI", "SONIC2___S01");
    CHECK(!strcmp(downloads_look()->trouble, "Bent.VMS: This is no download for Sonic Adventure."));
    file("Bent.VMI", "short", 5);
    CHECK(!strcmp(downloads_look()->trouble, "Bent.VMS: Its .VMI file is missing."));
    free(event);
    free(other);
}

int main(int argc, char **argv)
{
    const char *const refused = "This is no event the game can read.", *const damage = "This file is damaged.";
    static const struct {
        uint32_t at, value;
        int bytes;
    } wrong[] = {
        {HEAD, 100, 4}, {HEAD, MADE - 8, 4}, {HEAD, AT_ITEMS + 1, 4}, {HEAD + 4, 5000, 4}, {HEAD + 4, 200, 4},
        {HEAD + 8, MADE, 4}, {HEAD + 12, 81, 4}, {HEAD + 12, 60, 4}, {HEAD + 16, AT_TEXTS, 4}, {HEAD + 20, 2, 4}, {HEAD + 20, 0, 4},
        {HEAD + 24, 0, 4}, {HEAD + 24, 2, 4}, {HEAD + 24, 17, 4}, {HEAD + 32, 1, 4}, {HEAD + 32, 3, 4}, {HEAD + 36, AT_PVM, 4},
        {HEAD + 36, 0xfffffff0, 4}, {HEAD + 40, 0, 4}, {HEAD + 40, 2, 4}, {AT_ITEMS + 13, 8, 1}, {AT_ITEMS + 21, 16, 1},
        {AT_ITEMS + 26, 16, 1}, {AT_PVM + 4, 0x7fffffff, 4}, {AT_PVM + 36, 0xffffffff, 4},
        {AT_PVM + 36, 4000, 4}, {AT_PVM + 44, 12, 2}, {AT_PVM + 44, 512, 2}, {AT_PVM + 46, 0, 2}};
    uint8_t *f = made(0);
    unsigned seed = 1;
    int taken = 0;

    CHECK(argc > 1);
    CHECK(!told(f, MADE));
    CHECK(told(f, 1024) && told(f, MADE - 1) && told(f, 0) && told(f, DOWNLOAD_MOST + 512));
    f[1000] ^= 4;
    CHECK(!strcmp(told(f, MADE), damage));
    free(f);
    for (size_t i = 0; i < sizeof wrong / sizeof *wrong; i++) {
        const char *is = spoilt(wrong[i].at, wrong[i].value, wrong[i].bytes);

        if (!is || strcmp(is, refused)) {
            fprintf(stderr, "downloads: %u at %u: %s\n", (unsigned)wrong[i].value, (unsigned)wrong[i].at, is ? is : "taken");
            bad++;
        }
    }
    {   /* a door leads somewhere, and an odd one of these is none */
        uint8_t *door = made(1);
        door[AT_ITEMS + 23] = 0x10, door[AT_ITEMS + 28] = 4;
        sealed(door, MADE);
        CHECK(!told(door, MADE));
        crypt(door, MADE);
        door[AT_ITEMS + 28] = 99;
        sealed(door, MADE);
        CHECK(told(door, MADE));
        free(door);
    }
    /* bytes changed at random, under a right sum: no harm, whether it is taken or not */
    for (int n = 0; n < 40000; n++) {
        const int changes = 1 + rand_r(&seed) % 4;

        f = made(1);
        for (int i = 0; i < changes; i++) {
            const uint32_t from = rand_r(&seed) % 2 ? AT_MODEL : HEAD, most = from == HEAD ? 460 : 270;

            f[from + (uint32_t)rand_r(&seed) % most] = (uint8_t)rand_r(&seed);
        }
        sealed(f, MADE);
        taken += !told(f, MADE);
        free(f);
    }
    CHECK(taken > 1000 && taken < 39000);
    folder(argv[1]);
    if (argc > 2) {
        const struct downloads *in;

        snprintf(card, sizeof card, "%s/card.bin", argv[2]);
        in = downloads_look();
        printf("downloads: %d events, voices %03x, %s\n", in->events, in->voices, in->trouble[0] ? in->trouble : "all fine");
        for (int i = 0; i < in->events; i++) {
            uint32_t length = 0;
            uint8_t *real;

            printf("  %s %-16s %-10s players %02x\n", in->event[i].name, in->event[i].label, in->event[i].file, in->event[i].players);
            real = native_folder_read(FOLDER, in->event[i].path, DOWNLOAD_MOST, &length);
            CHECK(real && !told(real, length));
            for (int n = 0; n < 1500; n++) { /* and these spoilt too */
                uint8_t *spoil = malloc(length);

                memcpy(spoil, real, length);
                crypt(spoil, length);
                for (int k = 0; k < 3; k++) {
                    spoil[HEAD + (uint32_t)rand_r(&seed) % (k ? length - HEAD : 48)] = (uint8_t)rand_r(&seed);
                }
                sealed(spoil, length);
                (void)told(spoil, length);
                free(spoil);
            }
            free(real);
        }
    }
    puts(bad ? "downloads: failed" : "downloads: ok");
    return bad != 0;
}
