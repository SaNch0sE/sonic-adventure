/* the memory card: the backup library's calls over a 128 KB image of a VMU. the
 * runner names the image's file, and a missing file becomes a new card. where
 * the runner names none, or the new card can't be written, no card is in any
 * socket. a call ends as it returns, so buStat is never busy. the image is read
 * as the game first starts the library, after play has made its engine. each
 * change writes it back by the engine's storage where linked, else by the C
 * library. either writes a new file under the card's name and .new, waits for
 * the disk, and gives that file the card's name once it holds the card whole.
 * so a failed write or a run cut short leaves a whole card. the C library's
 * way keeps the card before the last change too, under the card's name and
 * .old, and load turns to it where the card is missing or damaged. the file
 * system is the VMU's own: a root block, a FAT and a directory. the FAT chains
 * the directory's blocks as it does a file's. an image mounts only once damage
 * finds it whole. a call changes the card only once its change is stored. so
 * each call reads chains that end where the directory says */
#include <errno.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <io.h>
#define fsync _commit
#define fileno _fileno
#else
#include <unistd.h>
#endif

#include "card.h"
#include "native.h"
#include "spare.h"
#include "sa_engine.h"

#define BLOCK 512
#define BLOCKS 256
#define ROOT 255
#define FAT 254
#define DIRECTORY 253
#define DIRECTORY_BLOCKS 13
#define USER_BLOCKS 200
#define FAT_FREE 0xfffc
#define FAT_END 0xfffa
#define ENTRY 32
#define NAME 12
/* the root block's offsets of the card's layout, then a directory entry's
 * offsets of its file */
#define ROOT_FAT 0x46
#define ROOT_FAT_BLOCKS 0x48
#define ROOT_DIRECTORY 0x4a
#define ROOT_DIRECTORY_BLOCKS 0x4c
#define ROOT_USER_BLOCKS 0x50
#define ENTRY_FIRST 2
#define ENTRY_NAME 4
#define ENTRY_BLOCKS 0x18
#define ENTRY_HEADER 0x1a
/* an entry's first byte, for a file of data and for a game. 0 is no file */
#define FILE_DATA 0x33
#define FILE_GAME 0xcc
/* a formatted card's root block starts with FORMATTED_BYTES of these */
#define FORMATTED 0x55
#define FORMATTED_BYTES 16
/* the most blocks a card's game has, as the console's library sets them */
#define GAME_BLOCKS 128

#define BUD_ERR_OK 0
#define BUD_ERR_INVALID_PARAM ((int32_t)0xffffff00)
#define BUD_ERR_NO_DISK ((int32_t)0xffffff01)
#define BUD_ERR_DISK_FULL ((int32_t)0xffffff04)
#define BUD_ERR_FILE_NOT_FOUND ((int32_t)0xffffff05)
#define BUD_ERR_FILE_EXIST ((int32_t)0xffffff06)
#define BUD_ERR_CANNOT_CREATE ((int32_t)0xffffff08)
#define BUD_ERR_EXECFILE_EXIST ((int32_t)0xffffff09)
#define BUD_ERR_ACCESS_DENIED ((int32_t)0xffffff0b)
#define BUD_ERR_WRITE_ERROR ((int32_t)0xffffff40)
#define BUD_FILETYPE_EXECUTABLE 1
#define BUD_OP_MOUNT 1
#define BUD_OP_DELETEFILE 7
#define BUD_OP_LOADFILE 0xb
#define BUD_OP_SAVEFILE 0xc
#define BUD_OP_SAVEEXECFILE 0xd
#define BUD_OP_LOADFILEEX 0xe
#define BUD_OP_REWRITEEXECFILE 0x14

/* a run without an engine links none of these */
#pragma weak sa_storage_read
#pragma weak sa_storage_write

struct sa_engine *native_card_engine;
/* the mounted card, and a save's copy of it until the copy is stored */
static uint8_t card[BLOCKS * BLOCK];
static uint8_t staged[BLOCKS * BLOCK];
static const char *card_path;
static int loaded;
static enum native_card_state found;
static int found_at;
/* the game's callback, as BU_COMPLETECALLBACK declares it */
static int (*complete)(int32_t drive, int32_t op, int32_t status,
                       uint32_t param);
static int mounted;
/* native_card_replace gave the file another card than the game's */
static int closed;

void native_card_open(const char *path)
{
    card_path = path;
}

static uint16_t half(const uint8_t *at)
{
    return (uint16_t)(at[0] | at[1] << 8);
}

static void set_half(uint8_t *at, uint16_t value)
{
    at[0] = (uint8_t)value;
    at[1] = (uint8_t)(value >> 8);
}

/* a word of image's root */
static uint32_t root(const uint8_t *image, uint32_t at)
{
    return half(image + ROOT * BLOCK + at);
}

/* block's word of image's FAT */
static uint8_t *fat_at(uint8_t *image, uint32_t block)
{
    return image + root(image, ROOT_FAT) * BLOCK + block * 2;
}

