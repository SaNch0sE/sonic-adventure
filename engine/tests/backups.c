#define SA_TEST_FR 1
/* backups DIR: a player's backups of the card in DIR, made, named, used and deleted, with a switch stopped at each of
 * its steps */
#include "../native/card.c"
#include "../native/backups.c"

#include <pthread.h>

static int bad;
#define CHECK(test) ((test) ? (void)0 : (void)(bad++, fprintf(stderr, "backups: line %d: %s\n", __LINE__, #test)))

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

static char at[512], kept[600], saves[600];
static struct native_backup list[NATIVE_BACKUPS];

/* a run of the program from its start, with the game's library up */
static void start(void)
{
    native_card_wait();
    loaded = mounted = closed = unwritten = 0;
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

/* a save whose bytes are all number, as buMakeBackupFileImage lays one out */
#define SAVE_BLOCKS 3
static int save(int number)
{
    static uint8_t image[SAVE_BLOCKS * BLOCK];
    uint16_t crc = 0;

    memset(image, number, sizeof image);
    memset(image, 0, 128);
    set_half(image + HEADER_SIZE, sizeof image - 128);
    for (size_t i = 0; i < sizeof image; i++) {
        crc ^= (uint16_t)(image[i] << 8);
        for (int bit = 0; bit < 8; bit++) {
            crc = (uint16_t)(crc & 0x8000 ? crc << 1 ^ 0x1021 : crc << 1);
        }
    }
    set_half(image + HEADER_SUM, crc);
    return buSaveFile(0, "SAVE", image, SAVE_BLOCKS, NULL, 0) == BUD_ERR_OK;
}
static int holds(void)
{
    static uint8_t read[SAVE_BLOCKS * BLOCK];

    return buLoadFile(0, "SAVE", read, SAVE_BLOCKS) == BUD_ERR_OK ? read[200] : -1;
}
/* what the next run finds */
static int next_run(void)
{
    start();
    CHECK(native_card_check() != NATIVE_CARD_DAMAGED);
    play();
    return holds();
}

static struct tm when(int day, int hour, int second)
{
    return (struct tm){.tm_year = 126, .tm_mon = 11, .tm_mday = day, .tm_hour = hour, .tm_min = 5, .tm_sec = second};
}
static int make(const char *name, int day, int second)
{
    struct tm now = when(day, 20, second);

    return native_backup_make(name, &now);
}
static int use(const struct native_backup *backup)
{
    struct tm now = when(30, 9, 0);

    return native_backup_use(backup, &now);
}

static void empty(void)
{
    char path[1200];
    DIR *dir = opendir(saves);

    native_card_wait();
    for (struct dirent *e; dir && (e = readdir(dir));) {
        snprintf(path, sizeof path, "%s/%s", saves, e->d_name);
        remove(path);
    }
    if (dir) {
        closedir(dir);
    }
    rmdir(saves);
    remove(at), remove(kept);
    snprintf(path, sizeof path, "%s.new", at), remove(path);
    snprintf(path, sizeof path, "%s.damaged", at), remove(path);
    start(), play();
}
static void put_file(const char *name, long size)
{
    char path[1200];
    FILE *file;

    snprintf(path, sizeof path, "%s/%s", saves, name);
    file = fopen(path, "wb");
    for (long i = 0; i < size; i++) {
        fputc(0, file);
    }
    fclose(file);
}
/* the names in the list's order, with a bar after each */
static const char *names(void)
{
    static char text[4096];
    int n = native_backups(list, NATIVE_BACKUPS);

    text[0] = 0;
    for (int i = 0; i < n; i++) {
        strcat(strcat(text, list[i].automatic ? "*" : list[i].name), "|");
    }
    return text;
}
static struct native_backup *named(const char *name)
{
    int n = native_backups(list, NATIVE_BACKUPS);

    for (int i = 0; i < n; i++) {
        if (!strcmp(list[i].name, name)) {
            return &list[i];
        }
    }
    CHECK(!"a backup of that name");
    return &list[0];
}
static int count(const char *name)
{
    int n = native_backups(list, NATIVE_BACKUPS), same = 0;

    for (int i = 0; i < n; i++) {
        same += !strcmp(list[i].name, name);
    }
    return same;
}

int main(int argc, char **argv)
{
    char before[NATIVE_BACKUP_FILE];

    snprintf(at, sizeof at, "%s/card.bin", argc > 1 ? argv[1] : ".");
    snprintf(kept, sizeof kept, "%s.old", at);
    snprintf(saves, sizeof saves, "%s/saves", argc > 1 ? argv[1] : ".");
    native_card_spare = 1;

    /* no folder yet, and no save before the last */
    empty();
    CHECK(!strcmp(names(), ""));

    /* made with a name of its own, or numbered past the last; the newest first, the card before the last above them */
    save(1), save(2);
    CHECK(make(NULL, 10, 0) && make("Before Chaos 4", 12, 0) && make(NULL, 11, 0));
    native_card_wait();
    CHECK(!strcmp(names(), "*|Before Chaos 4|Copie 2|Copie 1|"));
    CHECK(list[1].when.tm_mday == 12 && list[1].when.tm_hour == 20 && list[1].when.tm_mon == 11);
    CHECK(!strcmp(list[1].file, "2026-12-12_20-05-00 Before Chaos 4.bin"));
    CHECK(native_backup_whole(&list[0]) && native_backup_whole(&list[1]));

    /* a file of the card, from a backup */
    {
        uint8_t file[2 * BLOCK];

        CHECK(native_backup_file(named("Copie 1"), "SAVE", file, sizeof file) == sizeof file && file[600] == 2);
        CHECK(native_backup_file(named("Copie 1"), "NONE", file, sizeof file) == 0);
    }

    /* a new name keeps the place, and two may share a name and even a second */
    CHECK(native_backup_rename(named("Copie 1"), "Zebra") && !strcmp(names(), "*|Before Chaos 4|Copie 2|Zebra|"));
    CHECK(native_backup_rename(named("Zebra"), "Copie 2") && count("Copie 2") == 2);
    CHECK(make("Twin", 13, 0) && make("Twin", 13, 0) && count("Twin") + count("Twin 2") == 2);
    /* the same name again changes nothing, nor does one with nothing left of it */
    CHECK(native_backup_rename(named("Before Chaos 4"), "Before Chaos 4") && count("Before Chaos 4") == 1);
    CHECK(!native_backup_rename(named("Before Chaos 4"), "") && !native_backup_rename(named("Before Chaos 4"), " /.. "));
    CHECK(count("Before Chaos 4") == 1);
    /* what a file's name can't hold is left out, and a long one is cut between letters */
    CHECK(native_backup_rename(named("Before Chaos 4"), "a/b\\c:d*e?f\"g<h>i|j\n. ") && count("abcdefghij") == 1);
    CHECK(native_backup_rename(named("abcdefghij"), "Перед Хаосом чотири, ґанок і їжак") &&
          count("Перед Хаосом чотири, ґан") == 1);
    /* the card before the last has no name to change, and isn't the player's to delete */
    native_backups(list, NATIVE_BACKUPS);
    CHECK(!native_backup_rename(&list[0], "x") && !native_backup_delete(&list[0]) && access(kept, F_OK) == 0);
    /* a deleted one is gone, and a second time says so */
    {
        struct native_backup gone = *named("Twin");

        CHECK(native_backup_delete(&gone) && !native_backup_delete(&gone));
    }

    /* files put there by hand: one without a date has its file's, and what isn't a card can't be used */
    empty(), save(1), native_card_wait();
    CHECK(make("Mine", 10, 0));
    put_file("notes.txt", 5), put_file("Copied.bin", 1000), put_file("2026-13-45_99-99-99 Odd.bin", CARD_BYTES);
    put_file("2026-12-24_20-05-00 half.bin.new", 1000);
    native_backups(list, NATIVE_BACKUPS);
    CHECK(count("Mine") == 1 && count("Copied") == 1 && count("notes") == 0 && count("half") == 0);
    CHECK(named("Copied")->when.tm_year >= 125 && count("2026-13-45_99-99-99 Odd") == 1);
    CHECK(native_backup_file(named("Copied"), "SAVE", staged, 512) == -1);
    CHECK(!native_backup_whole(named("Copied")) && !native_backup_whole(named("2026-13-45_99-99-99 Odd")));
    CHECK(!use(named("Copied")) && next_run() == 1);
    /* it takes a date in its name as it is renamed, so that it stays where it was */
    CHECK(native_backup_rename(named("Copied"), "Theirs") && dated(named("Theirs")->file, &list[0].when));

    /* a switch: the chosen card is the card and the one before it, and the card till now is kept */
    empty(), save(1), make("One", 10, 0), save(2), save(3);
    CHECK(use(named("One")));
    CHECK(!save(9)); /* the game's memory still holds the other: it can't write till the restart */
    CHECK(next_run() == 1 && count(NATIVE_BACKUP_SWITCH) == 1);
    CHECK(!truncate(at, 1000) && next_run() == 1); /* damaged now, the chosen one comes back */
    /* and back again. the card is in the list by now, so nothing is kept twice */
    CHECK(use(named(NATIVE_BACKUP_SWITCH)) && next_run() == 3 && count(NATIVE_BACKUP_SWITCH) == 1);
    /* the card before the last is one to use, though the switch writes over its file */
    save(4), save(5), native_card_wait();
    native_backups(list, NATIVE_BACKUPS);
    CHECK(list[0].automatic && use(&list[0]) && next_run() == 4);

    /* three kept by switches stay, and one the player named is theirs */
    empty(), save(1), make("One", 1, 0);
    for (int i = 0; i < 6; i++) {
        struct tm now = when(10 + i, 9, 0);

        save(10 + i);
        CHECK(native_backup_use(named("One"), &now) && next_run() == 1);
        if (i == 0) {
            CHECK(native_backup_rename(named(NATIVE_BACKUP_SWITCH), "Mine"));
        }
    }
    CHECK(count(NATIVE_BACKUP_SWITCH) == 3 && count("Mine") == 1 && count("One") == 1);
    CHECK(named(NATIVE_BACKUP_SWITCH)->when.tm_mday == 15);

    /* no room for the copy: nothing is switched. a file in the folder's place stands for the full card */
    empty(), save(1), make("One", 10, 0), save(2), native_card_wait();
    CHECK(!chmod(saves, 0555));
    if (access(saves, W_OK)) {
        CHECK(!use(named("One")) && !make("Two", 11, 0));
        CHECK(save(3) && next_run() == 3);
    }
    chmod(saves, 0755);

    /* a switch stopped after each of its steps leaves the card till now or the chosen one, whole */
    for (int step = 0; step < 3; step++) {
        empty(), save(1), make("One", 10, 0), save(2), native_card_wait();
        CHECK(unfiled(at, staged) == SA_OK && native_backup_whole(named("One")));
        make(NATIVE_BACKUP_SWITCH, 30, 0);
        if (step > 0) {
            CHECK(path_of(named("One"), before, sizeof before) && unfiled(before, staged) == SA_OK && filed(staged));
        }
        if (step > 1) {
            CHECK(filed(staged));
        }
        CHECK(next_run() == (step ? 1 : 2) && count(NATIVE_BACKUP_SWITCH) == 1);
    }

    /* a damaged card with no whole copy beside it takes the newest whole backup, and stays as the damaged one */
    empty(), save(1), make("One", 10, 0), save(2), make("Two", 11, 0), save(3), native_card_wait();
    put_file("2026-12-20_10-00-00 Broken.bin", 1000);
    CHECK(!truncate(at, 1000) && !truncate(kept, 1000));
    start();
    CHECK(native_card_check() == NATIVE_CARD_DAMAGED);
    CHECK(native_backup_newest(&list[0]) && !strcmp(list[0].name, "Two") && use(&list[0]) && next_run() == 2);
    CHECK(count(NATIVE_BACKUP_SWITCH) == 0);
    snprintf(before, sizeof before, "%s.damaged", at);
    CHECK(access(before, F_OK) == 0);

    /* more than the list holds: the newest are the ones listed */
    empty(), save(1);
    for (int i = 0; i < NATIVE_BACKUPS + 5; i++) {
        char name[80];

        snprintf(name, sizeof name, "2026-01-01_%02d-%02d-00 n%d.bin", i / 60, i % 60, i);
        mkdir(saves, 0777), put_file(name, 10);
    }
    CHECK(native_backups(list, NATIVE_BACKUPS) == NATIVE_BACKUPS && list[0].automatic && !strcmp(list[1].name, "n104"));

    empty();
    printf("backups: %d bad\n", bad);
    return bad != 0;
}
