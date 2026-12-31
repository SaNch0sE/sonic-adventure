/* an event file: see download_file.h. a file comes from anywhere, and the game believes all that it says. so each place it
 * names has to lie in the file, and each number has to be one the game has room for */
#include "download_file.h"

#include <stdlib.h>
#include <string.h>

#include "words.h"

/* the header's words, from HEAD on, and the sum over what follows them (src/object/download.c) */
#define HEAD 640U
#define BODY (HEAD + 64)
enum { ITEMS, ITEM_COUNT, TEXTS, TEXT_COUNT, TEXTURES, BANK, TEXTURE_COUNT, SOUND, SOUND_KIND, MODEL, MODEL_KIND, SUM, WORDS };
#define KEY 0x5a455441U
#define KEY_STEP 0x4e414e41U

#define ITEM 30U
enum { ITEM_STAGE, ITEM_ACT, ITEM_MODEL = 8, ITEM_TEXTURE, ITEM_KIND = 11, ITEM_TEXT = 14, ITEM_TO_STAGE = 16, ITEM_TO_ACT };
#define KIND_DOOR 0x10
#define ITEMS_MOST 512U
#define ACT_ITEMS_MOST 64 /* each is a task, and the most a real file has is 52 */
#define STAGES 43
#define ACTS 8
#define TEXT 64U
#define TEXTS_MOST 80U
#define TEXTURES_MOST 16U
#define SIDE_MOST 256U

/* a model is unpacked to one of these two, of 8 KB */
#define MODEL_AT 0x0cca4000U
#define MODEL_ROOM 0x2000U
#define MIRRORS 0x1fffffffU

/* the game adds up the file's bytes as chars, which its compiler takes as signed: so must this machine's */
_Static_assert((char)-1 < 0, "build with -fsigned-char");

static const char damaged[] = TR("This file is damaged.");
static const char strange[] = TR("This is no event the game can read.");

static uint32_t word(const uint8_t *at)
{
    uint32_t value;

    memcpy(&value, at, sizeof value);
    return value;
}

static uint32_t half(const uint8_t *at)
{
    return (uint32_t)at[0] | (uint32_t)at[1] << 8;
}

/* it goes both ways */
static void crypt(uint8_t *file, uint32_t length)
{
    uint32_t key = 0;

    for (uint32_t at = HEAD; at < length; at += 4, key += KEY_STEP) {
        const uint32_t value = word(file + at) ^ key ^ KEY;

        memcpy(file + at, &value, sizeof value);
    }
}

static uint32_t sum_of(const uint8_t *file, uint32_t length)
{
    uint32_t sum = 0;

    for (uint32_t at = BODY; at < length; at++) {
        sum += (uint32_t)(int32_t)(int8_t)file[at];
    }
    return ~sum;
}

/* count things of size bytes from at on lie in the file's body */
static int lies(uint32_t length, uint32_t at, uint32_t count, uint32_t size)
{
    return at >= BODY && at <= length && !(at & 3) && count <= (length - at) / size;
}

static int items_fine(const uint8_t *file, uint32_t length, const uint32_t *head)
{
    static uint8_t in_act[256][ACTS];
    const uint8_t *item = file + head[ITEMS] + 12;

    if (!lies(length, head[ITEMS], 3, 4) || head[ITEM_COUNT] > ITEMS_MOST ||
        !lies(length, head[ITEMS] + 12, head[ITEM_COUNT], ITEM)) {
        return 0;
    }
    memset(in_act, 0, sizeof in_act);
    for (uint32_t i = 0; i < head[ITEM_COUNT]; i++, item += ITEM) {
        if (item[ITEM_ACT] >= ACTS || ++in_act[item[ITEM_STAGE]][item[ITEM_ACT]] > ACT_ITEMS_MOST ||
            item[ITEM_TEXTURE] >= TEXTURES_MOST || item[ITEM_TEXT] >= 16 ||
            (item[ITEM_KIND] & KIND_DOOR && (item[ITEM_TO_STAGE] >= STAGES || item[ITEM_TO_ACT] >= ACTS))) {
            return 0;
        }
    }
    return 1;
}