/* a new card, as a console formats one. every block is free but the root, the
 * FAT and the directory, whose chain runs down */
static void format(uint8_t *image)
{
    /* the layout's nonzero words, by their offset in the root. no call here
     * reads the words with no name */
    static const uint16_t layout[][2] = {
        {0x40, 255},
        {0x44, 255},
        {ROOT_FAT, FAT},
        {ROOT_FAT_BLOCKS, 1},
        {ROOT_DIRECTORY, DIRECTORY},
        {ROOT_DIRECTORY_BLOCKS, DIRECTORY_BLOCKS},
        {ROOT_USER_BLOCKS, USER_BLOCKS},
        {0x52, 31},
        {0x56, 128},
    };

    memset(image, 0, sizeof card);
    memset(image + ROOT * BLOCK, FORMATTED, FORMATTED_BYTES);
    for (uint32_t i = 0; i < sizeof layout / sizeof *layout; i++) {
        set_half(image + ROOT * BLOCK + layout[i][0], layout[i][1]);
    }
    for (uint32_t block = 0; block < BLOCKS; block++) {
        set_half(fat_at(image, block), FAT_FREE);
    }
    for (uint32_t block = DIRECTORY; block > DIRECTORY - DIRECTORY_BLOCKS + 1;
         block--) {
        set_half(fat_at(image, block), (uint16_t)(block - 1));
    }
    set_half(fat_at(image, DIRECTORY - DIRECTORY_BLOCKS + 1), FAT_END);
    set_half(fat_at(image, FAT), FAT_END);
    set_half(fat_at(image, ROOT), FAT_END);
}

static int stored(void)
{
    return native_card_engine && sa_storage_read && sa_storage_write;
}

/* the engine's storage, called under the host's FPU mode. the card takes the
 * call's result as the request's and reuses image once it returns. this needs
 * a storage that ends a request in its call, as the PC backend's does */
static sa_result storage(int write, uint8_t *image)
{
    uint32_t game = native_fpu_host();
    sa_handle request;
    sa_result result;

    result = write ? sa_storage_write(native_card_engine, card_path, image,
                                      sizeof card, &request)
                   : sa_storage_read(native_card_engine, card_path, image,
                                     sizeof card, &request);
    native_fpu_game(game);
    return result;
}

/* the files beside the card's: the card as it is written, the one before the
 * last change, and one found damaged, which a player may want to keep */
#define FRESH ".new"
#define KEPT ".old"
#define HURT ".damaged"
struct beside {
    char name[FILENAME_MAX + sizeof HURT];
};

static struct beside beside(const char *suffix)
{
    struct beside file;

    snprintf(file.name, sizeof file.name, "%s%s", card_path, suffix);
    return file;
}

/* the file at path, into image. it gives SA_OK only for exactly a card's
 * bytes, and SA_ERR_MISSING where no file is there */
static sa_result unfiled(const char *path, uint8_t *image)
{
    FILE *in = fopen(path, "rb");
    sa_result result;

    if (!in) {
        return errno == ENOENT ? SA_ERR_MISSING : SA_ERR_IO;
    }
    result = fread(image, 1, sizeof card, in) == sizeof card && fgetc(in) == EOF
                 ? SA_OK
                 : SA_ERR_INVALID;
    fclose(in);
    return result;
}

/* put the file from in to's place. the C library's rename takes no file's
 * place on Windows, and on the Vita it removes that file first */
static int moved(const char *from, const char *to)
{
    remove(to);
    return !rename(from, to);
}

int native_card_write(const char *path, const uint8_t *image)
{
    static uint8_t back[BLOCKS * BLOCK];
    FILE *out = fopen(path, "wb");
    int whole;

    if (!out) {
        return 0;
    }
    whole = fwrite(image, 1, sizeof card, out) == sizeof card;
    whole = !fflush(out) && !fsync(fileno(out)) && whole;
    whole = !fclose(out) && whole;
    whole = whole && unfiled(path, back) == SA_OK &&
            !memcmp(back, image, sizeof back);
    if (!whole) {
        remove(path);
    }
    return whole;
}

/* write image as the card's file. a new file beside it is written, waited for
 * and read back. then the card's file becomes the kept one, and the new file
 * the card's. a run can stop between any two of these, and one of the three is
 * a whole card then, which load finds. it gives 1 where all went well. else it
 * gives 0, with the card's file as it was and the new one removed */
static int filed(const uint8_t *image)
{
    struct beside fresh = beside(FRESH), kept = beside(KEPT);
    int whole = 1, had = 0;
    FILE *old;

    if (!native_card_write(fresh.name, image)) {
        return 0;
    }
    if ((old = fopen(card_path, "rb"))) {
        fclose(old);
        had = 1;
        whole = moved(card_path, kept.name);
    }
    if (whole && rename(fresh.name, card_path)) {
        whole = 0;
        if (had) {
            rename(kept.name, card_path);
        }
    }
    if (!whole) {
        remove(fresh.name);
    }
    return whole;
}

