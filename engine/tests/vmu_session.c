/* engine/vmu/session.c: what a card holds, and a small program on it, which is
 * this test's own */
#include <stdio.h>
#include <string.h>

#include "session.h"
#include "vmu_core.h"

static int failed;
#define CHECK(x) ((x) ? (void)0 : (void)(failed = 1, fprintf(stderr, "vmu_session: line %d: %s\n", __LINE__, #x)))

static uint8_t card[SESSION_CARD], kept[SESSION_CARD];
static int stores, refuse;

static int store(const uint8_t *image)
{
    stores++;
    if (!refuse) {
        memcpy(kept, image, sizeof kept);
    }
    return !refuse;
}

static void put(unsigned at, const char *bytes, unsigned count)
{
    memcpy(card + at, bytes, count);
}
#define PUT(at, bytes) put(at, bytes, sizeof bytes - 1)

static void make_card(void)
{
    memset(card, 0, sizeof card);
    PUT(255 * 512 + 0x46, "\xfe\x00\x01\x00\xfd\x00\x0d\x00"); /* the FAT, and 13 blocks of directory to 253 */
    PUT(241 * 512, "\xcc\x00\x00\x00SONICADV__VM");
    PUT(241 * 512 + 24, "\x80\x00\x01\x00"); /* 128 blocks, the header in the second */
    PUT(0x1e0, "CHAO ACCEPT\0\x00\x30");
    card[0x3000] = 0;
    card[0x3200] = 8;
    PUT(0, "\x21\x04\x00"); /* jump to 0x400 */
    for (int at = 3; at < 0x50; at += 8) {
        card[at] = 0xb0; /* each interrupt returns */
    }
    PUT(0x100, "\xb8\x0d\x21\x01\x00\xa0"); /* the BIOS's write, and back */
    PUT(0x1f0, "\xb8\x0d\x21\x01\xf0"); /* the BIOS's end */
    /* A writes a 2 over the Chao's first byte, B ends it, and MODE writes how far it came, 0x77 at 0x4000, and ends it */
    PUT(0x400, "\x9c\x4c\x08\x9e\x4c\x16\x9d\x4c\x22\x01\xf5"
               "\x22\x7d\x00\x22\x7e\x30\x22\x7f\x00\x22\x80\x02\x20\x01\x00\x01\xe4"
               "\x22\x7d\x00\x22\x7e\x40\x22\x7f\x00\x22\x80\x77\x20\x01\x00"
               "\x21\x01\xf0");
}

int main(void)
{
    uint8_t picture[192];

    make_card();
    CHECK(session_look(card) == SESSION_READY);
    card[0x3000] = 8;
    CHECK(session_look(card) == SESSION_NO_CHAO);
    card[0x3200] = 7; /* an egg alone */
    CHECK(session_look(card) == SESSION_NO_CHAO);
    card[0x3000] = 0;
    card[0x1e0] = 'X'; /* another game's */
    CHECK(session_look(card) == SESSION_NO_GAME);
    memset(card, 0xff, sizeof card);
    CHECK(session_look(card) == SESSION_NO_GAME);
    memset(card, 0, sizeof card);
    CHECK(session_open(card, store) == SESSION_NO_GAME);

    /* nothing is kept while nothing changes */
    make_card();
    CHECK(session_open(card, store) == SESSION_READY);
    session_clock(2026, 12, 30, 16, 0, 0);
    for (int i = 0; i < 120; i++) {
        CHECK(session_run(0, 16667));
    }
    CHECK(stores == 0 && session_tone() == 0);
    session_picture(picture);
    CHECK(picture[0] == 0);
    /* a change is kept half a second later, with how far it came, as if the player had left. the game goes on */
    CHECK(session_run(VMU_BTN_A, 16667));
    CHECK(session_run(0, 16667) && stores == 0);
    for (int i = 0; i < 60; i++) {
        CHECK(session_run(0, 16667));
    }
    CHECK(stores == 1 && kept[0x3000] == 2 && kept[0x4000] == 0x77);
    kept[0x3000] = card[0x3000];
    kept[0x4000] = 0;
    CHECK(!memcmp(kept, card, sizeof card)); /* and nothing else on it */
    CHECK(!session_run(VMU_BTN_B, 100000));
    session_close();

    /* a player who changes nothing and never leaves: how far it came is kept within half a minute, and only once while
     * it stays the same */
    CHECK(session_open(card, store) == SESSION_READY);
    stores = 0;
    for (int i = 0; i < 70 * 60; i++) {
        CHECK(session_run(0, 16667));
        CHECK(i > 60 * 29 || stores == 0);
    }
    CHECK(stores == 1 && kept[0x4000] == 0x77 && kept[0x3000] == 0);
    session_close();

    /* leaving writes, and is kept by a save asked for. a refused one is offered again */
    CHECK(session_open(card, store) == SESSION_READY);
    stores = 0;
    CHECK(!session_run(VMU_BTN_MODE, 100000));
    refuse = 1;
    CHECK(!session_save() && !session_save() && stores == 2);
    refuse = 0;
    kept[0x4000] = 0;
    CHECK(session_save() && stores == 3 && kept[0x4000] == 0x77);
    CHECK(session_save() && stores == 3);
    session_close();
    puts(failed ? "vmu_session: failed" : "vmu_session: ok");
    return failed;
}
