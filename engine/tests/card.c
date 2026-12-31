/* card DIR: the memory card's file in DIR as a run stops at any point of a save, and as the file is damaged after.
 * a player's saves come back from the copy beside it, and a card that is whole is left alone */
#include "../native/card.c"

#include <pthread.h>
#include <sys/stat.h>
#include <unistd.h>

static int bad;
static char at[512], fresh[600], kept[600], hurt[600];
#define CHECK(test) ((test) ? (void)0 : (void)(bad++, fprintf(stderr, "card: line %d: %s\n", __LINE__, #test)))

/* spare.h's threads */
static void (*spare_run)(void *);
static pthread_t spare_thread;
static void *spare_main(void *arg)
{
    spare_run(arg);
    return NULL;
}
void *native_spare_start(const char *name, void (*run)(void *), void *arg)
{
    (void)name;
    spare_run = run;
    return pthread_create(&spare_thread, NULL, spare_main, arg) ? NULL : &spare_thread;
}
void native_spare_join(void *thread)
{
    pthread_join(*(pthread_t *)thread, NULL);
}

/* a run of the program from its start */
static void start(void)
{
    native_card_wait();
    loaded = mounted = 0;
    memset(card, 0, sizeof card);
    native_card_open(at);
}

static int game_event(int32_t drive, int32_t op, int32_t status, uint32_t param)
{
    return (void)drive, (void)op, (void)status, (void)param, 0;
}

static void play(void)
{
    buSetCompleteCallback(game_event);
    buInit(0, 1, NULL, NULL);
    buExecServer();
}

/* a save as buMakeBackupFileImage lays one out: a 128-byte header with its checksum, no icon, and its bytes */
#define SAVE_BLOCKS 3
static uint8_t image[SAVE_BLOCKS * BLOCK];
static void save(int number)
{
    uint16_t crc = 0;

    memset(image, number, sizeof image);
    memset(image, 0, 128);
    image[0x48] = (sizeof image - 128) & 0xff;
    image[0x49] = (sizeof image - 128) >> 8;
    for (size_t i = 0; i < sizeof image; i++) {
        crc ^= (uint16_t)(image[i] << 8);
        for (int bit = 0; bit < 8; bit++) {
            crc = (uint16_t)(crc & 0x8000 ? crc << 1 ^ 0x1021 : crc << 1);
        }
    }
    set_half(image + 0x46, crc);
    CHECK(buSaveFile(0, "SAVE", image, SAVE_BLOCKS, NULL, 0) == BUD_ERR_OK);
}

/* the number of the save the card holds, or -1 */
static int holds(void)
{
    static uint8_t read[SAVE_BLOCKS * BLOCK];

    return buLoadFile(0, "SAVE", read, SAVE_BLOCKS) == BUD_ERR_OK ? read[200] : -1;
}

static void spoil(const char *path, long offset, long length)
{
    FILE *file = fopen(path, "r+b");

    fseek(file, offset, SEEK_SET);
    for (long i = 0; i < length; i++) {
        fputc(0, file);
    }
    fclose(file);
}

static int there(const char *path)
{
    return access(path, F_OK) == 0;
}

/* a card whose last two saves are 1 and 2, as a run leaves it */
static void two_saves(void)
{
    remove(at), remove(fresh), remove(kept), remove(hurt);
    start(), play();
    save(1), save(2);
    CHECK(holds() == 2);
    native_card_wait();
}