int native_card_spare;
/* the change a spare thread writes, the thread, and whether its last failed */
static uint8_t given[BLOCKS * BLOCK];
static void *writer;
static int unwritten;

static void write_given(void *unused)
{
    (void)unused;
    unwritten = !filed(given);
    if (unwritten) {
        fprintf(stderr, "sa1: can't write the card at %s\n", card_path);
    }
}

void native_card_wait(void)
{
    if (writer) {
        native_spare_join(writer);
        writer = NULL;
    }
}

/* image where the card is kept: 1 once it is there, or on its way there */
static int store(uint8_t *image)
{
    int kept;

    native_card_wait();
    if (closed) {
        return 0;
    }
    if (native_card_spare && !stored() && !unwritten) {
        memcpy(given, image, sizeof given);
        if ((writer = native_spare_start("save", write_given, NULL))) {
            return 1;
        }
    }
    kept = stored() ? storage(1, image) == SA_OK : filed(image);
    unwritten = !kept;

    if (!kept) {
        fprintf(stderr, "sa1: can't write the card at %s\n", card_path);
    }
    return kept;
}

/* the nth entry of image's directory, or null past its end */
static uint8_t *entry_at(uint8_t *image, int n)
{
    uint32_t block = root(image, ROOT_DIRECTORY);
    uint32_t per_block = BLOCK / ENTRY;

    if ((uint32_t)n >= root(image, ROOT_DIRECTORY_BLOCKS) * per_block) {
        return NULL;
    }
    for (uint32_t i = (uint32_t)n / per_block; i; i--) {
        block = half(fat_at(image, block));
    }
    return image + block * BLOCK + (uint32_t)n % per_block * ENTRY;
}

/* the nth entry a card reads, or null past the last. the console's library
 * reads one entry for each user block, though the directory has room for
 * more */
static uint8_t *slot_at(uint8_t *image, int n)
{
    return (uint32_t)n < root(image, ROOT_USER_BLOCKS) ? entry_at(image, n)
                                                       : NULL;
}

static uint8_t *entry_named(uint8_t *image, const char *name)
{
    uint8_t *entry;

    for (int n = 0; (entry = slot_at(image, n)); n++) {
        if (entry[0] &&
            !strncmp((const char *)entry + ENTRY_NAME, name, NAME)) {
            return entry;
        }
    }
    return NULL;
}

/* the entry of image's game, or null where it holds none */
static uint8_t *game_of(uint8_t *image)
{
    uint8_t *entry;

    for (int n = 0; (entry = slot_at(image, n)) && entry[0] != FILE_GAME; n++) {
    }
    return entry;
}

/* what keeps image from being a card to mount, or null where nothing does.
 * *file is the entry of a file at fault, or null */
static const char *damage(uint8_t *image, const uint8_t **file)
{
    uint8_t taken[BLOCKS] = {0};
    uint32_t fat = root(image, ROOT_FAT);
    uint32_t user = root(image, ROOT_USER_BLOCKS);
    uint32_t block = root(image, ROOT_DIRECTORY);
    uint8_t *entry;

    *file = NULL;
    if (fat >= ROOT) {
        return "its FAT doesn't lie below the root";
    }
    if (root(image, ROOT_FAT_BLOCKS) != 1) {
        return "its FAT isn't one block long";
    }
    if (user > fat) {
        return "its user blocks reach its FAT";
    }
    taken[fat] = 1;
    for (uint32_t left = root(image, ROOT_DIRECTORY_BLOCKS); left; left--) {
        if (block < user) {
            return "its directory lies among its user blocks";
        }
        if (block >= ROOT || taken[block]) {
            return "its directory's chain is broken";
        }
        taken[block] = 1;
        block = half(fat_at(image, block));
    }
    if (block != FAT_END || !root(image, ROOT_DIRECTORY_BLOCKS)) {
        return "its directory's chain is broken";
    }
    for (int n = 0; (entry = entry_at(image, n)); n++) {
        uint32_t blocks = entry[0] ? half(entry + ENTRY_BLOCKS) : 0;

        *file = entry;
        block = half(entry + ENTRY_FIRST);
        for (uint32_t left = blocks; left; left--) {
            if (block == FAT_END) {
                return "a file's chain ends before the file";
            }
            if (block >= user) {
                return "a file's chain leaves the user blocks";
            }
            if (taken[block]) {
                return "a file's chain takes a block twice";
            }
            taken[block] = 1;
            block = half(fat_at(image, block));
        }
        /* a file of no blocks has no chain to end */
        if (blocks && block != FAT_END) {
            return "a file's chain doesn't end with the file";
        }
    }
    *file = NULL;
    return NULL;
}

static int formatted(const uint8_t *image)
{
    for (int i = 0; i < FORMATTED_BYTES; i++) {
        if (image[ROOT * BLOCK + i] != FORMATTED) {
            return 0;
        }
    }
    return 1;
}

