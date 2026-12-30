/* Chao Adventure from the memory card. the gardens' machine writes the
 * minigame onto the card with the Chao in it, and the emulator runs it there.
 * it is Sega's own program from the player's own card: none of it is here */
#include "session.h"

#include <string.h>

#include "vmu_core.h"

#define BLOCK 512U
#define ROOT 255U
#define ENTRY 32U
#define GAME 0xcc /* a directory entry's type */
#define GAME_BLOCKS 128U
/* the machine's mark in the game's first block, and after it where the Chao's block starts. the egg's is the next */
#define MARK_AT 0x1e0U
#define MARK "CHAO ACCEPT"
#define CHAO_EGG 7 /* a record's first byte: each kind of Chao is below it */
/* a save is several writes, so the card is kept once none has come for this long */
#define QUIET 500000U
#define STEP 10000U
#define LONGEST 250000U /* after a stall the VMU goes on from where it was */
#define ROUTINE 30000000U /* between two saves of a minigame that goes on */
#define PRESS 200000U
#define LEAVING 3000000U /* the longest it takes to end itself */
#define WAVE 183U /* the buzzer's count, in microseconds */

static VmuCore *core, *leaver;
static session_store *keep;
static uint32_t quiet, since;
static uint8_t kept[SESSION_CARD]; /* the card as it was last kept */
static unsigned held;
static int waking, unkept;

static unsigned half(const uint8_t *at)
{
    return at[0] | (unsigned)at[1] << 8;
}

/* the blocks of the card's game, or 0. a game lies in one run from the first block */
static unsigned game_blocks(const uint8_t *card)
{
    const uint8_t *root = card + ROOT * BLOCK;
    const unsigned last = half(root + 0x4a), count = half(root + 0x4c);

    if (last >= ROOT || !count || count > last + 1) {
        return 0;
    }
    for (unsigned i = 0; i < count * (BLOCK / ENTRY); i++) {
        const uint8_t *entry = card + (last - count + 1) * BLOCK + i * ENTRY;

        if (entry[0] == GAME) {
            const unsigned blocks = half(entry + 24);

            return half(entry + 2) == 0 && blocks <= GAME_BLOCKS ? blocks : 0;
        }
    }
    return 0;
}

enum session_found session_look(const uint8_t *card)
{
    const unsigned size = game_blocks(card) * BLOCK;
    unsigned chao;

    if (!size || memcmp(card + MARK_AT, MARK, sizeof MARK) != 0) {
        return SESSION_NO_GAME;
    }
    chao = half(card + MARK_AT + sizeof MARK) & ~(BLOCK - 1);
    if (!chao || chao + 2 * BLOCK > size) {
        return SESSION_NO_GAME;
    }
    /* beside an egg alone the minigame only says that there are no Chao */
    return (card[chao] & 0x7f) < CHAO_EGG ? SESSION_READY : SESSION_NO_CHAO;
}

enum session_found session_open(const uint8_t *card, session_store *store)
{
    const enum session_found found = session_look(card);

    if (found != SESSION_READY) {
        return found;
    }
    core = vmu_core_create_sized(SESSION_CARD);
    leaver = vmu_core_create_sized(SESSION_CARD);
    if (!core || !leaver) {
        vmu_core_destroy(core);
        vmu_core_destroy(leaver);
        core = leaver = NULL;
        return SESSION_NO_MEMORY;
    }
    memcpy(kept, card, sizeof kept);
    vmu_core_load_flash(core, card, SESSION_CARD);
    vmu_core_reset(core);
    keep = store;
    quiet = since = 0;
    held = 0;
    waking = unkept = 0;
    return found;
}

void session_clock(int year, int month, int day, int hour, int minute, int second)
{
    vmu_core_set_datetime(core, year, month, day, hour, minute, second);
}

int session_run(unsigned buttons, uint32_t microseconds)
{
    uint32_t left = microseconds < LONGEST ? microseconds : LONGEST;

    /* asleep it can't be asked for its progress, so that is kept before */
    if (buttons & ~held & VMU_BTN_SLEEP && vmu_core_screen_on(core)) {
        session_save();
    }
    /* a VMU asleep takes only its sleep button. here any press is it, until it is let go */
    if (buttons & ~held && !vmu_core_screen_on(core)) {
        waking = 1;
    }
    held = buttons;
    waking = waking && buttons;
    vmu_core_set_buttons(core, waking ? VMU_BTN_SLEEP : buttons);
    while (left && vmu_core_bios_exit(core) < 0) {
        const uint32_t step = left < STEP ? left : STEP;

        vmu_core_run(core, step);
        left -= step;
        quiet += step;
        since += step;
        if (vmu_core_flash_dirty(core) >= 0) {
            vmu_core_flash_clean(core);
            unkept = 1;
            quiet = 0;
        }
    }
    if ((unkept && quiet >= QUIET) || since >= ROUTINE) {
        session_save();
    }
    return vmu_core_bios_exit(core) < 0;
}

void session_picture(uint8_t out[192])
{
    memset(out, 0, 192);
    if (!vmu_core_screen_on(core)) {
        return; /* asleep: its memory still has the last picture */
    }
    for (int i = 0; i < 48 * 32; i++) {
        out[i / 8] |= (uint8_t)(vmu_core_pixel(core, i % 48, i / 48) << (7 - i % 8));
    }
}

unsigned session_tone(void)
{
    unsigned period = 0, low = 0;

    return vmu_core_tone(core, &period, &low) ? period * WAVE : 0;
}

/* the card as it would be if the player left now, or NULL. the minigame writes how far the Chao has come only as it ends
 * itself, since a VMU's battery keeps its memory. here that memory goes with the app. so a copy of the VMU is told to
 * leave, and the player's own goes on */
static const uint8_t *as_left(void)
{
    if (vmu_core_bios_exit(core) >= 0) {
        return vmu_core_flash(core);
    }
    if (!vmu_core_screen_on(core)) {
        return NULL;
    }
    vmu_core_copy(leaver, core);
    vmu_core_set_buttons(leaver, 0);
    vmu_core_run(leaver, STEP);
    vmu_core_set_buttons(leaver, VMU_BTN_MODE);
    for (uint32_t t = 0; t < LEAVING && vmu_core_bios_exit(leaver) < 0; t += STEP) {
        if (t == PRESS) {
            vmu_core_set_buttons(leaver, 0);
        }
        vmu_core_run(leaver, STEP);
    }
    return vmu_core_bios_exit(leaver) >= 0 ? vmu_core_flash(leaver) : NULL;
}

int session_save(void)
{
    const uint8_t *card = as_left();

    quiet = since = 0; /* a refused card waits as long again */
    if (!card && unkept) {
        card = vmu_core_flash(core); /* what it wrote by itself, at least */
    }
    if (card && memcmp(card, kept, sizeof kept) != 0) {
        if (!keep(card)) {
            unkept = 1;
            return 0;
        }
        memcpy(kept, card, sizeof kept);
    }
    if (card) {
        unkept = 0;
    }
    return !unkept;
}

void session_close(void)
{
    vmu_core_destroy(core);
    vmu_core_destroy(leaver);
    core = leaver = NULL;
}