/* a text ends in its 64 bytes, as the game goes on to the next 0 */
static int texts_fine(uint8_t *file, uint32_t length, const uint32_t *head)
{
    if (head[TEXT_COUNT] > TEXTS_MOST || (head[TEXT_COUNT] && !lies(length, head[TEXTS], head[TEXT_COUNT], TEXT))) {
        return 0;
    }
    for (uint32_t i = 0; i < head[TEXT_COUNT]; i++) {
        file[head[TEXTS] + i * TEXT + TEXT - 1] = 0;
    }
    return 1;
}

/* the archive's list of names, and as many textures behind it. AT&T's third event counts one fewer than its archive has
 * and uses that one too: Ninja loads as many as the archive says, so that is the count */
static int textures_fine(const uint8_t *file, uint32_t length, uint32_t *head)
{
    const uint32_t at = head[TEXTURES];
    uint32_t next, flags, entry;

    if (head[BANK] != 1 || !head[TEXTURE_COUNT] || head[TEXTURE_COUNT] > TEXTURES_MOST || !lies(length, at, 12, 1) ||
        memcmp(file + at, "PVMH", 4) || word(file + at + 4) > length - at - 8) {
        return 0;
    }
    flags = half(file + at + 8);
    entry = 2 + (flags & 1 ? 28 : 0) + (flags & 2 ? 2 : 0) + (flags & 4 ? 2 : 0) + (flags & 8 ? 4 : 0);
    next = at + 8 + word(file + at + 4);
    if (half(file + at + 10) < head[TEXTURE_COUNT] || (head[TEXTURE_COUNT] = half(file + at + 10)) > TEXTURES_MOST || 12 + head[TEXTURE_COUNT] * entry > next - at) {
        return 0;
    }
    for (uint32_t left = head[TEXTURE_COUNT]; left;) {
        uint32_t size;

        if (next > length || length - next < 16 || (size = word(file + next + 4)) > length - next - 8) {
            return 0;
        }
        if (!memcmp(file + next, "PVRT", 4)) {
            const uint32_t wide = half(file + next + 12), high = half(file + next + 14);

            if (size < 8 || wide < 8 || high < 8 || wide > SIDE_MOST || high > SIDE_MOST || wide & (wide - 1) || high & (high - 1)) {
                return 0;
            }
            left--;
        }
        next += 8 + size;
    }
    return 1;
}

/* a file of banks: a header, a record of 32 bytes for each, and their bytes (sound.c's sdMultiUnitDownload) */
static int sound_fine(const uint8_t *file, uint32_t length, const uint32_t *head)
{
    const uint32_t at = head[SOUND];
    uint32_t banks;

    if (!head[SOUND_KIND]) {
        return 1;
    }
    if (head[SOUND_KIND] != 1 || !lies(length, at, 32, 1) || memcmp(file + at, "SMLT", 4) ||
        (banks = word(file + at + 8)) > 64 || !lies(length, at + 32, banks, 32)) {
        return 0;
    }
    for (uint32_t i = 0; i < banks; i++) {
        const uint8_t *bank = file + at + 32 + i * 32;
        const uint32_t from = word(bank + 16), size = word(bank + 20);

        if ((int32_t)size > 0 && (from > length - at || size > length - at - from)) {
            return 0;
        }
    }
    return 1;
}