/* the offsets of a save's header, which its file starts with: its icons, the
 * kind of its eyecatch, its checksum and its bytes past them */
#define HEADER 128
#define HEADER_ICONS 0x40
#define HEADER_EYECATCH 0x44
#define HEADER_SUM 0x46
#define HEADER_SIZE 0x48

/* the first file of saves in image whose bytes don't add up to its header's
 * checksum, as buCalcCRC counts them, or null. a file too short for what its
 * header says has none to go by, as the light editor's haven't */
static const uint8_t *unsummed(uint8_t *image)
{
    static const uint32_t eyecatch[] = {0, 8064, 4544, 2048};
    static uint8_t file[BLOCKS * BLOCK];
    uint8_t *entry;

    for (int n = 0; (entry = slot_at(image, n)); n++) {
        uint32_t blocks = half(entry + ENTRY_BLOCKS);
        uint32_t block = half(entry + ENTRY_FIRST);
        uint32_t size, kind;
        uint16_t told, sum = 0;

        if (entry[0] != FILE_DATA || !blocks) {
            continue;
        }
        for (uint32_t i = 0; i < blocks; i++) {
            memcpy(file + i * BLOCK, image + block * BLOCK, BLOCK);
            block = half(fat_at(image, block));
        }
        size = half(file + HEADER_SIZE) |
               (uint32_t)half(file + HEADER_SIZE + 2) << 16;
        /* zeros add up to their own checksum, and no save is empty */
        if (!size) {
            return entry;
        }
        kind = half(file + HEADER_EYECATCH);
        if (kind > 3 || size > sizeof file) {
            continue;
        }
        size += HEADER + half(file + HEADER_ICONS) * BLOCK + eyecatch[kind];
        if (size > blocks * BLOCK) {
            continue;
        }
        told = half(file + HEADER_SUM);
        set_half(file + HEADER_SUM, 0);
        for (uint32_t i = 0; i < size; i++) {
            sum ^= (uint16_t)(file[i] << 8);
            for (int bit = 0; bit < 8; bit++) {
                sum = (uint16_t)(sum & 0x8000 ? sum << 1 ^ 0x1021 : sum << 1);
            }
        }
        if (sum != told) {
            return entry;
        }
    }
    return NULL;
}

/* how good a card image is: none to mount, one with a save that doesn't add
 * up, or a whole one */
enum quality { UNFIT, UNSOUND, WHOLE };
static enum quality quality_of(uint8_t *image)
{
    const uint8_t *file;

    if (!formatted(image) || damage(image, &file)) {
        return UNFIT;
    }
    return unsummed(image) ? UNSOUND : WHOLE;
}

/* where the card's file is missing, or worse than a file beside it, that file
 * takes its place, and 1 is given. the new file is the first to look at: a run
 * that stopped as it took the card's name left the newest card there. the
 * card's own file stays, as the damaged one */
static int restored(int missing, enum quality had)
{
    struct beside fresh = beside(FRESH), kept = beside(KEPT);
    struct beside hurt = beside(HURT);
    int newest = 1;

    if (unfiled(fresh.name, staged) != SA_OK || quality_of(staged) != WHOLE) {
        newest = 0;
        if (unfiled(kept.name, staged) != SA_OK ||
            quality_of(staged) <= had) {
            return 0;
        }
    }
    if (!missing && !moved(card_path, hurt.name)) {
        return 0;
    }
    /* filed writes the new file's name, so the new file is renamed instead */
    if (newest ? !!rename(fresh.name, card_path) : !filed(staged)) {
        fprintf(stderr, "sa1: can't write the card at %s\n", card_path);
    }
    memcpy(card, staged, sizeof card);
    fprintf(stderr, "sa1: the card at %s was %s, and is now its %s copy\n",
            card_path, missing ? "missing" : "damaged",
            newest ? "newest" : "kept");
    /* nothing is lost where the newest card only lacked its name */
    if (!missing || !newest) {
        found = NATIVE_CARD_RESTORED;
    }
    return 1;
}

/* the card's file into card, by the engine's storage or the C library */
static sa_result fetched(void)
{
    return stored() ? storage(0, card) : unfiled(card_path, card);
}

/* the image, or a new card where no file is there. a new card that can't be
 * written is no card, so the game takes none, as no save would last. any other
 * file must hold a formatted card that damage accepts, or a file beside it
 * takes its place. else found says so, and the file stays as it was */
