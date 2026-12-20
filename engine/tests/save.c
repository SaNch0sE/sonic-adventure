/* the game's saves, src/save/save.c, and the toggles' chord,
 * src/system/port.c, on a host with a game of the test's own. a save keeps
 * 16:9 and 60 fps as they stood when it was stored or reset. its load gives
 * each toggle that state, but for a toggle the player has set since boot.
 * the chord sets the toggles on the Dreamcast alone: engine-test builds this
 * once as the Vita and PC build port.c, where the chord leaves the pad and
 * the toggles alone, and once with PORT_CHORD, which gives port.c the
 * Dreamcast's chord. it returns 0, or prints the line of the first check
 * that fails and returns 1 */
#include <stdio.h>

#include <ninja.h>
#include <shinobi.h>

#include "hud/hud.h"
#include "progress/progress.h"
#include "save/card.h"
#include "save/minigame.h"
#include "save/save.h"
#include "stage/stage.h"
#include "system/chord.h"
#include "system/timer.h"

/* what a save keeps and loads of the game's progress, which no check reads */
int play_time;
Sint8 lives;
int save_slot;
Uint8 event_flags[FLAG_COUNT];
Sint8 events_played[EVENT_COUNT];
Uint8 dat_8c7a2718[CHARACTER_COUNT];
Sint8 stage_clears[CHARACTER_COUNT][STAGE_COUNT];
struct story_record story_records[CHARACTER_COUNT];
int get_character(void)
{
    return CHARACTER_SONIC;
}
void set_character_number(Sint16 character)
{
    (void)character;
}

/* what save_reset and save_reset_all call */
void board_reset_icecap_scores(struct save *save)
{
    (void)save;
}
void board_reset_sunaboard_scores(struct save *save)
{
    (void)save;
}
void cart_reset_times(struct save *save)
{
    (void)save;
}
void ring_reset(void)
{
}

/* what port.c reads of the game, and calls of a machine's overlay */
NJS_SCREEN _nj_screen_;
Bool draw_off;
Float port_view_aspect = 1.0F;
int overlay_page(void)
{
    return FALSE;
}
void overlay_note(int toggle)
{
    (void)toggle;
}

#define CHECK(test)                                                            \
    do {                                                                       \
        if (!(test)) {                                                         \
            return __LINE__;                                                   \
        }                                                                      \
    } while (0)

/* the saves: one with 16:9 on, one with 60 fps on and one with neither. the
 * second holds SAVE_NO_MESSAGES too, a bit no load gives a toggle */
enum { WIDE_SAVE, FAST_SAVE, NEITHER_SAVE };

static void load(int slot)
{
    save_slot = slot;
    save_load();
}

/* the flags that writer, save_store, save_update or save_reset, leaves in
 * slot, or -1 where a save then fails its checksum. flags is signed, and
 * outside Japan SAVE_FAST is its top bit, so they are read unsigned */
static int store(int slot, void (*writer)(void))
{
    save_slot = slot;
    writer();
    return save_check_all(saves) ? (Uint8)saves[slot].flags : -1;
}

/* hold the chord with a press of direction, then let go of it all. it
 * returns TRUE where port_chord left each record of the pad as it was */
static int chord(Uint32 direction)
{
    PDS_PERIPHERAL pad = {0};
    int kept;

    pad.on = pad.press = PDD_DGT_TL | PDD_DGT_TR | direction;
    pad.l = pad.r = 255;
    port_chord(&pad);
    kept = pad.on == (PDD_DGT_TL | PDD_DGT_TR | direction) &&
           pad.press == pad.on && pad.l == 255 && pad.r == 255;
    pad.on = pad.press = 0;
    pad.l = pad.r = 0;
    port_chord(&pad);
    return kept && pad.on == 0 && pad.press == 0;
}

#ifdef PORT_CHORD
/* the Dreamcast's chord for right, which flips 16:9 */
static void wide_chord(void)
{
    chord(PDD_DGT_KR);
}
#endif

/* the toggles and their marks as port.c starts them, which main keeps */
static int boot_toggles[TOGGLES];
static int boot_chosen[TOGGLES];

/* a boot: each toggle and mark as port.c starts it */
static void boot(void)
{
    int i;

    for (i = 0; i < TOGGLES; i++) {
        port_toggles[i] = boot_toggles[i];
        port_chosen[i] = boot_chosen[i];
    }
}