/* each case, with the card written in the call or on a spare thread */
static void cases(int argc, char **argv)
{
    long first = (USER_BLOCKS - 1) * BLOCK;

    snprintf(at, sizeof at, "%s/card.bin", argc > 1 ? argv[1] : ".");
    snprintf(fresh, sizeof fresh, "%s.new", at);
    snprintf(kept, sizeof kept, "%s.old", at);
    snprintf(hurt, sizeof hurt, "%s.damaged", at);

    /* an unharmed card, with what a save that stopped as it was written left beside it */
    two_saves();
    { FILE *file = fopen(fresh, "wb"); fputs("half", file); fclose(file); }
    start(); CHECK(native_card_check() == NATIVE_CARD_FINE); play();
    CHECK(holds() == 2);

    /* a stop between the old file's going and the new one's taking its name: the newest save is there, whole */
    two_saves();
    CHECK(!rename(at, fresh));
    start(); CHECK(native_card_check() == NATIVE_CARD_FINE); play();
    CHECK(holds() == 2 && there(at));

    /* the card's file gone, cut short, or without its directory, or its save's own bytes gone */
    for (int harm = 0; harm < 4; harm++) {
        two_saves();
        if (harm == 0) remove(at);
        if (harm == 1) CHECK(!truncate(at, 1000));
        if (harm == 2) spoil(at, (long)FAT * BLOCK, 2 * BLOCK);
        if (harm == 3) spoil(at, first, BLOCK);
        start(); CHECK(native_card_check() == NATIVE_CARD_RESTORED); play();
        CHECK(holds() == 1);
        CHECK(there(hurt) == (harm != 0));
        /* the restored card is a card like another: the next run says nothing of it, and it takes saves */
        start(); CHECK(native_card_check() == NATIVE_CARD_FINE); play();
        CHECK(holds() == 1);
        save(3);
        start(), play();
        CHECK(holds() == 3);
    }

    /* the copy is damaged too: nothing is written over the player's file */
    two_saves();
    CHECK(!truncate(at, 1000) && !truncate(kept, 1000));
    start(); CHECK(native_card_check() == NATIVE_CARD_DAMAGED);
    { struct stat stat_of; CHECK(!stat(at, &stat_of) && stat_of.st_size == 1000); }

    /* a save whose checksum is wrong in both files is the game's to judge */
    two_saves();
    spoil(at, first, BLOCK), spoil(kept, first, BLOCK);
    start(); CHECK(native_card_check() == NATIVE_CARD_FINE); play();
    CHECK(holds() == 2 || holds() == 0);

    /* no file at all is a new card */
    remove(at), remove(fresh), remove(kept);
    start(); CHECK(native_card_check() == NATIVE_CARD_FINE); play();
    CHECK(holds() == -1);
    native_card_wait();
    CHECK(there(at));

    /* a whole card handed in, as the VMU's own screen does, takes the file's place. the one before it is kept, and a full
     * disk is told where the write is in the call */
    {
        static uint8_t whole[CARD_BYTES];

        two_saves();
        memcpy(whole, native_card_image(), sizeof whole);
        save(3);
        CHECK(native_card_keep(whole));
        start(), play();
        CHECK(holds() == 2 && there(kept));
        if (!native_card_spare) {
            mkdir(fresh, 0777);
            whole[0] ^= 1;
            CHECK(!native_card_keep(whole) && native_card_image()[0] != whole[0]);
            rmdir(fresh);
            CHECK(native_card_keep(whole) && native_card_image()[0] == whole[0]);
        }
    }

    /* lent files: found after the card's own, read by blocks, and first where the card has one of the name. the card's image
     * doesn't change */
    {
        static uint8_t event[3 * 512], got[4 * 512], before[CARD_BYTES];
        char name[16];
        int count = 0, seen = 0;

        two_saves();
        for (size_t i = 0; i < sizeof event; i++) {
            event[i] = (uint8_t)(i / 512 + 1);
        }
        memcpy(before, native_card_image(), sizeof before);
        CHECK(buIsExistFile(0, "LENT_FILE_12") == BUD_ERR_FILE_NOT_FOUND);
        native_lent[0] = (struct native_lent){"LENT_FILE_12", event, 3};
        native_lent[1] = (struct native_lent){"SAVE", event, 1};
        native_lent_count = 2;
        for (int32_t found = buFindFirstFile(0, name); found >= 0; found = buFindNextFile(0, name)) {
            count++;
            seen += !strcmp(name, "LENT_FILE_12");
        }
        CHECK(count >= 3 && seen == 1);
        CHECK(buIsExistFile(0, "LENT_FILE_12") == BUD_ERR_OK && buGetFileSize(0, "LENT_FILE_12") == 3);
        memset(got, 9, sizeof got);
        CHECK(buLoadFile(0, "LENT_FILE_12", got, 9) == BUD_ERR_OK && !memcmp(got, event, sizeof event) && got[3 * 512] == 9);
        CHECK(buLoadFileEx(0, "LENT_FILE_12", got, 2, 1) == BUD_ERR_OK && got[0] == 3 && got[512] == 2);
        CHECK(buLoadFileEx(0, "LENT_FILE_12", got, 3, 1) == BUD_ERR_OK && got[0] == 3);
        CHECK(buGetFileSize(0, "SAVE") == 1 && buIsExistFile(1, "LENT_FILE_12") != BUD_ERR_OK);
        CHECK(!memcmp(before, native_card_image(), sizeof before));
        native_lent_count = 0;
        CHECK(buGetFileSize(0, "SAVE") == SAVE_BLOCKS && buIsExistFile(0, "LENT_FILE_12") == BUD_ERR_FILE_NOT_FOUND);
    }

    /* a write that fails on the spare thread is told by the next save, and a disk that takes files again by the one
     * after. a folder in the new file's place stands for the full disk */
    two_saves();
    if (native_card_spare) {
        mkdir(fresh, 0777);
        save(3), native_card_wait();
        CHECK(buSaveFile(0, "SAVE", image, SAVE_BLOCKS, NULL, 0) == BUD_ERR_WRITE_ERROR);
        rmdir(fresh);
        save(4), save(5);
        start(), play();
        CHECK(holds() == 5);
    }
}

int main(int argc, char **argv)
{
    cases(argc, argv);
    native_card_spare = 1;
    cases(argc, argv);
    native_card_wait();
    printf("card: %d bad\n", bad);
    return bad != 0;
}