static void load(void)
{
    const uint8_t *file;
    const char *why;
    sa_result result;

    loaded = 1;
    found = NATIVE_CARD_FINE;
    result = fetched();
    if (result == SA_OK && quality_of(card) == WHOLE) {
        return;
    }
    if (restored(result == SA_ERR_MISSING,
                 result == SA_OK ? quality_of(card) : UNFIT)) {
        return;
    }
    if (result == SA_ERR_MISSING) {
        format(card);
        fprintf(stderr, "sa1: a new card at %s\n", card_path);
        if (!store(card)) {
            card_path = NULL;
        }
        return;
    }
    if (result == SA_OK && !formatted(card)) {
        result = SA_ERR_INVALID;
    }
    if (result != SA_OK) {
        fprintf(stderr, "sa1: no card at %s\n", card_path);
        found = NATIVE_CARD_DAMAGED;
        return;
    }
    if ((why = damage(card, &file))) {
        fprintf(stderr, "sa1: a damaged card at %s: %s%s%.*s\n", card_path, why,
                file ? ": " : "", file ? NAME : 0,
                file ? (const char *)file + ENTRY_NAME : "");
        found = NATIVE_CARD_DAMAGED;
        return;
    }
    if ((file = unsummed(card))) {
        fprintf(stderr, "sa1: a save on the card doesn't add up: %.*s\n", NAME,
                (const char *)file + ENTRY_NAME);
    }
}

enum native_card_state native_card_check(void)
{
    if (card_path && !loaded) {
        load();
    }
    return found;
}

/* whether a card is in the socket. the first call reads its image */
const char *native_card_path(void)
{
    return card_path;
}

const uint8_t *native_card_image(void)
{
    return card_path && native_card_check() != NATIVE_CARD_DAMAGED ? card : NULL;
}

int native_card_read_whole(const char *path, uint8_t *image)
{
    return unfiled(path, image) == SA_OK && quality_of(image) == WHOLE;
}

uint32_t native_card_extract(uint8_t *image, const char *name, uint8_t *to,
                             uint32_t size)
{
    const uint8_t *entry = entry_named(image, name);
    uint32_t blocks = entry ? half(entry + ENTRY_BLOCKS) : 0;
    uint32_t block = entry ? half(entry + ENTRY_FIRST) : 0, done = 0;

    for (; blocks && done < size; blocks--) {
        uint32_t part = size - done < BLOCK ? size - done : BLOCK;

        memcpy(to + done, image + block * BLOCK, part);
        done += part;
        block = half(fat_at(image, block));
    }
    return done;
}

int native_card_replace(const uint8_t *image)
{
    struct beside kept = beside(KEPT), hurt = beside(HURT);

    native_card_wait();
    if (native_card_check() == NATIVE_CARD_DAMAGED) {
        moved(card_path, hurt.name);
    }
    if (!filed(image)) {
        return 0;
    }
    closed = 1;
    if (!filed(image)) {
        remove(kept.name);
    }
    return 1;
}

static int inserted(void)
{
    if (card_path && native_card_check() == NATIVE_CARD_DAMAGED) {
        exit(2);
    }
    return card_path != NULL;
}

static uint32_t free_blocks(uint8_t *image)
{
    uint32_t count = 0;

    for (uint32_t block = 0; block < root(image, ROOT_USER_BLOCKS); block++) {
        count += half(fat_at(image, block)) == FAT_FREE;
    }
    return count;
}

/* the blocks image has free for a game. a game lies in the card's blocks from
 * the first up, in at most GAME_BLOCKS of the user blocks. so its room ends at
 * the first of those that isn't free */
static uint32_t game_room(uint8_t *image)
{
    uint32_t most = root(image, ROOT_USER_BLOCKS);
    uint32_t count = 0;

    if (most > GAME_BLOCKS) {
        most = GAME_BLOCKS;
    }
    while (count < most && half(fat_at(image, count)) == FAT_FREE) {
        count++;
    }
    return count;
}

static int32_t last_error;

static int32_t done(int32_t drive, int32_t op, int32_t result)
{
    last_error = result;
    if (complete) {
        complete(drive, op, result, 0);
    }
    return result;
}

/* the library starts afresh, as the console's does. buExecServer then mounts
 * the card again and reports it to the game's callback. card_init clears the
 * game's record of its drives. a save waits for that report */
int32_t buInit(int32_t capacity, int32_t drives, void *work,
               void (*ready)(void))
{
    (void)capacity, (void)drives, (void)work;
    mounted = 0;
    inserted();
    if (ready) {
        ready();
    }
    return 0;
}

void buExecServer(void)
{
    if (complete && !mounted && inserted()) {
        mounted = 1;
        complete(0, BUD_OP_MOUNT, BUD_ERR_OK, 0);
    }
}

void buDisableServer(void)
{
}

void buSetCompleteCallback(int (*function)(int32_t drive, int32_t op,
                                           int32_t status, uint32_t param))
{
    complete = function;
}

void buSetProgressCallback(void *function)
{
    (void)function;
}

/* the result of the last operation done, which the releases after Japan's read
 * once a save is over */
int32_t buGetLastError(int32_t drive)
{
    return drive == 0 && mounted ? last_error : BUD_ERR_NO_DISK;
}

/* those releases have a card whose free blocks lie apart put in order for an
 * executable file, which needs them in one run. the shim moves no blocks, and
 * says so, and the game then reports the card full */