/* prs.src's way of packing (shim.c's prs_decode), which here ends where the file or the room does: the bytes, or 0 */
static uint32_t unpack(const uint8_t *from, const uint8_t *end, uint8_t *to, uint32_t room)
{
    uint32_t made = 0, bits = 0, left = 0;

#define TAKE() (from < end ? *from++ : (failed = 1, 0U))
#define BIT(to) (left ? 0 : (bits = TAKE(), left = 8), (to) = bits & 1, bits >>= 1, left--)
    for (int failed = 0; !failed;) {
        uint32_t bit, count, back;

        BIT(bit);
        if (bit) {
            if (made == room) {
                return 0;
            }
            to[made++] = (uint8_t)TAKE();
            continue;
        }
        BIT(bit);
        if (bit) {
            uint32_t both = TAKE();

            both |= TAKE() << 8;
            if (!both) {
                return failed ? 0 : made;
            }
            back = 0x2000 - (both >> 3);
            count = both & 7 ? (both & 7) + 2 : TAKE() + 1;
        } else {
            BIT(count);
            BIT(bit);
            count = count * 2 + bit + 2;
            back = 0x100 - TAKE();
        }
        if (failed || back > made || count > room - made) {
            return 0;
        }
        for (; count; count--, made++) {
            to[made] = to[made - back];
        }
    }
#undef BIT
#undef TAKE
    return 0;
}

/* the unpacked model: its addresses are the Dreamcast's of its memory without the cache, and the game's memory lies here
 * where the cached ones say */
struct raw {
    uint8_t *at;
    uint32_t size;
    int bad, nodes;
};
#define CACHED 0x80000000U

/* the place of what the word at says: count things of size bytes. the word then has the address the game reads */
static uint8_t *part(struct raw *r, uint8_t *said, uint32_t count, uint32_t size)
{
    const uint32_t address = word(said), at = (address & MIRRORS) - MODEL_AT, here = (address & MIRRORS) | CACHED;

    if (at > r->size || at & (size % 4 ? 1 : 3) || count > (r->size - at) / size) {
        r->bad = 1;
        return NULL;
    }
    memcpy(said, &here, sizeof here);
    return r->at + at;
}

enum { TRIANGLES, QUADS, POLYGONS, STRIPS };
static void meshset(struct raw *r, uint8_t *set, uint32_t points, uint32_t materials)
{
    const uint32_t type = half(set) >> 14, count = half(set + 2);
    const uint8_t *const from = part(r, set + 4, 1, 2);
    uint32_t left = from ? (uint32_t)(r->at + r->size - from) / 2 : 0, corners = 0;

    /* none of the real ones has attributes, or a normal for each polygon */
    if (!from || (half(set) & 0x3fff) >= materials || !count || word(set + 8) || word(set + 12)) {
        r->bad = 1;
        return;
    }
    for (uint32_t i = 0, at = 0; i < count; i++) {
        uint32_t n = type == TRIANGLES ? 3 : type == QUADS ? 4 : 0;

        if (!n && left) {
            n = half(from + at++ * 2) & 0x7fff;
            left--;
        }
        if (n < 3 || n > left) {
            r->bad = 1;
            return;
        }
        for (uint32_t end = at + n; at < end; at++) {
            r->bad |= half(from + at * 2) >= points;
        }
        left -= n;
        corners += n;
    }
    for (int i = 16; i <= 20; i += 4) { /* a color and a place on the texture for each corner */
        if (word(set + i)) {
            part(r, set + i, corners, 4);
        }
    }
}

static void model(struct raw *r, uint8_t *at)
{
    const uint32_t points = word(at + 8), count = half(at + 20), materials = half(at + 22);
    uint8_t *sets;

    if (!points || points > 1024 || !count || count > 64 || !materials || materials > 64) {
        r->bad = 1;
        return;
    }
    part(r, at, points, 12);
    part(r, at + 4, points, 12);
    part(r, at + 16, materials, 20);
    sets = part(r, at + 12, count, 24);
    for (uint32_t i = 0; sets && !r->bad && i < count; i++) {
        meshset(r, sets + i * 24, points, materials);
    }
}