#ifdef PORT_CHORD
static int check(void)
{
    int slot;
    int i;

    /* on the Dreamcast each toggle starts off, and none set by the player */
    for (i = 0; i < TOGGLES; i++) {
        CHECK(!boot_toggles[i] && !boot_chosen[i]);
    }
    /* the chord takes the pad from the game */
    CHECK(!chord(PDD_DGT_KD));
    chord(PDD_DGT_KD);

    /* the chord turns 16:9 on, and a reset writes every save. each keeps
     * 16:9 on and 60 fps off, and its checksum. at the next boot, a load of
     * one turns 16:9 on again */
    wide_chord();
    save_reset_all();
    for (slot = 0; slot < SAVE_COUNT; slot++) {
        CHECK(saves[slot].flags == SAVE_WIDE);
    }
    CHECK(save_check_all(saves));
    boot();
    load(NEITHER_SAVE);
    CHECK(port_toggles[TOGGLE_WIDE] && !port_toggles[TOGGLE_FAST]);
    /* a write stores both toggles as they stand, and seals the save by its
     * checksum. it keeps the save's other flags, but where it resets the
     * save. the chord turns 16:9 off and 60 fps on for the second save, then
     * 60 fps off for the third */
    CHECK(store(WIDE_SAVE, save_reset) == SAVE_WIDE);
    wide_chord();
    chord(PDD_DGT_KD);
    saves[FAST_SAVE].flags |= SAVE_NO_MESSAGES;
    CHECK(store(FAST_SAVE, save_store) == (SAVE_NO_MESSAGES | SAVE_FAST));
    chord(PDD_DGT_KD);
    CHECK(store(NEITHER_SAVE, save_update) == 0);
    /* at a boot the player has set neither toggle. each load gives both its
     * save's states, so a save turns off what the one before turned on */
    boot();
    load(WIDE_SAVE);
    CHECK(port_toggles[TOGGLE_WIDE] && !port_toggles[TOGGLE_FAST]);
    load(FAST_SAVE);
    CHECK(!port_toggles[TOGGLE_WIDE] && port_toggles[TOGGLE_FAST]);
    /* the chord turns 16:9 on, the one toggle the player has set. a load of
     * the save with neither leaves 16:9 on, and turns 60 fps off */
    wide_chord();
    load(NEITHER_SAVE);
    CHECK(port_toggles[TOGGLE_WIDE] && !port_toggles[TOGGLE_FAST]);
    /* at the next boot the chord turns 60 fps on alone. a load of the save
     * with 16:9 turns it on, and leaves 60 fps on */
    boot();
    chord(PDD_DGT_KD);
    load(WIDE_SAVE);
    CHECK(port_toggles[TOGGLE_WIDE] && port_toggles[TOGGLE_FAST]);
    /* the chord turns 16:9 off, and the player has set both. a load of the
     * save that holds the opposite of each leaves both, and a store keeps
     * them */
    wide_chord();
    load(WIDE_SAVE);
    CHECK(!port_toggles[TOGGLE_WIDE] && port_toggles[TOGGLE_FAST]);
    CHECK(store(NEITHER_SAVE, save_store) == SAVE_FAST);
    return 0;
}
#else
static int check(void)
{
    static const Uint32 directions[] = {PDD_DGT_KU, PDD_DGT_KR, PDD_DGT_KD,
                                        PDD_DGT_KL};
    int i;
    int toggle;

    /* the Vita and PC builds start with each toggle off. 60 fps counts as
     * set by the player, so no save's load turns it on */
    for (toggle = 0; toggle < TOGGLES; toggle++) {
        CHECK(!boot_toggles[toggle]);
        CHECK(boot_chosen[toggle] == (toggle == TOGGLE_FAST));
    }
    /* a reset writes every save with 16:9 on */
    port_toggles[TOGGLE_WIDE] = TRUE;
    save_reset_all();
    CHECK(store(WIDE_SAVE, save_update) == SAVE_WIDE);
    boot();
    /* the chord leaves the game each button the player holds, as the
     * original does, and sets no toggle, whichever direction it takes */
    for (i = 0; i < (int)(sizeof(directions) / sizeof(directions[0])); i++) {
        CHECK(chord(directions[i]));
        CHECK(chord(directions[i]));
        for (toggle = 0; toggle < TOGGLES; toggle++) {
            CHECK(!port_toggles[toggle] &&
                  port_chosen[toggle] == boot_chosen[toggle]);
        }
    }
    /* so the chord marks no toggle as the player's, and a load gives 16:9
     * the save's state */
    load(WIDE_SAVE);
    CHECK(port_toggles[TOGGLE_WIDE]);
    /* a card may hold a save with 60 fps on, from a build whose chord set
     * it. its load leaves 60 fps off, and a store keeps it off */
    port_toggles[TOGGLE_FAST] = TRUE;
    CHECK(store(FAST_SAVE, save_update) == (SAVE_WIDE | SAVE_FAST));
    boot();
    load(FAST_SAVE);
    CHECK(port_toggles[TOGGLE_WIDE] && !port_toggles[TOGGLE_FAST]);
    CHECK(store(FAST_SAVE, save_store) == SAVE_WIDE);
    return 0;
}
#endif

int main(void)
{
    int line;
    int i;

    for (i = 0; i < TOGGLES; i++) {
        boot_toggles[i] = port_toggles[i];
        boot_chosen[i] = port_chosen[i];
    }
    line = check();

    if (line != 0) {
        fprintf(stderr, "save: line %d\n", line);
    }
    return line != 0;
}