int32_t buDefragDisk(int32_t drive, void *work)
{
    (void)work;
    return drive == 0 && mounted ? BUD_ERR_WRITE_ERROR : BUD_ERR_NO_DISK;
}

int32_t buStat(int32_t drive)
{
    return drive == 0 && mounted ? 0 : BUD_ERR_NO_DISK;
}

int32_t buIsReady(int32_t drive)
{
    return drive == 0 && mounted;
}

/* BUS_DISKINFO, as shinobi.h lays it out */
struct disk_info {
    uint8_t volume[32];
    uint16_t total_blocks, total_user_blocks, free_blocks, free_user_blocks,
        total_exe_blocks, free_exe_blocks, block_size, icon_no;
    uint8_t time[8];
};

/* a card the server has yet to mount answers nothing, and info stays as it
 * was */
int32_t buGetDiskInfo(int32_t drive, struct disk_info *info)
{
    if (drive != 0 || !mounted) {
        return BUD_ERR_NO_DISK;
    }
    memset(info, 0, sizeof *info);
    info->total_blocks = BLOCKS;
    info->total_user_blocks = (uint16_t)root(card, ROOT_USER_BLOCKS);
    info->free_blocks = (uint16_t)free_blocks(card);
    info->free_user_blocks = info->free_blocks;
    info->block_size = BLOCK;
    return BUD_ERR_OK;
}

/* the blocks a new file of type has room for, as the console's library counts
 * them. a game's are game_room's. any other file's are the free user blocks */
int32_t buGetDiskFree(int32_t drive, int32_t type)
{
    if (drive != 0 || !mounted) {
        return BUD_ERR_NO_DISK;
    }
    return (int32_t)(type == BUD_FILETYPE_EXECUTABLE ? game_room(card)
                                                     : free_blocks(card));
}

struct native_lent native_lent[NATIVE_LENT];
int native_lent_count;
int (*native_card_hides)(const char *name);
static int lent_at;

static const struct native_lent *lent_named(int32_t drive, const char *name)
{
    for (int i = 0; drive == 0 && mounted && i < native_lent_count; i++) {
        if (!strcmp(native_lent[i].name, name)) {
            return &native_lent[i];
        }
    }
    return NULL;
}

/* the card's own files, and then the lent ones */
static int32_t find_from(char *name)
{
    uint8_t *entry;

    while ((entry = slot_at(card, found_at))) {
        found_at++;
        if (entry[0]) {
            char own[NAME + 1] = {0};

            memcpy(own, entry + ENTRY_NAME, NAME);
            if (!native_card_hides || !native_card_hides(own)) {
                memcpy(name, own, sizeof own);
                return BUD_ERR_OK;
            }
        }
    }
    if (lent_at < native_lent_count) {
        strcpy(name, native_lent[lent_at++].name);
        return BUD_ERR_OK;
    }
    return BUD_ERR_FILE_NOT_FOUND;
}

int32_t buFindFirstFile(int32_t drive, char *name)
{
    if (drive != 0 || !mounted) {
        return BUD_ERR_NO_DISK;
    }
    found_at = lent_at = 0;
    return find_from(name);
}

int32_t buFindNextFile(int32_t drive, char *name)
{
    return drive == 0 && mounted ? find_from(name) : BUD_ERR_NO_DISK;
}

/* the name of the card's game. a card with none answers
 * BUD_ERR_FILE_NOT_FOUND, and name stays as it was */
int32_t buFindExecFile(int32_t drive, char *name)
{
    uint8_t *entry;

    if (drive != 0 || !mounted) {
        return BUD_ERR_NO_DISK;
    }
    if (!(entry = game_of(card))) {
        return BUD_ERR_FILE_NOT_FOUND;
    }
    memcpy(name, entry + ENTRY_NAME, NAME);
    name[NAME] = '\0';
    return BUD_ERR_OK;
}

int32_t buGetFileSize(int32_t drive, const char *name)
{
    const struct native_lent *lent = lent_named(drive, name);
    uint8_t *entry = drive == 0 && mounted ? entry_named(card, name) : NULL;

    if (lent) {
        return (int32_t)lent->blocks;
    }
    return entry ? half(entry + ENTRY_BLOCKS) : BUD_ERR_FILE_NOT_FOUND;
}

/* BUD_ERR_OK where the card holds name's file, and BUD_ERR_FILE_NOT_FOUND where
 * it holds none. a drive with no mounted card answers BUD_ERR_NO_DISK */
int32_t buIsExistFile(int32_t drive, const char *name)
{
    if (drive != 0 || !mounted) {
        return BUD_ERR_NO_DISK;
    }
    return lent_named(drive, name) || entry_named(card, name) ? BUD_ERR_OK : BUD_ERR_FILE_NOT_FOUND;
}

/* read name's blocks into buffer from its block first on, at most blocks of
 * them. a read past the file's end stops there and succeeds */