static void object(struct raw *r, uint8_t *said)
{
    uint8_t *const at = ++r->nodes > 32 ? NULL : part(r, said, 1, 52);

    r->bad |= !at;
    for (int i = 0; !r->bad && i < 3; i++) {
        static const int place[] = {4, 44, 48}; /* its model, child and sibling */

        if (word(at + place[i])) {
            if (i) {
                object(r, at + place[i]);
            } else {
                uint8_t *const its = part(r, at + place[i], 1, 40);

                if (its) {
                    model(r, its);
                }
            }
        }
    }
}

/* the game takes the model of the first node, so there is one */
static uint32_t model_ready(const uint8_t *file, uint32_t length, const uint32_t *head, uint8_t room[MODEL_ROOM])
{
    struct raw r = {.at = room};
    uint8_t *root;

    if (head[MODEL_KIND] != 1 || !lies(length, head[MODEL], 4, 1) ||
        (r.size = unpack(file + head[MODEL], file + length, room, MODEL_ROOM)) < 4) {
        return 0;
    }
    object(&r, room);
    root = r.bad ? NULL : part(&r, room, 1, 52);
    return root && word(root + 4) ? r.size : 0;
}

/* bytes as prs.src unpacks them: each as it is, under a set bit, and then the end's clear and set one and its two zeros */
static uint32_t packed(const uint8_t *from, uint32_t size, uint8_t *to)
{
    uint32_t made = 0, flags = 0;

    for (uint32_t i = 0; i <= size; i++) {
        if (i % 8 == 0) {
            flags = made++;
            to[flags] = 0;
        }
        to[flags] |= (uint8_t)((i < size ? 1U : 2U) << i % 8);
        if (i < size) {
            to[made++] = from[i];
        } else if (i % 8 == 7) {
            to[made++] = 1; /* the set one is the next flags' first */
        }
    }
    to[made] = to[made + 1] = 0;
    return made + 2;
}
/* the most that a model and its end take */
#define PACKED_MOST (MODEL_ROOM + MODEL_ROOM / 8 + 8)

const char *download_make(const uint8_t *given, uint32_t length, struct download_about *about, uint8_t **ready, uint32_t *ready_length)
{
    static uint8_t room[MODEL_ROOM];
    uint32_t head[WORDS], players, size;
    const char *wrong = NULL;
    uint8_t *file;

    *ready = NULL;
    memset(about, 0, sizeof *about);
    if (length % DOWNLOAD_BLOCK || length < 3 * DOWNLOAD_BLOCK || length > DOWNLOAD_MOST) {
        return damaged;
    }
    if (half(given + 0x40) != 1 || half(given + 0x44)) {
        return strange; /* the game goes by one icon and no picture ahead of the header */
    }
    if (!(file = calloc(1, length + PACKED_MOST + DOWNLOAD_BLOCK))) {
        return damaged;
    }
    memcpy(file, given, length);
    memcpy(about->title, file + 16, 32);
    crypt(file, length);
    memcpy(head, file + HEAD, sizeof head);
    if (head[SUM] != sum_of(file, length)) {
        wrong = damaged;
    } else if (!items_fine(file, length, head) || !texts_fine(file, length, head) || !textures_fine(file, length, head) ||
               !sound_fine(file, length, head) || !(size = model_ready(file, length, head, room))) {
        wrong = strange;
    }
    if (wrong) {
        free(file);
        return wrong;
    }
    players = word(file + head[ITEMS] + 4);
    for (int i = 0; i < DOWNLOAD_PLAYERS; i++) {
        about->players |= (uint8_t)((players >> 4 * i & 1) << i);
    }
    /* the model goes behind all that was there */
    head[MODEL] = length;
    length += (packed(room, size, file + length) + DOWNLOAD_BLOCK - 1) / DOWNLOAD_BLOCK * DOWNLOAD_BLOCK;
    head[SUM] = sum_of(file, length);
    memcpy(file + HEAD, head, sizeof head);
    crypt(file, length);
    *ready = file;
    *ready_length = length;
    return NULL;
}
