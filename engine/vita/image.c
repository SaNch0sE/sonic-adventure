/* see image.h. a raw sector is 12 bytes of sync, 4 of header, then its 2048 of data. the volume's directories stay in
 * memory from their first read, and a file is a stream over the track */
#define _GNU_SOURCE
#include "image.h"

#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#ifdef __vita__
#include <psp2/kernel/threadmgr.h>
#else
#include <pthread.h>
#include <unistd.h>
#endif

#define RAW 2352
#define HEAD 16
#define DATA 2048
/* the raw sectors one read of the track takes */
#define STEP 64
#define FOLDERS 16
/* a failed read's tries on the track opened again, and the waits, of WAIT microseconds, for a card that isn't back */
#define TRIES 3
#define WAITS 20
#define WAIT 100000

struct record {
    uint32_t sector, size;
    int folder;
    char name[64];
};
struct image_folder {
    uint32_t sector;
    int count;
    struct record *records;
};
struct open_folder {
    struct image_folder *folder;
    int next;
    struct image_entry entry;
};
struct stream {
    uint32_t sector, size, at;
};

static FILE *track;
static char track_path[600]; /* disc.c's length */
static unsigned track_first;
static struct image_folder folders[FOLDERS];
static struct record root;
unsigned long long (*image_clock)(void);
unsigned long long image_spent;
/* the reads of the track and the bytes they took, counted from the start */
unsigned long image_reads, image_bytes;

/* the track's place and raw[] serve one read at a time: a movie's pictures and its sound are read on two threads.
 * files are opened on one thread, as the folders' records load on their first read */
#ifdef __vita__
static SceKernelLwMutexWork lock;
#define LOCK() sceKernelLockLwMutex(&lock, 1, NULL)
#define UNLOCK() sceKernelUnlockLwMutex(&lock, 1)
#define SLEEP(us) sceKernelDelayThread(us)
#else
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
#define LOCK() pthread_mutex_lock(&lock)
#define UNLOCK() pthread_mutex_unlock(&lock)
#define SLEEP(us) usleep(us)
#endif

/* open the track. unbuffered, as take_locked reads into raw[] */
static int track_open(void)
{
    if ((track = fopen(track_path, "rb"))) {
        setvbuf(track, NULL, _IONBF, 0);
    }
    return track != NULL;
}

/* count raw sectors from the track's sector at on. the Vita's sleep ends the handles an app holds, and each read
 * after it fails, so a failed read opens the track again. the card itself may come back a moment after the app */
static int read_raw(uint32_t at, void *raw, uint32_t count)
{
    for (int tries = 0, waits = 0;;) {
        if (track && !fseek(track, (long)(at * (long long)RAW), SEEK_SET) && fread(raw, RAW, count, track) == count) {
            if (tries) {
                fprintf(stderr, "disc: read again after %d tries and %d waits\n", tries, waits);
            }
            return 1;
        }
        if (tries++ == TRIES) {
            return 0;
        }
        if (track) {
            fclose(track);
        }
        while (!track_open()) {
            if (waits++ == WAITS) {
                return 0;
            }
            SLEEP(WAIT);
        }
    }
}

/* size bytes of the disc's data from byte from of sector on, 1 where all came */
static int take_locked(uint32_t sector, uint32_t from, void *to, uint32_t size)
{
    static uint8_t raw[STEP * RAW];
    unsigned long long began = image_clock ? image_clock() : 0;
    char *out = to;

    sector += from / DATA;
    from %= DATA;
    while (size) {
        uint32_t count = (from + size + DATA - 1) / DATA;

        if (count > STEP) {
            count = STEP;
        }
        if (sector < track_first || !read_raw(sector - track_first, raw, count)) {
            return 0;
        }
        image_reads++;
        image_bytes += count * RAW;
        for (uint32_t i = 0; i < count; i++) {
            uint32_t part = DATA - from < size ? DATA - from : size;

            memcpy(out, raw + i * RAW + HEAD + from, part);
            out += part;
            size -= part;
            from = 0;
        }
        sector += count;
    }
    if (image_clock) {
        image_spent += image_clock() - began;
    }
    return 1;
}

static int take(uint32_t sector, uint32_t from, void *to, uint32_t size)
{
    int took;

    LOCK();
    took = take_locked(sector, from, to, size);
    UNLOCK();
    return took;
}

static uint32_t word(const uint8_t *at)
{
    return at[0] | at[1] << 8 | at[2] << 16 | (uint32_t)at[3] << 24;
}

static struct record record_of(const uint8_t *at)
{
    struct record r = {.sector = word(at + 2), .size = word(at + 10), .folder = at[25] & 2};
    size_t length = at[32] < sizeof r.name ? at[32] : sizeof r.name - 1;

    memcpy(r.name, at + 33, length);
    r.name[length] = 0;
    r.name[strcspn(r.name, ";")] = 0;
    length = strlen(r.name);
    if (length && r.name[length - 1] == '.') {
        r.name[length - 1] = 0;
    }
    return r;
}