static int32_t load_file(int32_t drive, int32_t op, const char *name,
                         void *buffer, uint32_t first, uint32_t blocks)
{
    uint8_t *entry = drive == 0 && mounted ? entry_named(card, name) : NULL;
    const struct native_lent *lent = lent_named(drive, name);
    uint8_t *to = buffer;
    uint32_t block;

    if (lent) {
        if (first < lent->blocks) {
            blocks = blocks < lent->blocks - first ? blocks : lent->blocks - first;
            memcpy(to, lent->file + first * BLOCK, blocks * BLOCK);
        }
        return done(drive, op, BUD_ERR_OK);
    }
    if (!entry) {
        return done(drive, op, BUD_ERR_FILE_NOT_FOUND);
    }
    block = half(entry + ENTRY_FIRST);
    for (uint32_t at = 0; at < half(entry + ENTRY_BLOCKS) && blocks; at++) {
        if (at >= first) {
            memcpy(to, card + block * BLOCK, BLOCK);
            to += BLOCK;
            blocks--;
        }
        block = half(fat_at(card, block));
    }
    return done(drive, op, BUD_ERR_OK);
}

int32_t buLoadFile(int32_t drive, const char *name, void *buffer,
                   uint32_t blocks)
{
    return load_file(drive, BUD_OP_LOADFILE, name, buffer, 0, blocks);
}

int32_t buLoadFileEx(int32_t drive, const char *name, void *buffer,
                     uint32_t first, uint32_t blocks)
{
    return load_file(drive, BUD_OP_LOADFILEEX, name, buffer, first, blocks);
}

/* the flash holds no internet settings. its partition never opens, so mail.c
 * reads nothing from it */
int32_t fmMngInit(int32_t partition, void *work)
{
    (void)partition, (void)work;
    return -1;
}

/* free the blocks of entry's file */
static void release(uint8_t *image, const uint8_t *entry)
{
    uint32_t block = half(entry + ENTRY_FIRST);

    for (uint32_t held = half(entry + ENTRY_BLOCKS); held; held--) {
        uint8_t *word = fat_at(image, block);

        block = half(word);
        set_half(word, FAT_FREE);
    }
}

/* the first entry of image's directory that holds no file, with name alone in
 * it. null where each holds one */
static uint8_t *new_entry(uint8_t *image, const char *name)
{
    uint8_t *entry;

    for (int n = 0; (entry = slot_at(image, n)) && entry[0]; n++) {
    }
    if (entry) {
        memset(entry, 0, ENTRY);
        strncpy((char *)entry + ENTRY_NAME, name, NAME);
    }
    return entry;
}

/* write name's file, blocks long, from from into image, in place of any file
 * of that name. it gives BUD_ERR_OK, or the error that refuses it with image
 * as it was. the replaced file's blocks count as room, and a new name needs a
 * free entry */
static int32_t put(uint8_t *image, const char *name, const uint8_t *from,
                   uint32_t blocks)
{
    uint8_t *entry = entry_named(image, name);
    uint32_t held = entry ? half(entry + ENTRY_BLOCKS) : 0;
    uint32_t block;
    uint8_t *link;

    if (blocks > free_blocks(image) + held) {
        return BUD_ERR_DISK_FULL;
    }
    if (!entry && !(entry = new_entry(image, name))) {
        return BUD_ERR_CANNOT_CREATE;
    }
    release(image, entry);
    entry[0] = FILE_DATA;
    set_half(entry + ENTRY_BLOCKS, (uint16_t)blocks);
    /* each block in turn takes the highest free user block, as the console's
     * library gives them. so the file's chain runs down from its first block.
     * link is the word that names the next block: the entry's, then each
     * block's of the FAT */
    link = entry + ENTRY_FIRST;
    block = root(image, ROOT_USER_BLOCKS);
    for (uint32_t i = 0; i < blocks; i++) {
        while (half(fat_at(image, --block)) != FAT_FREE) {
        }
        memcpy(image + block * BLOCK, from + i * BLOCK, BLOCK);
        set_half(link, (uint16_t)block);
        link = fat_at(image, block);
    }
    set_half(link, FAT_END);
    return BUD_ERR_OK;
}

/* write name's game, blocks long, from from into image. a card holds one
 * game, in its blocks from the first up in order. the game's entry gives its
 * header's offset as 1, as the console's library writes it. it gives
 * BUD_ERR_OK, or the error that refuses the game with image as it was. the
 * errors come in the library's order: no room, a file of that name, a game on
 * the card, then a first block or an entry that isn't free */
static int32_t put_game(uint8_t *image, const char *name, const uint8_t *from,
                        uint32_t blocks)
{
    uint8_t *entry;
    uint8_t *link;

    if (blocks > game_room(image)) {
        return BUD_ERR_DISK_FULL;
    }
    if (entry_named(image, name)) {
        return BUD_ERR_FILE_EXIST;
    }
    if (game_of(image)) {
        return BUD_ERR_EXECFILE_EXIST;
    }
    if (half(fat_at(image, 0)) != FAT_FREE ||
        !(entry = new_entry(image, name))) {
        return BUD_ERR_CANNOT_CREATE;
    }
    entry[0] = FILE_GAME;
    set_half(entry + ENTRY_BLOCKS, (uint16_t)blocks);
    set_half(entry + ENTRY_HEADER, 1);
    link = entry + ENTRY_FIRST;
    for (uint32_t block = 0; block < blocks; block++) {
        memcpy(image + block * BLOCK, from + block * BLOCK, BLOCK);
        set_half(link, (uint16_t)block);
        link = fat_at(image, block);
    }
    set_half(link, FAT_END);
    return BUD_ERR_OK;
}

/* write blocks of from over those of name's game in image, from the game's
 * block first on. the write follows the game's chain. the console's library
 * writes the card's blocks of those numbers, which are the blocks of a game
 * it saved. it gives BUD_ERR_OK, or the library's error with image as it was:
 * for no file of that name, a file that is no game, and blocks past the
 * game's end */
static int32_t rewrite(uint8_t *image, const char *name, const uint8_t *from,
                       uint32_t first, uint32_t blocks)
{
    uint8_t *entry = entry_named(image, name);
    uint32_t held;
    uint32_t block;

    if (!entry) {
        return BUD_ERR_FILE_NOT_FOUND;
    }
    if (entry[0] != FILE_GAME) {
        return BUD_ERR_ACCESS_DENIED;
    }
    held = half(entry + ENTRY_BLOCKS);
    if (first >= held || blocks > held - first) {
        return BUD_ERR_INVALID_PARAM;
    }
    block = half(entry + ENTRY_FIRST);
    for (uint32_t at = 0; at < first + blocks; at++) {
        if (at >= first) {
            memcpy(image + block * BLOCK, from, BLOCK);
            from += BLOCK;
        }
        block = half(fat_at(image, block));
    }
    return BUD_ERR_OK;
}

/* take name's file off image: its blocks are free, and its entry holds no
 * file. it gives BUD_ERR_OK, or BUD_ERR_FILE_NOT_FOUND with image as it was */
static int32_t drop(uint8_t *image, const char *name)
{
    uint8_t *entry = entry_named(image, name);

    if (!entry) {
        return BUD_ERR_FILE_NOT_FOUND;
    }
    release(image, entry);
    memset(entry, 0, ENTRY);
    return BUD_ERR_OK;
}

/* a copy of the card for a call to change */
static uint8_t *stage(void)
{
    memcpy(staged, card, sizeof card);
    return staged;
}

/* end a call's change to staged, which gave result. staged is stored where
 * that is BUD_ERR_OK, and then takes the card's place. it gives result, or
 * BUD_ERR_WRITE_ERROR where store can't keep staged. either error leaves the
 * card as it was */
static int32_t commit(int32_t result)
{
    if (result == BUD_ERR_OK && !store(staged)) {
        result = BUD_ERR_WRITE_ERROR;
    }
    if (result == BUD_ERR_OK) {
        memcpy(card, staged, sizeof card);
    }
    return result;
}

int native_card_keep(const uint8_t *image)
{
    memcpy(stage(), image, sizeof staged);
    return commit(BUD_ERR_OK) == BUD_ERR_OK;
}

/* each of the four calls below changes a copy of the card, which takes the
 * card's place once it is stored. a change the card refuses, or one store
 * can't keep, leaves the card as it was. on a mounted card the result goes to
 * the game's callback too, where the console's library sends it */
int32_t buSaveFile(int32_t drive, const char *name, const void *buffer,
                   uint32_t blocks, const void *time, uint32_t flag)
{
    (void)time, (void)flag;
    if (drive != 0 || !mounted) {
        return BUD_ERR_NO_DISK;
    }
    return done(drive, BUD_OP_SAVEFILE,
                commit(put(stage(), name, buffer, blocks)));
}

int32_t buSaveExecFile(int32_t drive, const char *name, const void *buffer,
                       uint32_t blocks, const void *time, uint32_t flag)
{
    (void)time, (void)flag;
    if (drive != 0 || !mounted) {
        return BUD_ERR_NO_DISK;
    }
    return done(drive, BUD_OP_SAVEEXECFILE,
                commit(put_game(stage(), name, buffer, blocks)));
}

int32_t buRewriteExecFile(int32_t drive, const char *name, const void *buffer,
                          uint32_t first, uint32_t blocks)
{
    if (drive != 0 || !mounted) {
        return BUD_ERR_NO_DISK;
    }
    return done(drive, BUD_OP_REWRITEEXECFILE,
                commit(rewrite(stage(), name, buffer, first, blocks)));
}

int32_t buDeleteFile(int32_t drive, const char *name)
{
    if (drive != 0 || !mounted) {
        return BUD_ERR_NO_DISK;
    }
    return done(drive, BUD_OP_DELETEFILE, commit(drop(stage(), name)));
}