int image_open(const char *path, unsigned first)
{
    uint8_t volume[DATA];

    if (strlen(path) >= sizeof track_path) {
        return 0;
    }
    strcpy(track_path, path);
    if (!track_open()) {
        return 0;
    }
#ifdef __vita__
    if (sceKernelCreateLwMutex(&lock, "image", 0, 0, NULL) < 0) {
        return 0;
    }
#endif
    track_first = first;
    if (!take(first + 16, 0, volume, sizeof volume) || memcmp(volume + 1, "CD001", 5) != 0) {
        return 0;
    }
    root = record_of(volume + 156);
    return 1;
}

static struct image_folder *folder_at(const struct record *where)
{
    struct image_folder *folder = NULL;
    uint8_t *bytes;

    for (int i = 0; i < FOLDERS && !folder; i++) {
        if (folders[i].records && folders[i].sector == where->sector) {
            return &folders[i];
        }
        folder = folders[i].records ? NULL : &folders[i];
    }
    if (!folder || !(bytes = malloc(where->size)) || !take(where->sector, 0, bytes, where->size)) {
        return NULL;
    }
    folder->sector = where->sector;
    folder->records = malloc((where->size / 34 + 1) * sizeof *folder->records);
    folder->count = 0;
    for (uint32_t at = 0; folder->records && at < where->size;) {
        if (!bytes[at]) { /* a record lies in one sector */
            at = (at / DATA + 1) * DATA;
            continue;
        }
        if (bytes[at + 32] != 1 || bytes[at + 33] > 1) { /* not the folder itself or the one above */
            folder->records[folder->count++] = record_of(bytes + at);
        }
        at += bytes[at];
    }
    free(bytes);
    folder->records = folder->records ? realloc(folder->records, (folder->count + 1) * sizeof *folder->records) : NULL;
    return folder->records ? folder : NULL;
}

/* path's record, or null */
static const struct record *find(const char *path)
{
    const struct record *at = &root;

    while (*(path += strspn(path, "/"))) {
        size_t length = strcspn(path, "/");
        struct image_folder *folder = at->folder ? folder_at(at) : NULL;

        at = NULL;
        for (int i = 0; folder && i < folder->count; i++) {
            if (strlen(folder->records[i].name) == length && !strncasecmp(folder->records[i].name, path, length)) {
                at = &folder->records[i];
                break;
            }
        }
        if (!at) {
            return NULL;
        }
        path += length;
    }
    return at;
}

#ifdef __vita__
typedef int amount;
typedef _fpos_t place;
#else
typedef ssize_t amount;
typedef off64_t place;
#endif

static amount stream_read(void *cookie, char *to, size_t size)
{
    struct stream *s = cookie;

    if (s->at >= s->size) {
        return 0;
    }
    if (size > s->size - s->at) {
        size = s->size - s->at;
    }
    if (!take(s->sector, s->at, to, (uint32_t)size)) {
        return -1;
    }
    s->at += (uint32_t)size;
    return (amount)size;
}

static long long moved(struct stream *s, long long by, int whence)
{
    long long to = by + (whence == SEEK_CUR ? (long long)s->at : whence == SEEK_END ? (long long)s->size : 0);

    if (to < 0 || to > s->size) {
        return -1;
    }
    s->at = (uint32_t)to;
    return to;
}

static int stream_close(void *cookie)
{
    free(cookie);
    return 0;
}

#ifdef __vita__
static int stream_read_vita(void *cookie, char *to, int size)
{
    return stream_read(cookie, to, (size_t)size);
}

static place stream_seek(void *cookie, place by, int whence)
{
    return (place)moved(cookie, by, whence);
}
#else
static int stream_seek(void *cookie, place *by, int whence)
{
    long long to = moved(cookie, *by, whence);

    *by = to;
    return to < 0 ? -1 : 0;
}
#endif

FILE *image_fopen(const char *path, const char *mode)
{
    const struct record *record = find(path);
    struct stream *s;
    FILE *file;

    (void)mode;
    if (!record || record->folder || !(s = malloc(sizeof *s))) {
        return NULL;
    }
    *s = (struct stream){record->sector, record->size, 0};
#ifdef __vita__
    file = funopen(s, stream_read_vita, NULL, stream_seek, stream_close);
#else
    file = fopencookie(s, "rb", (cookie_io_functions_t){stream_read, NULL, stream_seek, stream_close});
#endif
    /* the C library refills a buffered stream a buffer at a time, so a
     * buffer of a sector made each read of the game's a read of the card
     * for a sector. a buffer of STEP sectors takes STEP at a read */
    if (file) {
        setvbuf(file, NULL, _IOFBF, STEP * DATA);
    } else {
        free(s);
    }
    return file;
}

struct image_folder *image_opendir(const char *path)
{
    const struct record *record = find(path);
    struct open_folder *open;

    if (!record || !record->folder || !(open = calloc(1, sizeof *open))) {
        return NULL;
    }
    if (!(open->folder = folder_at(record))) {
        free(open);
        return NULL;
    }
    return (struct image_folder *)open;
}

struct image_entry *image_readdir(struct image_folder *folder)
{
    struct open_folder *open = (struct open_folder *)folder;

    if (open->next >= open->folder->count) {
        return NULL;
    }
    memcpy(open->entry.d_name, open->folder->records[open->next++].name, sizeof open->entry.d_name);
    return &open->entry;
}

int image_closedir(struct image_folder *folder)
{
    free(folder);
    return 0;
}
